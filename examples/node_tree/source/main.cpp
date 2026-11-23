// node_tree: a node tree drawn by the engine's renderer.
//
//   Demo (root, Node2D)
//    |- sun          (Sprite2D, top screen)   D-pad rotates/scales it
//    |   |- moon     (Sprite2D)               orbits because its parent rotates; spins on its own
//    |   '- ring[8]  (Sprite2D, small)        no rotation of their own: their global matrix
//    |                                        equals the sun's, so they SHARE its hardware matrix
//    '- cursor       (Sprite2D, bottom)       follows the stylus; unrotated: needs no matrix
//
// Positions are in world space: the top screen is y in [0, 192), then a 64 px
// gap, then the bottom screen at y in [256, 448).
//
// No hardware code here: the engine uploads textures as sprites enter the
// tree and builds the sprite tables every frame.
//
// Controls: Left/Right rotate the sun, Up/Down scale it, A reset, Y hide/show
// the sun (and everything under it), B hide/show the ring, touch moves the cursor.

#include <algorithm> // std::clamp
#include <cstdint>
#include <cstdlib>   // std::abs

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/core/debug.h"
#include "duality/core/input.h"
#include "duality/render/renderer.h"
#include "duality/render/texture.h"
#include "duality/scene/sprite2d.h"

using input::Button;

constexpr int SCREEN_W = 256;
constexpr int SCREEN_H = 192;
constexpr int BOTTOM_Y = 256; // world y where the bottom screen starts

// ---------------------------------------------------------------------------
// Palette and textures
// ---------------------------------------------------------------------------

enum Colour : uint8_t { CLEAR = 0, TIP = 1, SHAFT = 2, FRAME = 3, RING = 4 };

const uint16_t PALETTE[] = {
    rgb15(31, 26, 4),  // TIP
    rgb15(28, 12, 4),  // SHAFT
    rgb15(10, 12, 18), // FRAME
    rgb15(12, 26, 31), // RING
};

// An upward-pointing arrow inside a 1px frame (32x32).
void drawArrow(Canvas &c)
{
    for (int y = 0; y < c.height; y++)
        for (int x = 0; x < c.width; x++)
        {
            if (x == 0 || y == 0 || x == c.width - 1 || y == c.height - 1)
                c.set(x, y, FRAME);
            // Triangle tip: widens by 1px per row going down. |2x - 31| is the
            // distance from the centre line, doubled to stay in integers.
            else if (y >= 3 && y < 20 && std::abs(2 * x - 31) <= (y - 3))
                c.set(x, y, TIP);
            else if (y >= 20 && y < 29 && x >= 13 && x <= 18)
                c.set(x, y, SHAFT);
        }
}

// A small square with a notch on top, so its rotation is visible (8x8).
void drawBlock(Canvas &c)
{
    for (int y = 1; y < 7; y++)
        for (int x = 1; x < 7; x++)
            c.set(x, y, (y == 1 && (x == 3 || x == 4)) ? CLEAR : RING);
}

Texture arrowTexture = Texture::procedural("arrow", 32, 32, drawArrow);
Texture blockTexture = Texture::procedural("block", 8, 8, drawBlock);

// ---------------------------------------------------------------------------
// The scene
// ---------------------------------------------------------------------------

constexpr int RING_SIZE = 8;

class Demo : public Node2D
{
    Sprite2D sun{&arrowTexture};
    Sprite2D moon{&arrowTexture};
    Node2D ringGroup; // a plain grouping node, so the ring can be hidden as one
    Sprite2D ring[RING_SIZE];
    Sprite2D cursor{&arrowTexture, Screens::Bottom};

public:
    Demo()
    {
        addChild(sun);
        sun.addChild(moon);
        sun.addChild(ringGroup);
        addChild(cursor);

        sun.position = {SCREEN_W / 2, SCREEN_H / 2};
        moon.position = {56, 0}; // relative to the sun
        moon.scale = {0.5_fx, 0.5_fx};
        moon.z = 1; // in front of the ring

        for (int i = 0; i < RING_SIZE; i++)
        {
            ring[i].setTexture(&blockTexture);
            ring[i].position = Vec2{30, 0}.rotated(i * 32768 / RING_SIZE);
            ringGroup.addChild(ring[i]);
        }

        cursor.position = {SCREEN_W / 2, BOTTOM_Y + SCREEN_H / 2};
    }

    void ready() override
    {
        render::setPalette(1, PALETTE, 4);
        render::setBackdrop(rgb15(3, 4, 8));

        // Static overlay text, printed once: the console keeps it. Printing is
        // slow (~2% of a frame per line), so each frame only the numbers change.
        debug::printAt(1, 1, "NODE TREE (step 1c)");
        debug::printAt(3, 1, "sun       deg  scale");
        debug::printAt(5, 1, "          top  bottom");
        debug::printAt(6, 1, "sprites             /128");
        debug::printAt(7, 1, "matrices            /32");
        debug::printAt(8, 1, "dropped");
        debug::printAt(9, 1, "unrotated");
        debug::printAt(11, 1, "nodes     cpu    %%");
        debug::printAt(19, 1, "<> rotate  ^v scale  A reset");
        debug::printAt(20, 1, "Y: hide sun  B: hide ring");
        debug::printAt(21, 1, "touch: move the cursor");
    }

    void process() override;
};

void Demo::process()
{
    if (input::held(Button::Left))  sun.rotation -= 256; // ~2.8 degrees per frame
    if (input::held(Button::Right)) sun.rotation += 256;
    if (input::held(Button::Up))    sun.scale += Vec2{1, 1} / 64;
    if (input::held(Button::Down))  sun.scale -= Vec2{1, 1} / 64;
    if (input::pressed(Button::A))  { sun.rotation = 0; sun.scale = {1, 1}; }
    if (input::pressed(Button::Y))  sun.visible = !sun.visible;
    if (input::pressed(Button::B))  ringGroup.visible = !ringGroup.visible;

    sun.scale.x = std::clamp(sun.scale.x, 0.25_fx, 2_fx);
    sun.scale.y = sun.scale.x;
    sun.rotation = (sun.rotation + 32) & 0x7FFF;     // slow constant spin: the moon orbits
    moon.rotation = (moon.rotation - 512) & 0x7FFF;  // and spins on its own

    const input::Touch &touch = input::touch();
    if (touch.held)
        cursor.position = {touch.x, BOTTOM_Y + touch.y}; // screen -> world

    // --- Debug overlay: only the numbers (labels were printed in ready()) ----
    const RenderStats &r = app::renderStats();
    debug::printAt(3, 7, "%3d", sun.rotation * 360 / 32768);
    debug::printAt(3, 22, "%3d%%", int(sun.scale.x.raw() * 100 / fx12::ONE));
    debug::printAt(6, 11, "%3d  %3d", r.sprites[0], r.sprites[1]);
    debug::printAt(7, 11, "%3d  %3d", r.matrices[0], r.matrices[1]);
    debug::printAt(8, 11, "%3d  %3d", r.dropped[0], r.dropped[1]);
    debug::printAt(9, 11, "%3d  %3d", r.unrotated[0], r.unrotated[1]);
    debug::printAt(11, 7, "%2u", unsigned(app::tree().nodeCount()));
    debug::printAt(11, 15, "%3d", app::cpuPercent());
}

int main()
{
    static Demo demo; // static: lives in static memory, not on the small stack
    app::run(demo);
}
