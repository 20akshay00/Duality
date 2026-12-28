// DSi camera probe (E10a, docs/engine-pieces-plan.md): raw libnds, no engine. The questions and how
// to run it: README.md.
//
// It runs by itself: every test once with nothing else going on (pass 1), then again with Wi-Fi
// joined and duality's power button handler installed (pass 2), then a live picture until the power
// button is pressed. Every result is a numbered line, kept in memory, appended to
// sd:/camera_probe.txt (closed after each line, so a hang leaves the step it hung in on the card) and
// read by the PC over Wi-Fi (listen.py), with the pictures.

#include <nds.h>
#include <dswifi9.h>
#include <fat.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "duality/platform/nds/arm7/dsi_system_fifo.h"

#define PROBE_PORT 21102
#define MAX_LINES 1024
#define LINE_BYTES 112
#define PICTURE_CHUNK 1024

#define NDMA_CHANNEL 1
#define PREVIEW_WORDS (256 * 192 / 2)
#define PHOTO_WORDS (640 * 480 / 2)
#define MAX_STREAM 64
#define TIME_LIMIT_FRAMES 180 // 3 s without a picture is a failure

// --- The log -----------------------------------------------------------------------------------

static PrintConsole bottom;
static char logPath[40], prevPath[40], photoPath[40];
static bool cardReady;
static char lines[MAX_LINES][LINE_BYTES];
static int lineCount;
static u32 runId; // tells the PC a new run from the same one heard again
static const char *passName = "start";

static void keepLine(const char *text)
{
    if (lineCount < MAX_LINES)
        snprintf(lines[lineCount++], LINE_BYTES, "%s", text);
}

static void logLine(const char *format, ...)
{
    char text[LINE_BYTES - 8], line[LINE_BYTES];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    snprintf(line, sizeof line, "%s| %s", passName, text);
    keepLine(line);
    if (cardReady)
    {
        FILE *f = fopen(logPath, "a");
        if (f)
        {
            fprintf(f, "%s\n", line);
            fclose(f);
        }
    }
    consoleSelect(&bottom);
    printf("%s\n", line);
}

// The previous run's lines, kept for the PC as "prev| ...", then the file is set aside.
static void loadPreviousLog(void)
{
    FILE *f = fopen(logPath, "r");
    if (!f)
        return;
    char text[LINE_BYTES - 8], line[LINE_BYTES];
    while (fgets(text, sizeof text, f) && lineCount < MAX_LINES / 2)
    {
        text[strcspn(text, "\r\n")] = 0;
        snprintf(line, sizeof line, "prev| %s", text);
        keepLine(line);
    }
    fclose(f);
    remove(prevPath);
    rename(logPath, prevPath);
}

// Lets the other threads run (dswifi's, the PC's requests); swiWaitForVBlank would starve them.
static void waitForVBlank(void)
{
    cothread_yield_irq(IRQ_VBLANK);
}

// The bus clock's ticks as microseconds. Spans must stay below 128 s, where the timer wraps.
static u32 micros(u32 ticks)
{
    return (u32)((u64)ticks * 1000000 / BUS_CLOCK);
}

// --- The pictures kept for the PC ----------------------------------------------------------------

typedef struct
{
    const char *name;
    const char *format; // "rgb15" or "yuv422"
    int width, height;
    u16 *pixels;
} KeptPicture;

static KeptPicture kept[8];
static int keptCount;

static void keepPicture(const char *name, const char *format, int width, int height, const u16 *pixels)
{
    const size_t bytes = (size_t)width * height * 2;
    u16 *copy = keptCount < 8 ? memalign(32, bytes) : NULL;
    if (!copy)
    {
        logLine("no room to keep picture %s (%u bytes)", name, (unsigned)bytes);
        return;
    }
    memcpy(copy, pixels, bytes);
    kept[keptCount++] = (KeptPicture){name, format, width, height, copy};
}

// --- Answering the PC ----------------------------------------------------------------------------

static int serverSocket = -1;

static void answer(char *request, struct sockaddr_in *from)
{
    static char packet[1400];
    int next = 0, index = 0, offset = 0, length = 0;
    if (sscanf(request, "get %d", &next) == 1 && next >= 0)
    {
        length = snprintf(packet, sizeof packet, "run %lu %d\n", (unsigned long)runId, lineCount);
        for (int i = next; i < lineCount; i++)
        {
            const int need = snprintf(NULL, 0, "%d %s\n", i, lines[i]);
            if (length + need >= (int)sizeof packet)
                break;
            length += snprintf(packet + length, sizeof packet - length, "%d %s\n", i, lines[i]);
        }
    }
    else if (strncmp(request, "pictures", 8) == 0)
    {
        length = snprintf(packet, sizeof packet, "pictures %d\n", keptCount);
        for (int i = 0; i < keptCount; i++)
            length += snprintf(packet + length, sizeof packet - length, "%s %s %d %d\n", kept[i].name,
                               kept[i].format, kept[i].width, kept[i].height);
    }
    else if (sscanf(request, "picture %d %d", &index, &offset) == 2 && index >= 0 && index < keptCount)
    {
        const int bytes = kept[index].width * kept[index].height * 2;
        if (offset < 0 || offset >= bytes)
            return;
        const int size = bytes - offset < PICTURE_CHUNK ? bytes - offset : PICTURE_CHUNK;
        length = snprintf(packet, sizeof packet, "picture %d %d\n", index, offset);
        memcpy(packet + length, (const char *)kept[index].pixels + offset, size);
        length += size;
    }
    if (length > 0)
        sendto(serverSocket, packet, length, 0, (struct sockaddr *)from, sizeof *from);
}

// Its own thread, so the PC still gets the lines while a camera call waits for the ARM7.
static int serverThread(void *unused)
{
    (void)unused;
    while (1)
    {
        waitForVBlank();
        if (serverSocket < 0)
            continue;
        char request[48];
        struct sockaddr_in from;
        socklen_t fromLength = sizeof from;
        int got;
        while ((got = recvfrom(serverSocket, request, sizeof request - 1, 0, (struct sockaddr *)&from,
                               &fromLength)) > 0)
        {
            request[got] = 0;
            answer(request, &from);
            fromLength = sizeof from;
        }
    }
    return 0;
}

// --- The stream of pictures -----------------------------------------------------------------------

typedef enum
{
    RESTART_CAMERA, // in the DMA's interrupt: stop the camera port, flush it, start both again
    RESTART_DMA,    // in the DMA's interrupt: the DMA only, the camera port keeps running
    RESTART_AT_VBLANK, // as RESTART_CAMERA, but from the main loop's next frame
} RestartWay;

static struct
{
    RestartWay way;
    u16 *buffers[2]; // written in turn
    u32 words, blockWords;
    u16 port; // REG_CAM_CNT's format and scanlines
    int wanted;
    volatile int done;
    u32 startTicks;
    u32 ticks[MAX_STREAM];
    u16 portAfter[MAX_STREAM];
} stream;

static void startDma(u16 *buffer)
{
    REG_NDMA_SRC(NDMA_CHANNEL) = (u32)&REG_CAM_DATA;
    REG_NDMA_DEST(NDMA_CHANNEL) = (u32)buffer;
    REG_NDMA_LENGTH(NDMA_CHANNEL) = stream.words;
    REG_NDMA_BLENGTH(NDMA_CHANNEL) = stream.blockWords;
    REG_NDMA_BDELAY(NDMA_CHANNEL) = NDMA_BDELAY_DIV_1 | NDMA_BDELAY_CYCLES(2);
    REG_NDMA_CR(NDMA_CHANNEL) = NDMA_ENABLE | NDMA_IRQ_REQ | NDMA_START_CAMERA | NDMA_BLOCK_SCALER(4)
                                | NDMA_SRC_FIX | NDMA_DST_INC;
}

// The register writes of libnds' cameraStartTransfer (read from its disassembly), with the format
// as a choice and the DMA's interrupt on.
static void startCameraAndDma(u16 *buffer)
{
    REG_CAM_CNT &= ~CAM_CNT_TRANSFER_ENABLE;
    REG_CAM_CNT = (REG_CAM_CNT & 0xDFF0) | stream.port;
    REG_CAM_CNT |= CAM_CNT_TRANSFER_FLUSH;
    REG_CAM_CNT |= CAM_CNT_TRANSFER_ENABLE;
    startDma(buffer);
}

static void pictureDone(void)
{
    const int i = stream.done;
    if (i >= stream.wanted)
        return;
    stream.ticks[i] = cpuGetTiming();
    stream.portAfter[i] = REG_CAM_CNT;
    stream.done = i + 1;
    if (i + 1 == stream.wanted)
        cameraStopTransfer();
    else if (stream.way == RESTART_CAMERA)
        startCameraAndDma(stream.buffers[(i + 1) & 1]);
    else if (stream.way == RESTART_DMA)
        startDma(stream.buffers[(i + 1) & 1]);
}

static void logRegisters(const char *what)
{
    logLine("%s: %d done, MCNT %04X CNT %04X NDMA cr %08lX len %08lX IE %08lX", what, stream.done,
            REG_CAM_MCNT, REG_CAM_CNT, REG_NDMA_CR(NDMA_CHANNEL), REG_NDMA_LENGTH(NDMA_CHANNEL), REG_IE);
}

static void startStream(RestartWay way, int wanted, bool photo, u16 port, u16 *first, u16 *second)
{
    stream.way = way;
    stream.wanted = wanted;
    stream.words = photo ? PHOTO_WORDS : PREVIEW_WORDS;
    stream.blockWords = photo ? 320 : 512; // one line of 640 pixels, or four of 256
    stream.port = port | CAM_CNT_SCANLINES(photo ? 1 : 4);
    stream.buffers[0] = first;
    stream.buffers[1] = second;
    stream.done = 0;
    // A dirty cache line written back later would land on top of the picture.
    DC_FlushAll();
    stream.startTicks = cpuGetTiming();
    startCameraAndDma(first);
}

// Waits for picture number `count`; false (with the registers logged) after 3 s without one.
static bool waitForPictures(int count)
{
    int seen = stream.done, quietFrames = 0;
    while (stream.done < count)
    {
        waitForVBlank();
        if (stream.done == seen)
        {
            if (++quietFrames >= TIME_LIMIT_FRAMES)
            {
                logRegisters("TIMED OUT");
                REG_NDMA_CR(NDMA_CHANNEL) = 0;
                cameraStopTransfer();
                return false;
            }
            continue;
        }
        seen = stream.done;
        quietFrames = 0;
        if (stream.way == RESTART_AT_VBLANK && seen < stream.wanted)
            startCameraAndDma(stream.buffers[seen & 1]);
    }
    return true;
}

static void logStream(const char *name)
{
    u32 least = 0xFFFFFFFF, most = 0;
    int errors = 0;
    for (int i = 0; i < stream.done; i++)
    {
        errors += (stream.portAfter[i] & CAM_CNT_TRANSFER_ERROR) != 0;
        if (i == 0)
            continue;
        const u32 gap = micros(stream.ticks[i] - stream.ticks[i - 1]);
        least = gap < least ? gap : least;
        most = gap > most ? gap : most;
    }
    const u32 average =
        stream.done > 1 ? micros(stream.ticks[stream.done - 1] - stream.ticks[0]) / (stream.done - 1) : 0;
    logLine("%s: first %lu us, then every %lu us (%lu to %lu), errors %d of %d, CNT %04X", name,
            micros(stream.ticks[0] - stream.startTicks), average, least, most, errors, stream.done,
            stream.portAfter[0]);
}

// Average red, green and blue (0-31) of every 16th pixel, and whether every one has bit 15 set
// (a bitmap background shows only those).
static void logColours(const char *name, const u16 *pixels, int count)
{
    u32 red = 0, green = 0, blue = 0, opaque = 0;
    const int samples = count / 16;
    for (int i = 0; i < samples; i++)
    {
        const u16 p = pixels[i * 16];
        red += p & 31;
        green += (p >> 5) & 31;
        blue += (p >> 10) & 31;
        opaque += p >> 15;
    }
    logLine("%s: average r %lu g %lu b %lu, bit 15 set on %lu of %d", name, red / samples, green / samples,
            blue / samples, opaque, samples);
}

// --- The tests -------------------------------------------------------------------------------------

static u16 *previewA, *previewB, *photo;
static u16 *const vramA = (u16 *)0x06000000, *const vramB = (u16 *)0x06020000;
static volatile u32 sink;

// Reads 64 KB of main RAM through the cache: 16 times the cache's size, so every line is a miss.
static u32 timeReads(void)
{
    const u32 *words = (const u32 *)photo;
    u32 sum = 0;
    const u32 start = cpuGetTiming();
    for (int i = 0; i < 64 * 1024 / 4; i++)
        sum += words[i];
    sink = sum;
    return cpuGetTiming() - start;
}

static bool openCamera(CameraDevice device)
{
    const char *name = device == CAMERA_INNER ? "inner" : "outer";
    logLine("calling cameraSelect(%s)", name);
    u32 start = cpuGetTiming();
    const bool selected = cameraSelect(device);
    const u32 selectTime = cpuGetTiming() - start;
    start = cpuGetTiming();
    const bool mode = cameraSetCaptureMode(MCUREG_APT_SEQ_CMD_PREVIEW);
    logLine("%s: select %s in %lu us, preview mode %s in %lu us", name, selected ? "ok" : "FAILED",
            micros(selectTime), mode ? "ok" : "FAILED", micros(cpuGetTiming() - start));
    return selected && mode;
}

// How long the picture's brightness takes to settle after the camera starts, and its rate.
static void testPreview(CameraDevice device, const char *name)
{
    if (!openCamera(device))
        return;
    startStream(RESTART_CAMERA, 60, false, CAM_CNT_FORMAT_RGB, previewA, previewB);
    static const int looks[] = {1, 2, 4, 8, 15, 30, 60};
    for (unsigned i = 0; i < sizeof looks / sizeof looks[0]; i++)
    {
        if (!waitForPictures(looks[i]))
            return;
        const u16 *pixels = stream.buffers[(stream.done - 1) & 1];
        DC_InvalidateRange(pixels, PREVIEW_WORDS * 4);
        char label[24];
        snprintf(label, sizeof label, "%s picture %d", name, looks[i]);
        logColours(label, pixels, 256 * 192);
        dmaCopyWords(3, pixels, vramA, PREVIEW_WORDS * 4);
    }
    logStream(name);
    if (serverSocket < 0) // pass 1's, so the PC gets each picture once
        keepPicture(device == CAMERA_INNER ? "inner" : "outer", "rgb15", 256, 192, previewB);
}

static void testRestartWays(void)
{
    startStream(RESTART_DMA, 30, false, CAM_CNT_FORMAT_RGB, previewA, previewB);
    if (waitForPictures(30))
    {
        logStream("restart the DMA only");
        DC_InvalidateRange(previewB, PREVIEW_WORDS * 4);
        if (serverSocket < 0)
            keepPicture("dma_only", "rgb15", 256, 192, previewB);
    }
    startStream(RESTART_AT_VBLANK, 30, false, CAM_CNT_FORMAT_RGB, previewA, previewB);
    if (waitForPictures(30))
        logStream("restart at the next frame");
}

// The camera's DMA writing straight into the two VRAM banks in turn, no copy in RAM.
static void testStraightToVram(void)
{
    memset(vramA, 0, PREVIEW_WORDS * 4);
    memset(vramB, 0, PREVIEW_WORDS * 4);
    startStream(RESTART_CAMERA, 30, false, CAM_CNT_FORMAT_RGB, vramA, vramB);
    if (!waitForPictures(30))
        return;
    logStream("straight to VRAM");
    logColours("bank A", vramA, 256 * 192);
    logColours("bank B", vramB, 256 * 192);
}

static void testSlowdown(void)
{
    u32 quiet = 0, busy = 0;
    for (int i = 0; i < 32; i++)
        quiet += timeReads();
    startStream(RESTART_CAMERA, 20, false, CAM_CNT_FORMAT_RGB, previewA, previewB);
    if (!waitForPictures(2))
        return;
    for (int i = 0; i < 32; i++)
        busy += timeReads();
    const int during = stream.done;
    waitForPictures(20);
    logLine("32 reads of 64 KB: %lu us alone, %lu us while pictures arrive (%d done)", micros(quiet),
            micros(busy), during);
}

// The copy from RAM to VRAM, and where in the frame it ends when it starts with the VBlank (line
// 192; the picture is drawn again from line 0, after line 262).
static void testCopies(bool dsi)
{
    waitForVBlank(); // may return at once, for a VBlank that already passed
    waitForVBlank();
    const int startLine = REG_VCOUNT;
    u32 start = cpuGetTiming();
    dmaCopyWords(3, previewA, vramB, PREVIEW_WORDS * 4);
    u32 took = cpuGetTiming() - start;
    logLine("copy to VRAM, DMA: %lu us, line %d to %d", micros(took), startLine, REG_VCOUNT);

    waitForVBlank();
    start = cpuGetTiming();
    memcpy(vramB, previewA, PREVIEW_WORDS * 4);
    took = cpuGetTiming() - start;
    logLine("copy to VRAM, memcpy: %lu us, ends on line %d", micros(took), REG_VCOUNT);

    if (dsi)
    {
        waitForVBlank();
        start = cpuGetTiming();
        REG_NDMA_SRC(NDMA_CHANNEL) = (u32)previewA;
        REG_NDMA_DEST(NDMA_CHANNEL) = (u32)vramB;
        REG_NDMA_BLENGTH(NDMA_CHANNEL) = PREVIEW_WORDS;
        REG_NDMA_BDELAY(NDMA_CHANNEL) = 0;
        REG_NDMA_CR(NDMA_CHANNEL) = NDMA_ENABLE | NDMA_START_NOW | NDMA_BLOCK_SCALER(4);
        while (ndmaBusy(NDMA_CHANNEL) && cpuGetTiming() - start < BUS_CLOCK / 10)
            ;
        took = cpuGetTiming() - start;
        logLine("copy to VRAM, DSi DMA: %lu us, ends on line %d, cr %08lX", micros(took), REG_VCOUNT,
                REG_NDMA_CR(NDMA_CHANNEL));
        REG_NDMA_CR(NDMA_CHANNEL) = 0;
    }
    start = cpuGetTiming();
    DC_InvalidateRange(previewA, PREVIEW_WORDS * 4);
    logLine("invalidating 96 KB of cache: %lu us", micros(cpuGetTiming() - start));
}

static int clamp31(int value)
{
    return value < 0 ? 0 : value > 31 ? 31 : value;
}

// YUV 4:2:2 (Y0 U Y1 V) to the DS's colours, in place: what a photo costs if only YUV works.
static void convertYuv(u16 *pixels, int count)
{
    u8 *in = (u8 *)pixels;
    for (int i = 0; i < count; i += 2, in += 4)
    {
        const int u = in[1] - 128, v = in[3] - 128;
        const int red = 359 * v, green = -88 * u - 183 * v, blue = 454 * u;
        const int y0 = in[0] << 8, y1 = in[2] << 8;
        pixels[i] = BIT(15) | clamp31((y0 + red) >> 11) | clamp31((y0 + green) >> 11) << 5
                    | clamp31((y0 + blue) >> 11) << 10;
        pixels[i + 1] = BIT(15) | clamp31((y1 + red) >> 11) | clamp31((y1 + green) >> 11) << 5
                        | clamp31((y1 + blue) >> 11) << 10;
    }
}

static void testPhoto(void)
{
    logLine("calling cameraSetCaptureMode(capture)");
    const u32 start = cpuGetTiming();
    const bool mode = cameraSetCaptureMode(MCUREG_APT_SEQ_CMD_CAPTURE);
    logLine("capture mode %s in %lu us", mode ? "ok" : "FAILED", micros(cpuGetTiming() - start));
    if (!mode)
        return;

    startStream(RESTART_CAMERA, 3, true, CAM_CNT_FORMAT_YUV, photo, photo);
    if (waitForPictures(3))
    {
        logStream("photo 640x480 YUV");
        DC_InvalidateRange(photo, PHOTO_WORDS * 4);
        if (serverSocket < 0)
            keepPicture("photo_yuv", "yuv422", 640, 480, photo);
        const u32 begin = cpuGetTiming();
        convertYuv(photo, 640 * 480);
        logLine("YUV to RGB, 640x480, plain C: %lu us", micros(cpuGetTiming() - begin));
        logColours("photo from YUV", photo, 640 * 480);
    }

    startStream(RESTART_CAMERA, 3, true, CAM_CNT_FORMAT_RGB, photo, photo);
    if (waitForPictures(3))
    {
        logStream("photo 640x480 RGB");
        DC_InvalidateRange(photo, PHOTO_WORDS * 4);
        logColours("photo RGB", photo, 640 * 480);
        if (serverSocket < 0)
            keepPicture("photo_rgb", "rgb15", 640, 480, photo);
        const u32 begin = cpuGetTiming();
        FILE *f = fopen(photoPath, "wb");
        const size_t wrote = f ? fwrite(photo, 1, PHOTO_WORDS * 4, f) : 0;
        if (f)
            fclose(f);
        logLine("photo to the SD card: %u bytes in %lu us", (unsigned)wrote, micros(cpuGetTiming() - begin));
    }

    const u32 back = cpuGetTiming();
    const bool preview = cameraSetCaptureMode(MCUREG_APT_SEQ_CMD_PREVIEW);
    const u32 backTime = cpuGetTiming() - back;
    startStream(RESTART_CAMERA, 2, false, CAM_CNT_FORMAT_RGB, previewA, previewB);
    if (waitForPictures(2))
        logLine("back to preview: mode %s in %lu us, first picture %lu us later", preview ? "ok" : "FAILED",
                micros(backTime), micros(stream.ticks[0] - stream.startTicks));
}

static void runCameraTests(void)
{
    logLine("calling cameraInit");
    u32 start = cpuGetTiming();
    const bool ready = cameraInit();
    logLine("cameraInit %s in %lu us, MCNT %04X CNT %04X", ready ? "ok" : "FAILED",
            micros(cpuGetTiming() - start), REG_CAM_MCNT, REG_CAM_CNT);
    if (ready)
    {
        testPreview(CAMERA_INNER, "inner");
        testPreview(CAMERA_OUTER, "outer");
        testRestartWays();
        testStraightToVram();
        testSlowdown();
        testPhoto();
    }
    logLine("calling cameraDeinit");
    start = cpuGetTiming();
    const bool closed = cameraDeinit();
    logLine("cameraDeinit %s in %lu us, MCNT %04X", closed ? "ok" : "FAILED", micros(cpuGetTiming() - start),
            REG_CAM_MCNT);
}

// --- Wi-Fi, and the live picture --------------------------------------------------------------------

static bool joinWifi(void)
{
    logLine("joining Wi-Fi");
    const u32 start = cpuGetTiming();
    if (!Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY))
    {
        logLine("Wifi_InitDefault FAILED");
        return false;
    }
    Wifi_AutoConnect();
    int status = 0;
    for (int frame = 0; frame < 60 * 60; frame++)
    {
        waitForVBlank();
        status = Wifi_AssocStatus();
        if (status == ASSOCSTATUS_ASSOCIATED)
        {
            const int sock = socket(AF_INET, SOCK_DGRAM, 0);
            struct sockaddr_in address = {0};
            address.sin_family = AF_INET;
            address.sin_port = htons(PROBE_PORT);
            const int bound = bind(sock, (struct sockaddr *)&address, sizeof address);
            int on = 1;
            ioctl(sock, FIONBIO, &on);
            serverSocket = sock;
            logLine("Wi-Fi joined in %lu ms, socket %d, bind %d", micros(cpuGetTiming() - start) / 1000, sock,
                    bound);
            return true;
        }
    }
    logLine("Wi-Fi did NOT join in 60 s: %s", ASSOCSTATUS_STRINGS[status]);
    return false;
}

// Pictures straight into the bank that is not shown, swapped in the VBlank: no copy, no tearing if
// it works. A changes the camera; the power button ends the probe as it ends a game.
static void showLive(int background)
{
    CameraDevice device = CAMERA_INNER;
    passName = "live";
    if (!cameraInit() || !openCamera(device))
        return;
    logLine("live picture: A changes the camera, the power button ends");
    int shown = 0;
    while (1)
    {
        // One picture at a time, into the hidden bank.
        startStream(RESTART_CAMERA, 1, false, CAM_CNT_FORMAT_RGB, shown ? vramA : vramB, NULL);
        for (int quiet = 0; stream.done < 1; quiet++)
        {
            waitForVBlank();
            if (quiet == TIME_LIMIT_FRAMES)
            {
                logRegisters("live TIMED OUT");
                break;
            }
        }
        shown ^= 1;
        bgSetMapBase(background, shown ? 8 : 0); // just after the VBlank began

        scanKeys();
        if (keysDown() & KEY_A)
        {
            device = device == CAMERA_INNER ? CAMERA_OUTER : CAMERA_INNER;
            const u32 start = cpuGetTiming();
            openCamera(device);
            startStream(RESTART_CAMERA, 1, false, CAM_CNT_FORMAT_RGB, shown ? vramA : vramB, NULL);
            if (waitForPictures(1))
                logLine("change of camera to its first picture: %lu us", micros(cpuGetTiming() - start));
        }
        if (fifoCheckValue32(DL_FIFO_POWER_BUTTON))
        {
            logLine("power button while the camera is live: press %lu", fifoGetValue32(DL_FIFO_POWER_BUTTON));
            for (int i = 0; i < 60; i++) // the PC reads the line; the ARM7 waits 3 s at most
                waitForVBlank();
            fifoSendValue32(DL_FIFO_DSI_SYSTEM, DL_DSI_POWER_SAVED);
        }
    }
}

int main(void)
{
    lcdMainOnTop();
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&bottom, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);
    const int background = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    memset(vramA, 0, 128 * 1024);
    memset(vramB, 0, 128 * 1024);

    cpuStartTiming(0);
    runId = REG_VCOUNT ^ ((u32)time(NULL) << 8);
    const bool dsi = isDSiMode();
    cardReady = fatInitDefault();
    const char *root = dsi ? "sd:/" : "fat:/";
    snprintf(logPath, sizeof logPath, "%scamera_probe.txt", root);
    snprintf(prevPath, sizeof prevPath, "%scamera_probe_prev.txt", root);
    snprintf(photoPath, sizeof photoPath, "%scamera_probe_photo.raw", root);
    if (cardReady)
        loadPreviousLog();
    logLine("DSi mode: %s; SD card: %s", dsi ? "yes" : "no", cardReady ? "yes" : "NO");

    previewA = memalign(32, PREVIEW_WORDS * 4);
    previewB = memalign(32, PREVIEW_WORDS * 4);
    photo = memalign(32, PHOTO_WORDS * 4);
    if (!previewA || !previewB || !photo)
    {
        logLine("no memory for the buffers");
        while (1)
            waitForVBlank();
    }
    memset(previewA, 0, PREVIEW_WORDS * 4);
    memset(photo, 0x80, PHOTO_WORDS * 4);

    testCopies(dsi);
    if (!dsi)
    {
        const u32 start = cpuGetTiming();
        convertYuv(photo, 640 * 480);
        logLine("YUV to RGB, 640x480, plain C: %lu us", micros(cpuGetTiming() - start));
        logLine("a DS has no cameras: done");
        while (1)
            waitForVBlank();
    }

    irqSet(IRQ_NDMA(NDMA_CHANNEL), pictureDone);
    irqEnable(IRQ_NDMA(NDMA_CHANNEL));
    if (cothread_create(serverThread, NULL, 8 * 1024, COTHREAD_DETACHED) < 0)
        logLine("no thread for the PC's requests");

    passName = "alone";
    runCameraTests();

    passName = "wifi";
    joinWifi();
    // Only now: installed before Wi-Fi joins, this handler keeps it from joining (dsi_system_arm7.c).
    fifoSendValue32(DL_FIFO_DSI_SYSTEM, DL_DSI_TAKE_POWER_BUTTON);
    runCameraTests();
    logLine("Wi-Fi after the tests: %s", ASSOCSTATUS_STRINGS[Wifi_AssocStatus()]);
    logLine("pictures ready"); // listen.py fetches them on this line

    showLive(background);
    logLine("the live picture could not start");
    while (1)
        waitForVBlank();
}
