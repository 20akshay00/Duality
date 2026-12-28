// camera: a DSi's cameras, for a game. The live picture is a texture, shown by a Background2D on a Camera
// layer (platform/screen_plan.h), and its pixels are open to scripts:
//
//     "screenPlan": { "BG0": "3D", "BG1": "Off", "BG2": "Off", "BG3": "Camera Live" }
//     { "name": "Live", "type": "Background2D", "props": { "texture": "camera/live", "layer": "Live" } }
//
//     camera::open(camera::Side::Outer);
//     if (camera::newPicture()) ...                 // in process(): about 8 a second
//
// The pictures take 192 KB, reserved when the game starts, and only by a game with a Camera layer in its
// project's or a scene's screen plan (the build looks: dlUsesCameras in scenes.cpp), and only on a DSi.
//
// A new picture starts being used at the start of a frame and stays the same until a later frame's, so a
// script may read it through a whole frame.

#pragma once

#include "duality/core/color.h"
#include "duality/platform/camera.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

/// The DSi's cameras: a live picture for a Background2D, and its pixels for scripts.
namespace camera {

/// Which of the console's two cameras.
enum class Side : uint8_t
{
    /// The one above the hinge, facing the player.
    Inner,
    /// The one on the lid's outside, facing away.
    Outer,
};

constexpr int WIDTH = platform::CAMERA_WIDTH, HEIGHT = platform::CAMERA_HEIGHT; // of a live picture

// The memory for two pictures (one shown, one on its way), for as long as the game runs; nothing on a DS or
// the second time. main() calls it for a game with a Camera layer. One without, which only reads the pixels,
// calls it itself before open().
void reserveMemory();

/// True where the console has cameras: a DSi running the game in DSi mode, and the PC host. On a DS
/// open() does nothing and the picture stays empty.
bool available();
/// Turns a camera on, or changes to the other one.
///
/// The first picture comes about half a second later; after a change, a quarter. Until then a change
/// keeps showing the last picture. The camera turns off with close(), or once no Background2D in the
/// scene shows it any more, and is off while the lid is closed.
void open(Side side);
/// Turns the camera off; its picture disappears.
void close();
/// True from open() to close(), also before the first picture.
bool isOpen();
/// Which camera is open, or was last.
Side side();

/// True in the frame a new picture arrived: about 8 times a second.
bool newPicture();
/// The newest picture's pixels: WIDTH x HEIGHT 15-bit colours, row by row, the same all frame;
/// nullptr while there is none.
const uint16_t *pixels();
/// One pixel of the newest picture, from its top-left corner; black outside it or while there is none.
Color pixel(int x, int y);
/// The live picture, for a Background2D on a Camera layer.
Texture &texture();

// The app's: once a frame before the scripts; true with a new picture, or none any more.
bool update();
// Before the console sleeps: the camera off now. The next update() turns it on again.
void sleep();

} // namespace camera
