// The DSi's cameras, as the engine needs them (the game's side: render/textures/live_camera.h). One of the
// two runs at a time and gives 256x192 pictures, an rgb15 per pixel with bit 15 set (what a Camera layer
// shows), about 8.5 a second (measured in a dim room, hardware_probes/camera).
//
// Implemented per platform (nds/camera.cpp, pc/camera.cpp, tests/host_platform.cpp). updateCamera is the
// only place a picture changes: whoever reads one during a frame, a script or the copy to video memory,
// sees it whole.

#pragma once

#include <cstdint>

namespace platform {

constexpr int CAMERA_WIDTH = 256, CAMERA_HEIGHT = 192;
constexpr int CAMERA_PIXELS = CAMERA_WIDTH * CAMERA_HEIGHT;

enum class CameraSource : uint8_t
{
    Off,
    Inner, // facing the player
    Outer, // facing away
};

bool hasCameras(); // a DSi in DSi mode; the PC host

// Once a frame, before the game's scripts: takes a finished picture and works towards `wanted`. Nothing here
// waits for the hardware: a camera starts over the next half second. `pictures` are two buffers of
// CAMERA_PIXELS, on 32-byte boundaries, filled in turn; they must stay the same while a camera runs.
void updateCamera(CameraSource wanted, uint16_t *const pictures[2]);

// The newest picture; nullptr before the first and once the camera is off. After a change of camera the old
// one's last picture stays until the new one's first.
const uint16_t *cameraPicture();
uint32_t cameraPictureNumber(); // counts the pictures since the console started

// The cameras are being turned on. For up to half a second the ARM7 answers nobody: a card read made
// meanwhile stops the game until it is over (as micStarting).
bool cameraStarting();

// Turns the camera off now, waiting for it: before the console sleeps or starts another program, whose
// memory the picture on its way would be written into. updateCamera may start it again.
void stopCamera();

} // namespace platform
