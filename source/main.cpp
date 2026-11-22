// Hello hardware: one procedurally drawn sprite, shown on both screens,
// rotated and scaled by a hand-built affine matrix. No engine yet - every
// hardware step is spelled out so the engine can later hide it on purpose.
//
// Controls:
//   Left / Right  rotate          Up / Down  scale
//   B             toggle "double size" (watch the corners stop clipping)
//   A             reset           Touch      move the bottom-screen sprite

#include <nds.h>
#include <stdio.h>

#include <algorithm> // std::clamp
#include <cstdint>
#include <cstdlib>   // std::abs

#include "engine/app.h"
#include "engine/core/bump_allocator.h"
#include "engine/core/fixed.h"
#include "engine/core/transform.h"
#include "engine/input.h"

// ---------------------------------------------------------------------------
// 1. Procedural graphics
// ---------------------------------------------------------------------------
// Sprites are stored as 8x8 tiles. In 256-colour mode each pixel is one byte:
// an index into the sprite palette (index 0 = transparent). A 32x32 sprite is
// a 4x4 grid of tiles, stored tile after tile ("1D mapping"), NOT row by row.

constexpr int SPR_W = 32;
constexpr int SPR_H = 32;

// Palette indices we draw with. Colours are assigned in setupPalette().
enum Colour : uint8_t { CLEAR = 0, TIP = 1, SHAFT = 2, FRAME = 3 };

// The "shader" for our sprite: given a pixel, which colour is it?
// An upward-pointing arrow inside a 1px frame (the frame makes clipping visible).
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
    palette[TIP]   = RGB15(31, 26, 4);  // RGB15: 5 bits per channel, 0..31
    palette[SHAFT] = RGB15(28, 12, 4);
    palette[FRAME] = RGB15(10, 12, 18);
}

// ---------------------------------------------------------------------------
// 2. The affine matrix
// ---------------------------------------------------------------------------
// For every screen pixel (x, y) relative to the sprite centre, the hardware
// reads the source pixel at
//     u = pa*x + pb*y
//     v = pc*x + pd*y
// So the matrix maps SCREEN -> TEXTURE: it is the *inverse* of how we want the
// sprite to look. The hardware wants the entries as fx8 (256 means 1.0).

struct Affine { fx8 pa, pb, pc, pd; };

// angle: libnds units, 32768 = full turn.
static Affine rotateScale(int angle, fx12 scale)
{
    fx12 s = sinFx(angle);
    fx12 c = cosFx(angle);
    fx12 inv = 1 / scale; // one hardware divide, reused four times

    // Inverse of "rotate by angle, then scale": rotate by -angle, divide by scale.
    // All maths happens in fx12; fx8(...) converts to the hardware format at the end.
    return {
        fx8(c * inv), fx8(-s * inv),
        fx8(s * inv), fx8(c * inv),
    };
}

// ---------------------------------------------------------------------------
// 3. The game
// ---------------------------------------------------------------------------
// The engine's app::run owns the loop: each frame it samples input, calls
// update(), waits for VBlank and presents. We only describe what happens.

using input::Button;

class HelloHardware : public Game
{
    int angle = 0;  // 32768 = 360 degrees
    fx12 scale = 1;
    bool doubleSize = false;
    int bottomX = 128, bottomY = 96;
    int orbitAngle = 0;
    uint16_t *gfxTop = nullptr;
    uint16_t *gfxBottom = nullptr;

    // Bump allocator demo: X allocates 4 KB; the fifth press overflows and panics.
    StaticBumpAllocator<16 * 1024> demoMemory{"demo"};

public:
    void init() override; // `override`: compile error if it doesn't match a virtual in Game
    void update() override;
};

void HelloHardware::init()
{
    // Bottom screen: a text console on the sub engine's background layer.
    // (It claims VRAM bank C for itself.)
    consoleDemoInit();

    // Top screen: the main engine in plain 2D mode.
    videoSetMode(MODE_0_2D);

    // Give each engine its own VRAM bank for sprite graphics.
    // Engines cannot read each other's banks - this is the cross-screen rule.
    vramSetBankA(VRAM_A_MAIN_SPRITE); // 128 KB for top-screen sprites
    vramSetBankD(VRAM_D_SUB_SPRITE);  // 128 KB for bottom-screen sprites

    // Reset both OAM tables (all 128 sprites hidden) and enable sprites.
    oamInit(&oamMain, SpriteMapping_1D_32, false);
    oamInit(&oamSub,  SpriteMapping_1D_32, false);

    // Backdrop colour = background palette entry 0, shown where nothing is drawn.
    BG_PALETTE[0]     = RGB15(3, 4, 8);
    BG_PALETTE_SUB[0] = RGB15(3, 4, 8);

    // Same graphics, uploaded twice: once into each engine's VRAM and palette.
    gfxTop    = oamAllocateGfx(&oamMain, SpriteSize_32x32, SpriteColorFormat_256Color);
    gfxBottom = oamAllocateGfx(&oamSub,  SpriteSize_32x32, SpriteColorFormat_256Color);
    uploadArrow(gfxTop);
    uploadArrow(gfxBottom);
    setupPalette(SPRITE_PALETTE);
    setupPalette(SPRITE_PALETTE_SUB);
}

void HelloHardware::update()
{
    // --- Game logic ------------------------------------------------------
    if (input::held(Button::Left))  angle += 256; // ~2.8 degrees per frame
    if (input::held(Button::Right)) angle -= 256;
    if (input::held(Button::Up))    scale += 1_fx / 64;
    if (input::held(Button::Down))  scale -= 1_fx / 64;
    if (input::pressed(Button::B))  doubleSize = !doubleSize;
    if (input::pressed(Button::A))  { angle = 0; scale = 1; }

    angle &= 0x7FFF;                          // wrap to one full turn
    scale = std::clamp(scale, 0.25_fx, 4_fx); // works because Fixed has <=>

    // Bottom sprite follows the stylus and stays where it was released.
    const input::Touch &touch = input::touch();
    if (touch.held)
    {
        bottomX = touch.x;
        bottomY = touch.y;
    }

    // Top sprite orbits the screen centre: a point 40 px along the x axis of
    // a rotating "parent" transform placed at the centre. This is exactly how
    // a child node's position will come from its parent in the node tree.
    orbitAngle = (orbitAngle + 64) & 0x7FFF;
    Transform2D parent = Transform2D::fromTRS({128, 96}, orbitAngle, {1, 1});
    Vec2 topPos = parent * Vec2{40, 0};

    if (input::pressed(Button::X))
        demoMemory.alloc(4 * 1024);

    // --- Write the RAM copies of OAM (copied to hardware at VBlank) ------
    // Each engine has its own 32 matrices; we put the same one in slot 0
    // of both, and point each engine's sprite 0 at it.
    Affine m = rotateScale(angle, scale);
    oamAffineTransformation(&oamMain, 0, m.pa.raw(), m.pb.raw(), m.pc.raw(), m.pd.raw());
    oamAffineTransformation(&oamSub,  0, m.pa.raw(), m.pb.raw(), m.pc.raw(), m.pd.raw());

    // oamSet's (x, y) is the top-left of the sprite's bounding box.
    // With double size the box is 64x64 so the corners have room to
    // rotate into; the visible sprite stays centred in it.
    int half = doubleSize ? SPR_W : SPR_W / 2;

    oamSet(&oamMain, 0, topPos.x.roundToInt() - half, topPos.y.roundToInt() - half, 0, 0,
           SpriteSize_32x32, SpriteColorFormat_256Color, gfxTop,
           0, doubleSize, false, false, false, false);
    oamSet(&oamSub, 0, bottomX - half, bottomY - half, 0, 0,
           SpriteSize_32x32, SpriteColorFormat_256Color, gfxBottom,
           0, doubleSize, false, false, false, false);

    // --- Debug text ------------------------------------------------------
    // \x1b[row;colH moves the cursor (ANSI escape), so we overwrite in place.
    printf("\x1b[1;1HHELLO HARDWARE");
    printf("\x1b[3;1Hangle %5d  (%3d deg)  ", angle, angle * 360 / 32768);
    // scale is positive, so its fractional bits are just the low 12 bits.
    int scaleHundredths = (scale.raw() & (fx12::ONE - 1)) * 100 / fx12::ONE;
    printf("\x1b[4;1Hscale %5ld  (%d.%02dx)   ", scale.raw(), scale.toInt(), scaleHundredths);
    printf("\x1b[5;1Hdouble size: %s ", doubleSize ? "on " : "off");
    printf("\x1b[7;1Hmatrix (raw fx8, 256=1.0)");
    printf("\x1b[8;1H  [ %5ld  %5ld ]", m.pa.raw(), m.pb.raw());
    printf("\x1b[9;1H  [ %5ld  %5ld ]", m.pc.raw(), m.pd.raw());
    printf("\x1b[11;1Hframe %6lu   cpu %3d%%  ", app::frameCount(), app::cpuPercent());
    printf("\x1b[12;1Hmemory %5u / %5u B  ", unsigned(demoMemory.used()), unsigned(demoMemory.capacity()));
    printf("\x1b[14;1H<> rotate  ^v scale");
    printf("\x1b[15;1HB double size  A reset");
    printf("\x1b[16;1Htouch: move this sprite");
    printf("\x1b[17;1HX: allocate 4 KB (5th panics)");
}

int main()
{
    static HelloHardware game; // static: lives in .bss, not on the small stack
    app::run(game);
}
