// Step 1b demo: the scene is now a node tree.
//
//   Demo (root, Node2D)
//    |- sun    (Sprite2D, top screen)      D-pad rotates/scales it
//    |   '- moon (Sprite2D)                orbits because its parent rotates,
//    |                                     shrinks/grows with its parent's scale
//    '- cursor (Sprite2D, bottom screen)   follows the stylus
//
// Positions are in WORLD space: the top screen is y in [0, 192), then a 64 px
// gap, then the bottom screen at y in [256, 448).
//
// Drawing is still done by hand (drawSprite below); the real renderer replaces
// it in step 1c.
//
// Controls: Left/Right rotate the sun, Up/Down scale it, A reset,
//           touch moves the cursor, X fills a 16 KB bump allocator (5th press panics),
//           Y hides/shows the sun (and with it the moon).

#include <nds.h>
#include <stdio.h>

#include <algorithm> // std::clamp
#include <cstdint>
#include <cstdlib>   // std::abs

#include "duality/app.h"
#include "duality/core/input.h"
#include "duality/core/memory/bump_allocator.h"
#include "duality/scene/sprite2d.h"

using input::Button;

// World layout (becomes platform configuration in step 1c).
constexpr int SCREEN_W = 256;
constexpr int SCREEN_H = 192;
constexpr int GAP = 64;
constexpr int BOTTOM_Y = SCREEN_H + GAP; // world y where the bottom screen starts

// ---------------------------------------------------------------------------
// Procedural graphics
// ---------------------------------------------------------------------------
// Sprites are stored as 8x8 tiles. In 256-colour mode each pixel is one byte:
// an index into the sprite palette (index 0 = transparent). A 32x32 sprite is
// a 4x4 grid of tiles, stored tile after tile ("1D mapping"), NOT row by row.

constexpr int SPR_W = 32;
constexpr int SPR_H = 32;

enum Colour : uint8_t { CLEAR = 0, TIP = 1, SHAFT = 2, FRAME = 3 };

// An upward-pointing arrow inside a 1px frame.
static uint8_t arrowPixel(int x, int y)
{
    if (x == 0 || y == 0 || x == SPR_W - 1 || y == SPR_H - 1)
        return FRAME;
    // Triangle tip: widens by 1px per row going down. |2x - 31| is the
    // distance from the centre line, doubled to stay in integers.
    if (y >= 3 && y < 20 && std::abs(2 * x - 31) <= (y - 3))
        return TIP;
    if (y >= 20 && y < 29 && x >= 13 && x <= 18)
        return SHAFT;
    return CLEAR;
}

// Byte offset of pixel (x, y) inside the tiled layout.
static int tiledOffset(int x, int y)
{
    int tilesPerRow = SPR_W / 8;
    int tile = (y / 8) * tilesPerRow + (x / 8);
    return tile * 64 + (y % 8) * 8 + (x % 8); // 64 bytes per 8bpp tile
}

// Draw the sprite into a RAM buffer, then copy it into one engine's VRAM.
static void uploadArrow(uint16_t *vram)
{
    static uint8_t pixels[SPR_W * SPR_H];
    for (int y = 0; y < SPR_H; y++)
        for (int x = 0; x < SPR_W; x++)
            pixels[tiledOffset(x, y)] = arrowPixel(x, y);

    // VRAM gotcha: the DS ignores 8-bit writes to VRAM (or duplicates them).
    // So we always write 16 bits at a time: two pixels per write.
    for (int i = 0; i < SPR_W * SPR_H / 2; i++)
        vram[i] = pixels[2 * i] | (pixels[2 * i + 1] << 8);
}

static void setupPalette(uint16_t *palette)
{
    palette[TIP]   = RGB15(31, 26, 4); // RGB15: 5 bits per channel, 0..31
    palette[SHAFT] = RGB15(28, 12, 4);
    palette[FRAME] = RGB15(10, 12, 18);
}

// ---------------------------------------------------------------------------
// Temporary hand-written renderer (replaced by duality/render in step 1c)
// ---------------------------------------------------------------------------

struct ScreenDraw
{
    OamState *oam;
    uint16_t *gfx;
    int worldTop; // world y of the screen's top edge
    int next = 0; // next free OAM entry (and matrix slot: one each, max 32)
};

static void drawSprite(const Sprite2D &sprite, Screens screen, ScreenDraw &draw)
{
    if (!sprite.isVisibleInTree() || !includes(sprite.screens, screen) || draw.next >= 32)
        return;

    const Transform2D &global = sprite.globalTransform();
    int x = global.origin.x.roundToInt();
    int y = global.origin.y.roundToInt() - draw.worldTop;

    // With double size the box is 64x64, centred on the sprite.
    constexpr int HALF_BOX = SPR_W;
    if (x < -HALF_BOX || x >= SCREEN_W + HALF_BOX || y < -HALF_BOX || y >= SCREEN_H + HALF_BOX)
        return; // not on this screen

    // The hardware maps screen -> texture, so it needs the inverse of the
    // sprite's 2x2 matrix (texture -> screen), as fx8.
    Transform2D basis = global;
    basis.origin = {};
    Transform2D inv = basis.inverse();

    // Careful with libnds' argument order: (hdx, hdy, vdx, vdy) means
    // "change in texture x/y per horizontal screen pixel", then per vertical
    // pixel, i.e. the matrix COLUMNS: (a, c), then (b, d).
    int slot = draw.next++;
    oamAffineTransformation(draw.oam, slot,
                            fx8(inv.a).raw(), fx8(inv.c).raw(), fx8(inv.b).raw(), fx8(inv.d).raw());
    oamSet(draw.oam, slot, x - HALF_BOX, y - HALF_BOX, 0, 0,
           SpriteSize_32x32, SpriteColorFormat_256Color, draw.gfx,
           slot, true /* double size */, false, false, false, false);
}

// ---------------------------------------------------------------------------
// The scene
// ---------------------------------------------------------------------------

class Demo : public Node2D
{
    Sprite2D sun, moon, cursor;
    uint16_t *gfxTop = nullptr;
    uint16_t *gfxBottom = nullptr;
    StaticBumpAllocator<16 * 1024> demoMemory{"demo"};

public:
    Demo()
    {
        addChild(sun);
        sun.addChild(moon);
        addChild(cursor);

        sun.position = {SCREEN_W / 2, SCREEN_H / 2};
        moon.position = {56, 0};        // relative to the sun
        moon.scale = {0.5_fx, 0.5_fx};
        cursor.screens = Screens::Bottom;
        cursor.position = {SCREEN_W / 2, BOTTOM_Y + SCREEN_H / 2};
    }

    void ready() override;
    void process() override;
};

void Demo::ready()
{
    // Hardware setup (moves into the platform layer in step 1c).
    consoleDemoInit();                // bottom screen text console (VRAM bank C)
    videoSetMode(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_SPRITE); // top-screen sprite graphics
    vramSetBankD(VRAM_D_SUB_SPRITE);  // bottom-screen sprite graphics
    oamInit(&oamMain, SpriteMapping_1D_32, false);
    oamInit(&oamSub, SpriteMapping_1D_32, false);
    BG_PALETTE[0] = RGB15(3, 4, 8);
    BG_PALETTE_SUB[0] = RGB15(3, 4, 8);

    gfxTop = oamAllocateGfx(&oamMain, SpriteSize_32x32, SpriteColorFormat_256Color);
    gfxBottom = oamAllocateGfx(&oamSub, SpriteSize_32x32, SpriteColorFormat_256Color);
    uploadArrow(gfxTop);
    uploadArrow(gfxBottom);
    setupPalette(SPRITE_PALETTE);
    setupPalette(SPRITE_PALETTE_SUB);
}

void Demo::process()
{
    // --- Game logic ---------------------------------------------------------
    if (input::held(Button::Left))  sun.rotation -= 256; // ~2.8 degrees per frame
    if (input::held(Button::Right)) sun.rotation += 256;
    if (input::held(Button::Up))    sun.scale += Vec2{1, 1} / 64;
    if (input::held(Button::Down))  sun.scale -= Vec2{1, 1} / 64;
    if (input::pressed(Button::A))  { sun.rotation = 0; sun.scale = {1, 1}; }

    sun.rotation &= 0x7FFF;
    sun.scale.x = std::clamp(sun.scale.x, 0.25_fx, 2_fx);
    sun.scale.y = sun.scale.x;

    sun.rotation = (sun.rotation + 32) & 0x7FFF; // slow constant spin: the moon orbits
    moon.rotation = (moon.rotation - 512) & 0x7FFF; // and spins on its own

    const input::Touch &touch = input::touch();
    if (touch.held)
        cursor.position = {touch.x, BOTTOM_Y + touch.y}; // screen -> world

    if (input::pressed(Button::Y))
        sun.visible = !sun.visible; // hides the moon too: visibility is inherited

    if (input::pressed(Button::X))
        demoMemory.alloc(4 * 1024);

    // --- Draw (transforms are from the end of last frame) --------------------
    oamClear(&oamMain, 0, 128);
    oamClear(&oamSub, 0, 128);
    ScreenDraw top{&oamMain, gfxTop, 0};
    ScreenDraw bottom{&oamSub, gfxBottom, BOTTOM_Y};
    for (const Sprite2D *s : {&sun, &moon, &cursor})
    {
        drawSprite(*s, Screens::Top, top);
        drawSprite(*s, Screens::Bottom, bottom);
    }

    // --- Debug text ------------------------------------------------------------
    int degrees = sun.rotation * 360 / 32768;
    int scaleHundredths = sun.scale.x.raw() * 100 / fx12::ONE;
    printf("\x1b[1;1HNODE TREE (step 1b)");
    printf("\x1b[3;1Hsun   angle %3d deg  scale %3d%%  ", degrees, scaleHundredths);
    printf("\x1b[4;1Hmoon  global (%4d, %4d)    ",
           moon.globalPosition().x.roundToInt(), moon.globalPosition().y.roundToInt());
    printf("\x1b[6;1Hnodes %u  frame mem %u B  ", unsigned(app::tree().nodeCount()),
           unsigned(app::tree().frameMemory().used()));
    printf("\x1b[7;1Hframe %6lu   cpu %3d%%  ", app::frameCount(), app::cpuPercent());
    printf("\x1b[8;1Hdemo mem %5u / %5u B  ", unsigned(demoMemory.used()), unsigned(demoMemory.capacity()));
    printf("\x1b[19;1H<> rotate  ^v scale  A reset");
    printf("\x1b[20;1Htouch: cursor  X: alloc 4 KB");
    printf("\x1b[21;1HY: hide/show the sun");
}

int main()
{
    static Demo demo; // static: lives in static memory, not on the small stack
    app::run(demo);
}
