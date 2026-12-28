// What stands for a camera's picture on the PC: the PC host's cameras without --camera, and the editor's canvas.

#pragma once

#include "duality/platform/camera.h"

// Checks from dark to bright with a white bar 8 pixels wide from x = `bar`, reddish for the camera that faces
// the player and bluish for the other. `to`: CAMERA_PIXELS.
inline void drawCameraTestCard(uint16_t *to, bool inner, int bar)
{
    for (int y = 0; y < platform::CAMERA_HEIGHT; y++)
        for (int x = 0; x < platform::CAMERA_WIDTH; x++)
        {
            const int shade = 8 + 16 * x / platform::CAMERA_WIDTH + ((x / 16 + y / 16) & 1) * 4;
            const int red = inner ? shade : shade / 2, green = shade * 3 / 4, blue = inner ? shade / 2 : shade;
            const bool white = x >= bar && x < bar + 8;
            to[y * platform::CAMERA_WIDTH + x] = uint16_t(white ? 0xFFFF : 0x8000 | red | green << 5 | blue << 10);
        }
}
