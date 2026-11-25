// Renderer: turns the scene tree's sprites into a DisplayState each frame.
//
// It decides HOW sprites reach the hardware; sprites only say what to draw.
// Per frame, after the propagation pass (so global transforms are current):
//
//   1. Collect every visible Sprite2D that has a texture.
//   2. Sort: higher z first (OAM order is draw order: lower index on top);
//      equal z: later in the tree on top, as in Godot.
//   3. For each screen: skip sprites not allowed on it or not overlapping it;
//      give rotated/scaled sprites an affine matrix, shared with any other
//      sprite on that screen whose matrix is identical; turn on double size
//      for them so rotated corners aren't clipped; convert world to screen
//      coordinates.
//   4. Background maps: the debug text (debug_text.h) on the bottom screen's
//      BG0; Labels on BG1, each drawn into its own tiles (label_text.h);
//      Background2D images on BG2 / BG3: per screen and layer, the last one in
//      the tree that overlaps the screen, as the window of cells on screen plus
//      a fine scroll (display_state.h, ImageMap).
//   5. Screen effects: the scene's (screen_effects.h), as they are.
//   6. Over a hardware limit: sprites beyond 128 per screen are dropped, and
//      beyond 32 distinct matrices sprites are drawn unrotated. Both are
//      counted in stats() instead of failing.
//
// No hardware access here: it only fills in plain data, so it is tested on the PC.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

class Background2D;
class Keyboard;
class Label;
class Node;
class Sprite2D;
class Texture;

struct RenderStats
{
    int sprites[SCREEN_COUNT] = {};   // OAM entries used
    int matrices[SCREEN_COUNT] = {};  // affine matrices used
    int dropped[SCREEN_COUNT] = {};   // visible sprites that didn't fit in 128 entries
    int unrotated[SCREEN_COUNT] = {}; // drawn without their rotation/scale: 32 matrices taken
    int collected = 0;                // drawable sprites found in the tree
    int labels = 0;                   // labels in the tree
    int labelsRedrawn = 0;            // labels whose strips were redrawn this frame
    int textMicros = 0;               // time spent on labels this frame (layout, drawing, maps)
    int hiddenBackgrounds[SCREEN_COUNT] = {}; // overlapping the screen, but another took their layer
    int imageMicros = 0;              // time spent on image-layer windows this frame
};

class Renderer
{
public:
    static constexpr int MAX_COLLECTED = 512; // sprites considered per frame
    static constexpr int MAX_LABELS = 128;    // labels in the tree
    static constexpr int MAX_BACKGROUNDS = 32; // Background2D nodes in the tree
    static constexpr int MAX_KEYBOARDS = 4;    // Keyboard nodes in the tree

    void build(const Node &root, const ScreenLayout &layout, DisplayState &out);
    const RenderStats &stats() const { return stats_; }

private:
    struct Item
    {
        const Sprite2D *sprite;
        int32_t sortKey;     // z, then tree order
        bool affine;         // needs a matrix (rotated, scaled or flipped)
        AffineMatrix matrix; // screen -> texture, if affine
    };

    void collect(const Node &node);
    void buildScreen(Screen screen, const ScreenLayout &layout, ScreenState &out);
    void buildImages(Screen screen, const ScreenLayout &layout, ScreenState &out);
    // Copy the window of an image's cells (cellsWide x cellsHigh, row by row) that starts
    // at cell (col0, row0), each non-zero entry plus `add`.
    static void fillCells(const uint16_t *cells, int cellsWide, int cellsHigh, uint16_t add, int col0, int row0,
                          ImageMap &map);

    // What an image layer's window was built from, to skip rebuilding it.
    struct ImageKey
    {
        const void *source = nullptr; // the Texture or the Keyboard
        uint32_t version = 0;         // a Keyboard's cells change without moving
        int col0 = 0, row0 = 0, tiles = -1, palette = -1; // col0, row0: the window's first cell
        bool operator==(const ImageKey &) const = default;
    };
    ImageKey imageKeys_[SCREEN_COUNT][IMAGE_LAYERS];
    ImageMap imageMaps_[SCREEN_COUNT][IMAGE_LAYERS];         // the windows, as last built
    uint32_t imageVersions_[SCREEN_COUNT][IMAGE_LAYERS] = {}; // +1 per rebuild

    Item items_[MAX_COLLECTED];
    int count_ = 0;
    const Label *labels_[MAX_LABELS];
    int labelCount_ = 0;
    const Background2D *backgrounds_[MAX_BACKGROUNDS];
    int backgroundCount_ = 0;
    const Keyboard *keyboards_[MAX_KEYBOARDS];
    int keyboardCount_ = 0;
    int treeOrder_ = 0;
    RenderStats stats_;
};

namespace render {

// The shared 256-colour sprite palette, the same on both screens.
// Entry 0 is transparent; colours are rgb15 (duality/core/color.h).
void setPalette(int first, const uint16_t *colors, int count);

// The colour shown where nothing is drawn, on both screens.
void setBackdrop(uint16_t color);

} // namespace render
