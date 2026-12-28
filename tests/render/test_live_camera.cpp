// The DSi's cameras for a game (render/textures/live_camera.h), over the fake platform's.

#include "duality/render/textures/live_camera.h"
#include "tests/check.h"
#include "tests/host_platform.h"

using platform::CameraSource;

namespace {

uint16_t pixelMemory[256 * 192]; // a picture of the tests' own

void give(uint16_t *picture)
{
    host_platform::counters().cameraPicture = picture;
    host_platform::counters().cameraPictureNumber++;
}

} // namespace

TEST(a_camera_opens_shows_each_picture_once_and_closes)
{
    host_platform::reset();
    camera::reserveMemory();
    const host_platform::Counters &c = host_platform::counters();
    CHECK(!camera::update() && c.cameraWanted == CameraSource::Off);
    camera::open(camera::Side::Outer);
    CHECK(camera::isOpen() && !camera::update());
    CHECK(c.cameraWanted == CameraSource::Outer && !camera::pixels());
    CHECK(c.cameraBuffers[0] && reinterpret_cast<uintptr_t>(c.cameraBuffers[0]) % 32 == 0);
    CHECK(c.cameraBuffers[1] == c.cameraBuffers[0] + 256 * 192);
    CHECK(camera::pixel(3, 2) == Color::rgb(0, 0, 0));

    pixelMemory[2 * 256 + 3] = uint16_t(0x8000 | rgb15(1, 2, 3));
    give(pixelMemory);
    const uint32_t version = camera::texture().bitmapVersion();
    CHECK(camera::update() && camera::newPicture());
    CHECK(camera::pixel(3, 2) == Color::rgb(1, 2, 3) && camera::pixel(-1, 2) == Color::rgb(0, 0, 0));
    CHECK(camera::texture().directPixels() == pixelMemory && camera::texture().bitmapVersion() == version + 1);
    CHECK(!camera::update() && !camera::newPicture()); // the same one
    CHECK(camera::texture().bitmapVersion() == version + 1);

    camera::open(camera::Side::Inner);
    camera::update();
    CHECK(c.cameraWanted == CameraSource::Inner && camera::pixels()); // the last picture stays
    camera::close();
    CHECK(camera::update() && !camera::newPicture()); // it disappears
    CHECK(c.cameraWanted == CameraSource::Off && !camera::pixels() && !camera::texture().directPixels());
}

TEST(a_camera_closes_when_nothing_shows_it_any_more)
{
    host_platform::reset();
    camera::reserveMemory();
    const host_platform::Counters &c = host_platform::counters();
    camera::open(camera::Side::Inner);
    camera::update();
    CHECK(camera::isOpen()); // not shown yet
    camera::texture().acquire(Engine::Main);
    camera::update();
    // One scene's leaves and the next one's enters between two frames: it stays on.
    camera::texture().release(Engine::Main);
    camera::texture().acquire(Engine::Main);
    camera::update();
    CHECK(camera::isOpen() && c.cameraWanted == CameraSource::Inner);
    camera::texture().release(Engine::Main);
    camera::update();
    CHECK(!camera::isOpen() && c.cameraWanted == CameraSource::Off);
}

TEST(a_camera_comes_back_after_sleep_and_a_ds_has_none)
{
    host_platform::reset();
    camera::reserveMemory();
    const host_platform::Counters &c = host_platform::counters();
    camera::open(camera::Side::Inner);
    give(pixelMemory);
    camera::update();
    camera::sleep();
    CHECK(c.cameraStops == 1);
    camera::update();
    CHECK(!camera::pixels() && camera::isOpen() && c.cameraWanted == CameraSource::Inner);
    camera::close();
    camera::update();

    host_platform::counters().hasCameras = false;
    camera::open(camera::Side::Inner);
    CHECK(!camera::available() && !camera::isOpen());
}
