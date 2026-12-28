// The cameras in the PC host (platform/camera.h): a picture given with --camera FILE, or a test card with a bar
// that moves with each picture, tinted by the camera it stands for. The pictures come as slowly as a DSi's, by
// counting frames, so a replay sees the same ones each run.

#include "duality/platform/camera.h"

#include "duality/platform/pc/host_options.h"
#include "third_party/lodepng/lodepng.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using platform::CAMERA_HEIGHT;
using platform::CAMERA_WIDTH;
using platform::CameraSource;

constexpr int START_FRAMES = 32;   // turning the cameras on, to the first picture shown
constexpr int CHANGE_FRAMES = 16;  // from one camera to the other
constexpr int PICTURE_FRAMES = 7;  // 8.5 a second

CameraSource running = CameraSource::Off;
int framesLeft = 0;
int filling = 0;
const uint16_t *newest = nullptr;
uint32_t pictureCount = 0;

constexpr uint16_t opaque(int r, int g, int b) { return uint16_t(0x8000 | r | g << 5 | b << 10); }

// --camera's picture at 256x192, its middle part if the shape differs; empty: none, or it can't be read.
const std::vector<uint16_t> &pictureFile()
{
    static const std::vector<uint16_t> pixels = [] {
        std::vector<uint16_t> out;
        const std::string &path = hostOptions().cameraPath;
        if (path.empty())
            return out;
        std::vector<unsigned char> rgba;
        unsigned w = 0, h = 0;
        if (const unsigned error = lodepng::decode(rgba, w, h, path); error || w == 0 || h == 0)
        {
            std::fprintf(stderr, "duality: --camera %s: %s (a PNG file); the test card instead\n", path.c_str(),
                         lodepng_error_text(error));
            return out;
        }
        const bool wide = w * 3 > h * 4;
        const unsigned partW = wide ? h * 4 / 3 : w, partH = wide ? h : w * 3 / 4;
        const unsigned left = (w - partW) / 2, top = (h - partH) / 2;
        out.resize(size_t(platform::CAMERA_PIXELS));
        for (unsigned y = 0; y < unsigned(CAMERA_HEIGHT); y++)
            for (unsigned x = 0; x < unsigned(CAMERA_WIDTH); x++)
            {
                const size_t from = size_t(top + y * partH / CAMERA_HEIGHT) * w + left + x * partW / CAMERA_WIDTH;
                const unsigned char *p = &rgba[from * 4];
                out[size_t(y * CAMERA_WIDTH + x)] = opaque(p[0] >> 3, p[1] >> 3, p[2] >> 3);
            }
        return out;
    }();
    return pixels;
}

void drawTestCard(uint16_t *to)
{
    const int bar = int(pictureCount * 8 % CAMERA_WIDTH);
    for (int y = 0; y < CAMERA_HEIGHT; y++)
        for (int x = 0; x < CAMERA_WIDTH; x++)
        {
            const int shade = 8 + 16 * x / CAMERA_WIDTH + ((x / 16 + y / 16) & 1) * 4;
            const bool inner = running == CameraSource::Inner;
            uint16_t colour = opaque(inner ? shade : shade / 2, shade * 3 / 4, inner ? shade / 2 : shade);
            if (x >= bar && x < bar + 8)
                colour = opaque(31, 31, 31);
            to[y * CAMERA_WIDTH + x] = colour;
        }
}

} // namespace

namespace platform {

bool hasCameras() { return true; }

void updateCamera(CameraSource wanted, uint16_t *const pictures[2])
{
    if (wanted != running)
    {
        framesLeft = running == CameraSource::Off ? START_FRAMES : CHANGE_FRAMES;
        running = wanted;
    }
    if (running == CameraSource::Off)
    {
        newest = nullptr;
        return;
    }
    if (--framesLeft > 0)
        return;
    framesLeft = PICTURE_FRAMES;
    uint16_t *to = pictures[filling];
    if (const std::vector<uint16_t> &file = pictureFile(); !file.empty())
        std::copy(file.begin(), file.end(), to);
    else
        drawTestCard(to);
    newest = to;
    filling ^= 1;
    pictureCount++;
}

const uint16_t *cameraPicture() { return newest; }

uint32_t cameraPictureNumber() { return pictureCount; }

bool cameraStarting() { return false; }

void stopCamera()
{
    running = CameraSource::Off;
    newest = nullptr;
}

} // namespace platform
