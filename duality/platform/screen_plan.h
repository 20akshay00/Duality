// The screen plan (docs/learning/screen-plan.html): what each of a screen's four background layers is
// for, and the video memory layout that follows from it.
//
// Each 2D engine has four background layers, BG0..BG3, drawn from 128 KB of background VRAM
// (bank B for the main engine, C for the sub engine). Which layer does what used to be fixed
// (BG0 debug text, BG1 labels, BG2 / BG3 images); a plan makes it data a game can choose, per
// scene (project.json's "screenPlan" by default, a scene file's own to override it) or for a
// while mid-scene (SceneStage::setScreenPlan):
//
//     "screenPlan": { "BG0": "Off", "BG1": "Labels",
//                     "BG2": { "role": "Bitmap", "name": "Paint" },
//                     "BG3": { "role": "Image", "name": "Ground" } }
//
// Roles:
//   Off      nothing (its VRAM goes to the others)
//   Debug    debug::printAt's text (BG0 or BG1)
//   Labels   every Label on the screen (BG0 or BG1; at most one)
//   Image    8x8 tiles, 256 colours each from an extended palette, turning and scaling (BG2 or
//            BG3): Background2D, TileMapLayer, Keyboard. Its tiles come from the screen's tile pool.
//   Bitmap   a picture with a colour index per pixel, turning and scaling (BG2 or BG3): a bitmap
//            Background2D (art with more than 1023 distinct tiles, or a canvas). 256x256, 64 KB.
//   3D       the 3D picture (BG0; costs no background memory). Only the main engine draws 3D: on
//            the sub engine (the other screen of a Dual scene) BG0 then shows the debug text,
//            unless BG1 has it (onSubEngine), so frame times and printAt work in 3D games. With the
//            dual-screen recipe ("3DDual") the sub engine's 3D goes on its BG2 (512 bytes: one
//            line of the picture, rewritten before every screen line), and the main engine's
//            BG2 must be Off (it shows the main engine's picture on the sub engine's frames).
//   Camera   a DSi camera's live picture, a 15-bit colour per pixel (BG2 or BG3): a Background2D with a
//            camera texture. 256x192, 96 KB, so labels don't fit beside it. The main engine's only, as
//            the 3D picture is: on the sub engine the layer is Off (onSubEngine), whose 128 KB repeat in
//            its address space, so the rows past the picture's 192 would show its other layers' tiles.
// Image, Bitmap and Camera layers have names; nodes say which layer they're on by name (`layer`).
//
// layoutVram() places everything in the engine's background memory (128 KB with the 2D
// recipe; less with some 3D ones: platform/vram_recipe.h), in 16 KB blocks: block 0 holds the
// debug text's tiles and the small maps (text 2 KB, image 8 KB); labels take 32 KB; each
// bitmap 64 KB; the camera's picture 96 KB; the tile pool (image tiles, up to 1024) the blocks left at the end. Image
// layers need the recipe to give their BG an extended palette slot. A plan that doesn't fit
// (two bitmaps with text on) is an error, with the reason.

#pragma once

#include "duality/platform/vram_recipe.h"

#include <cstdint>

constexpr int BG_COUNT = 4; // BG0..BG3

enum class LayerRole : uint8_t
{
    Off,
    Debug,
    Labels,
    Image,
    Bitmap,
    ThreeD, // "3D" in files
    Camera,
};
constexpr int LAYER_ROLE_COUNT = 7;

// Whether a layer with that role has a name, which nodes give in `layer`.
constexpr bool roleHasName(LayerRole role)
{
    return role == LayerRole::Image || role == LayerRole::Bitmap || role == LayerRole::Camera;
}

struct ScreenPlan
{
    LayerRole roles[BG_COUNT] = {LayerRole::Debug, LayerRole::Labels, LayerRole::Image, LayerRole::Image};
    uint32_t names[BG_COUNT] = {0, 0, 0, 0}; // core::hashName of an Image / Bitmap / Camera layer's name; 0: none
    bool operator==(const ScreenPlan &) const = default;

    // The default plan (today's layout): debug text, labels, "Front" (BG2) and "Back" (BG3).
    static ScreenPlan standard();
    // The BG (2 or 3) of the Image, Bitmap or Camera layer named `name` (its hash), or -1.
    int layerNamed(uint32_t name) const;
    int layerWith(LayerRole role) const; // the first BG with that role, or -1
    // The plan as the sub engine uses it: BG0's 3D, which the sub engine can't draw, becomes the
    // debug text (block 0 always has room for it), unless BG1 already shows it; then it's Off. A Camera
    // layer is Off.
    ScreenPlan onSubEngine() const;
};

// Where a plan puts things in the 128 KB, in the hardware's units.
struct VramLayout
{
    int tileBase[BG_COUNT] = {-1, -1, -1, -1};   // 16 KB units: text and Image layers' tiles
    int mapBase[BG_COUNT] = {-1, -1, -1, -1};    // 2 KB units: text and Image layers' maps
    int bitmapBase[BG_COUNT] = {-1, -1, -1, -1}; // 16 KB units: Bitmap and Camera layers
    int poolBase = -1;                           // 16 KB units: the tile pool (Image layers' tiles)
    int poolTiles = 0;                           // its size in 64-byte tiles (at most 1024)
    int threeDLineOffset = -1;                   // bytes: dual-screen 3D's line on the sub engine (BG2)
    const char *problem = nullptr;               // why it doesn't fit; nullptr: it does
    bool ok() const { return problem == nullptr; }
};

constexpr int VRAM_BLOCKS = 8;          // 16 KB blocks of a screen's 128 KB
constexpr int LABEL_TILE_BLOCKS = 2;    // 32 KB: 1024 4bpp tiles
constexpr int BITMAP_BLOCKS = 4;        // 64 KB: 256 x 256 at a byte per pixel
constexpr int CAMERA_BLOCKS = 6;        // 96 KB: 256 x 192 at two bytes per pixel
constexpr int MAX_POOL_TILES = 1024;    // the tile number in a map entry has 10 bits
constexpr int THREE_D_LINE_BYTES = 512; // one 256-pixel line of 16-bit colour

// `memory`: what the VRAM recipe gives the engine the plan is for (assignVram).
VramLayout layoutVram(const ScreenPlan &plan, const EngineVram &memory);
