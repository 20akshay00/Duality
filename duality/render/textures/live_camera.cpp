#include "duality/render/textures/live_camera.h"

#include "duality/core/assert.h"

namespace camera {

namespace {

Texture live = Texture::directColor("camera/live", HEIGHT);
uint16_t *memory = nullptr;
bool opened = false;
Side openSide = Side::Inner;
bool wasShown = false; // a Background2D has shown it since open()
bool arrived = false;
const uint16_t *current = nullptr;
uint32_t currentNumber = 0;

} // namespace

Memory::Memory(uint16_t *pixels)
{
    DL_ASSERT(reinterpret_cast<uintptr_t>(pixels) % 32 == 0, "camera: its memory must start on a 32-byte boundary");
    memory = pixels;
}

bool available() { return platform::hasCameras(); }

void open(Side side)
{
    if (!available())
        return;
    DL_ASSERT(memory, "camera::open: the game has no memory for the pictures (camera::Memory)");
    if (!opened)
        wasShown = false;
    opened = true;
    openSide = side;
}

void close() { opened = false; }

bool isOpen() { return opened; }

Side side() { return openSide; }

bool newPicture() { return arrived; }

const uint16_t *pixels() { return current; }

Color pixel(int x, int y)
{
    if (!current || x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT)
        return Color::rgb(0, 0, 0);
    const uint16_t p = current[y * WIDTH + x];
    return Color::rgb(p & 31, p >> 5 & 31, p >> 10 & 31);
}

Texture &texture() { return live; }

bool update()
{
    // Looked at once a frame, so a scene that hands over to another one showing the camera keeps it on.
    const bool shown = live.users(Engine::Main) + live.users(Engine::Sub) > 0;
    if (wasShown && !shown)
        opened = false;
    wasShown = opened && shown;

    using platform::CameraSource;
    uint16_t *const buffers[2] = {memory, memory ? memory + platform::CAMERA_PIXELS : nullptr};
    if (memory)
        platform::updateCamera(!opened                  ? CameraSource::Off
                               : openSide == Side::Inner ? CameraSource::Inner
                                                         : CameraSource::Outer,
                               buffers);
    const uint16_t *picture = platform::cameraPicture();
    arrived = picture && platform::cameraPictureNumber() != currentNumber;
    if (!arrived && picture == current)
        return false;
    current = picture;
    currentNumber = platform::cameraPictureNumber();
    live.showDirect(picture);
    return true;
}

void sleep() { platform::stopCamera(); }

} // namespace camera
