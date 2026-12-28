// The DSi's cameras (platform/camera.h). The camera port gives a picture's pixels, already in the DS's colours,
// and a DMA channel only the DSi has (NDMA) writes them to RAM. The camera chips themselves are set up over
// I2C, which only the ARM7 reaches: libnds's ARM7 code does it, asked over the FIFO.
//
// Each request is sent here and its reply taken on a later frame, because libnds's cameraInit and
// cameraSelect wait for it: turning the cameras on takes the ARM7 0.25 s, 0.45 s with Wi-Fi
// (hardware_probes/camera), and the game would stand still for as long. What cameraInit and cameraDeinit write
// to the camera port and its clocks is written here too, in the same order.
//
// The next picture is asked for from updateCamera, not from an interrupt: the DSi waits for the next picture's
// start either way, so the rate is the same (measured), and a buffer never changes while a script reads it.

#include "duality/platform/camera.h"

#include "duality/core/debug.h"
#include "duality/platform/nds/vblank_wait.h"

#include <nds.h>
#include <nds/camera.h>

namespace {

using platform::CameraSource;

constexpr int CHANNEL = 1; // the NDMA channel; nothing else on the ARM9 uses one
constexpr uint32_t PICTURE_BYTES = platform::CAMERA_PIXELS * 2;
constexpr uint32_t INIT_REPLY = 0x2280; // the camera chip's model number: it answered
constexpr int QUIET_FRAMES = 60; // 1 s without a picture (one takes 0.12 s, the first 0.15): it won't come
constexpr int MOST_ERRORS = 8;   // broken pictures in a row before the camera is chosen again
constexpr int MOST_CHOICES = 3;  // in a row without a picture before giving up
constexpr int MOST_DARK = 4;     // black pictures left out after a camera is chosen: the first always is

enum class Step : uint8_t
{
    Off,
    PoweringUp, // the ARM7 sets the chips up
    Choosing,   // which of the two cameras sends
    Preview,    // and at 256x192
    Running,
    PoweringDown,
};

Step step = Step::Off;
CameraSource running = CameraSource::Off; // chosen, or being chosen
CameraSource failed = CameraSource::Off;  // didn't work: not tried again until something else is wanted
uint16_t *buffers[2] = {};
int filling = 0;      // the buffer the DMA writes
int darkLeft = 0;     // how many more may be left out for being black
int quietFrames = 0, errorsInRow = 0, choicesInRow = 0;
const uint16_t *newest = nullptr;
uint32_t pictureCount = 0;

void setBits(volatile uint16_t &reg, uint16_t bits) { reg = uint16_t(reg | bits); }
void clearBits(volatile uint16_t &reg, uint16_t bits) { reg = uint16_t(reg & ~bits); }

void ask(uint32_t command, uint32_t argument, Step next)
{
    fifoSendValue32(FIFO_CAMERA, CAMERA_CMD_FIFO(command, argument));
    step = next;
}

void powerUp()
{
    setBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_IF);
    REG_CAM_MCNT = 0;
    swiDelay(30);
    setBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_EXT);
    swiDelay(30);
    setBits(REG_CAM_MCNT, CAM_MCNT_RESET_DISABLE | CAM_MCNT_PWR_18V_IO);
    swiDelay(0x2008); // the chips' power settles
    clearBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_EXT);
    clearBits(REG_CAM_CNT, CAM_CNT_TRANSFER_ENABLE);
    setBits(REG_CAM_CNT, CAM_CNT_TRANSFER_FLUSH);
    REG_CAM_CNT = uint16_t((REG_CAM_CNT & 0xFCFF) | 0x200); // when the port raises its interrupt (never enabled)
    setBits(REG_CAM_CNT, 0x400);
    setBits(REG_CAM_CNT, CAM_CNT_IRQ);
    setBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_EXT);
    swiDelay(20);
    ask(CAMERA_CMD_INIT, 0, Step::PoweringUp);
}

// After the ARM7's part.
void powerUpDone()
{
    clearBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_EXT);
    setBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_EXT);
    swiDelay(20);
}

void powerDownDone()
{
    REG_CAM_CNT = uint16_t(REG_CAM_CNT & 0x70FF);
    setBits(REG_CAM_CNT, CAM_CNT_TRANSFER_FLUSH);
    clearBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_EXT);
    swiDelay(30);
    REG_CAM_MCNT = 0;
    clearBits(REG_SCFG_CLK, SCFG_CLK_CAMERA_IF);
    swiDelay(30);
    step = Step::Off;
    running = CameraSource::Off;
}

void stopTransfer()
{
    clearBits(REG_CAM_CNT, CAM_CNT_TRANSFER_ENABLE); // first: with nobody reading, it would overrun
    REG_NDMA_CR(CHANNEL) = 0;
}

void startPicture()
{
    uint16_t *to = buffers[filling];
    // Nothing of the buffer may be left in the data cache: written back later, it would land on the picture.
    DC_InvalidateRange(to, PICTURE_BYTES);
    clearBits(REG_CAM_CNT, CAM_CNT_TRANSFER_ENABLE);
    REG_CAM_CNT = uint16_t((REG_CAM_CNT & 0xDFF0) | CAM_CNT_FORMAT_RGB | CAM_CNT_SCANLINES(4));
    setBits(REG_CAM_CNT, CAM_CNT_TRANSFER_FLUSH);
    setBits(REG_CAM_CNT, CAM_CNT_TRANSFER_ENABLE);
    REG_NDMA_SRC(CHANNEL) = uint32_t(&REG_CAM_DATA);
    REG_NDMA_DEST(CHANNEL) = uint32_t(to);
    REG_NDMA_LENGTH(CHANNEL) = PICTURE_BYTES / 4;
    REG_NDMA_BLENGTH(CHANNEL) = 512; // words at a time: the four lines the port holds
    REG_NDMA_BDELAY(CHANNEL) = NDMA_BDELAY_DIV_1 | NDMA_BDELAY_CYCLES(2);
    REG_NDMA_CR(CHANNEL) = NDMA_ENABLE | NDMA_START_CAMERA | NDMA_BLOCK_SCALER(4) | NDMA_SRC_FIX | NDMA_DST_INC;
}

void choose(CameraSource source)
{
    running = source;
    ask(CAMERA_CMD_SELECT, source == CameraSource::Inner ? CAMERA_INNER : CAMERA_OUTER, Step::Choosing);
}

void powerDown() { ask(CAMERA_CMD_DEINIT, 0, Step::PoweringDown); }

void fail(const char *what, uint32_t value)
{
    debug::log("camera: %s (%x)", what, unsigned(value));
    failed = running;
    newest = nullptr;
    choicesInRow = 0;
    powerDown();
}

// The ARM7's answer to the last request, and the next step.
void takeReply(uint32_t reply, CameraSource wanted)
{
    switch (step)
    {
    case Step::PoweringUp:
        powerUpDone();
        if (reply != INIT_REPLY)
            fail("the cameras didn't start", reply);
        else if (wanted == CameraSource::Off)
            powerDown();
        else
            choose(wanted);
        break;
    case Step::Choosing:
        if (!reply)
            fail("it can't be chosen", reply);
        else
            ask(CAMERA_CMD_SEND_SEQ_CMD, MCUREG_APT_SEQ_CMD_PREVIEW, Step::Preview);
        break;
    case Step::Preview:
        if (!reply)
        {
            fail("it doesn't start sending", reply);
            break;
        }
        step = Step::Running;
        darkLeft = MOST_DARK;
        quietFrames = errorsInRow = 0;
        startPicture();
        break;
    case Step::PoweringDown: powerDownDone(); break;
    case Step::Off:
    case Step::Running: break;
    }
}

// Whether every colour of a picture is black, by a pixel in each 8 x 8.
bool isBlack(const uint16_t *picture)
{
    for (int y = 4; y < platform::CAMERA_HEIGHT; y += 8)
        for (int x = 4; x < platform::CAMERA_WIDTH; x += 8)
            if (picture[y * platform::CAMERA_WIDTH + x] & 0x7FFF)
                return false;
    return true;
}

// The picture on its way won't come, or came broken: the port again, or the whole camera when that keeps
// failing.
void tryAgain(const char *what, bool chooseAgain)
{
    debug::log("camera: %s (%x), again", what, unsigned(REG_CAM_CNT));
    stopTransfer();
    quietFrames = 0;
    if (!chooseAgain)
        startPicture();
    else if (++choicesInRow > MOST_CHOICES)
        fail("no pictures", REG_CAM_CNT);
    else
        choose(running);
}

void takePicture()
{
    // The port stops at an error (pixels nobody took in time), so the DMA would wait for the rest for ever.
    // Seen on a DSi after a change of camera.
    if (REG_CAM_CNT & CAM_CNT_TRANSFER_ERROR)
    {
        tryAgain("a broken picture", ++errorsInRow >= MOST_ERRORS);
        return;
    }
    if (ndmaBusy(CHANNEL))
    {
        if (++quietFrames >= QUIET_FRAMES)
            tryAgain("no picture for 1 s", true);
        return;
    }
    quietFrames = errorsInRow = choicesInRow = 0;
    // The cache may hold the picture this buffer had two pictures ago.
    DC_InvalidateRange(buffers[filling], PICTURE_BYTES);
    if (darkLeft > 0 && isBlack(buffers[filling]))
        darkLeft--;
    else
    {
        darkLeft = 0;
        newest = buffers[filling];
        pictureCount++;
        filling ^= 1; // the other one's picture has been in video memory for many frames
    }
    startPicture();
}

} // namespace

namespace platform {

bool hasCameras() { return isDSiMode(); }

void updateCamera(CameraSource wanted, uint16_t *const pictures[2])
{
    if (!hasCameras())
        return;
    if (wanted != failed)
        failed = CameraSource::Off;
    else if (wanted != CameraSource::Off)
        wanted = CameraSource::Off;
    if (wanted == CameraSource::Off)
        newest = nullptr;

    if (step == Step::Off)
    {
        if (wanted == CameraSource::Off)
            return;
        buffers[0] = pictures[0];
        buffers[1] = pictures[1];
        // Left on by the program before this one: off first, as cameraInit does.
        if (REG_CAM_MCNT & CAM_MCNT_PWR_18V_IO)
        {
            powerDown();
            return;
        }
        if (REG_CAM_MCNT || (REG_SCFG_CLK & (SCFG_CLK_CAMERA_IF | SCFG_CLK_CAMERA_EXT)))
            powerDownDone();
        running = wanted;
        powerUp();
    }
    else if (step != Step::Running)
    {
        if (fifoCheckValue32(FIFO_CAMERA))
            takeReply(fifoGetValue32(FIFO_CAMERA), wanted);
    }
    else if (wanted == running)
        takePicture();
    else
    {
        stopTransfer();
        if (wanted == CameraSource::Off)
            powerDown();
        else
            choose(wanted);
    }
}

const uint16_t *cameraPicture() { return newest; }

uint32_t cameraPictureNumber() { return pictureCount; }

bool cameraStarting() { return step == Step::PoweringUp; }

void stopCamera()
{
    newest = nullptr;
    if (step == Step::Running)
    {
        stopTransfer();
        powerDown();
    }
    // At most two replies are due; a second is twice what the slowest takes.
    for (int frame = 0; step != Step::Off && frame < 60; frame++)
    {
        while (step != Step::Off && fifoCheckValue32(FIFO_CAMERA))
        {
            fifoGetValue32(FIFO_CAMERA); // whatever it says, off is next
            if (step == Step::PoweringDown)
                powerDownDone();
            else
            {
                if (step == Step::PoweringUp)
                    powerUpDone();
                powerDown();
            }
        }
        if (step != Step::Off)
            waitForVBlank();
    }
}

} // namespace platform
