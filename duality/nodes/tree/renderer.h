// Renderer: turns the scene tree's sprites into a DisplayState each frame.
//
// It decides HOW sprites reach the hardware; sprites only say what to draw.
// Per frame, after the propagation pass (so global transforms are current):
//
//   0. Each screen's scroll: its camera's view (camera2d.h) against the fixed
//      layout. A sprite or layer moves by it times its factor: 1, 0 under a
//      CanvasLayer, a Parallax2D's scrollScale. Labels don't scroll.
//   1. Collect every visible Sprite2D (and TextureButton, TextureProgressBar) with a texture, with its z (zIndex,
//      added up through its ancestors). A node with ySortEnabled has its
//      children walked in order of their y (+ ySortOrigin): lower on screen is
//      later, so in front.
//   2. Sort: higher z first (OAM order is draw order: lower index on top);
//      equal z: later in the walk on top, as in Godot. Each sprite's hardware
//      priority comes from its z against the z of what each image layer shows
//      (1: in front of both, 2: between, 3: behind both; z ties: in front).
//   3. For each screen: skip sprites not allowed on it or not overlapping it;
//      give rotated/scaled sprites an affine matrix, shared with any other
//      sprite on that screen whose matrix is identical; turn on double size
//      for them so rotated corners aren't clipped; convert world to screen
//      coordinates.
//   4. Background maps: the debug text (debug_text.h) on the bottom screen's
//      BG0; Labels on BG1, each drawn into its own tiles (label_text.h);
//      Background2D images and TileMapLayers on BG2 / BG3: per screen and
//      layer, the last one in the tree that overlaps the screen, as the window
//      of cells on screen plus a fine scroll (display_state.h, ImageMap).
//   5. Engine effects: the scene's (screen_effects.h), as they are.
//   6. Over a hardware limit: sprites beyond 128 per screen are dropped, and
//      beyond 32 distinct matrices sprites are drawn unrotated. Both are
//      counted in stats() instead of failing.
//
// No hardware access here: it only fills in plain data, so it is tested on the PC.

#pragma once

#include "duality/core/math/vector2.h"
#include "duality/platform/display_state.h"

#include <cstdint>

class Background2D;
class Keyboard;
class Label;
class Node;
class Node2D;
class Sprite2D;
class Texture;
class TileMapData;
class TileMapLayer;

// Per screen and OAM entry: the node it was built from (a Sprite2D or a TextureButton) and
// its texture (Renderer::recordOwners).
struct OamOwner
{
    const Node2D *node = nullptr;
    const Texture *texture = nullptr;
};
struct OamOwners
{
    OamOwner entries[ENGINE_COUNT][MAX_SPRITES] = {};
};

struct RenderStats
{
    int sprites[ENGINE_COUNT] = {};   // OAM entries used
    int matrices[ENGINE_COUNT] = {};  // affine matrices used
    int dropped[ENGINE_COUNT] = {};   // visible sprites that didn't fit in 128 entries
    int unrotated[ENGINE_COUNT] = {}; // drawn without their rotation/scale: 32 matrices taken
    int collected = 0;                // drawable sprites found in the tree
    int labels = 0;                   // labels in the tree
    int labelsRedrawn = 0;            // labels whose strips were redrawn this frame
    int textMicros = 0;               // time spent on labels this frame (layout, drawing, maps)
    int hiddenBackgrounds[ENGINE_COUNT] = {}; // overlapping the screen, but another took their layer
    int alphaMismatches[ENGINE_COUNT] = {};  // translucent sprites and layers drawn at another's opacity
                                              // (one alpha level per screen: the frontmost's)
    int imageMicros = 0;              // time spent on image-layer windows this frame
};

class Renderer
{
public:
    static constexpr int MAX_COLLECTED = 512; // sprites considered per frame
    static constexpr int MAX_LABELS = 128;    // labels in the tree
    static constexpr int MAX_BACKGROUNDS = 32; // Background2D nodes in the tree
    static constexpr int MAX_KEYBOARDS = 4;    // Keyboard nodes in the tree
    static constexpr int MAX_TILE_LAYERS = 16; // TileMapLayer nodes in the tree

    // Both screens from one tree (a frame of its own: beginFrame + build).
    void build(const Node &root, const ScreenLayout &layout, DisplayState &out);

    // A frame from several trees (SceneStage): beginFrame, then each tree's screens, and
    // clear() for a screen no tree shows. Stats add up over the frame.
    void beginFrame();
    void build(const Node &root, const ScreenLayout &layout, DisplayState &out, Screens screens);
    void clear(Engine engine, const ScreenLayout &layout, DisplayState &out); // nothing on it
    const RenderStats &stats() const { return stats_; }

    // Which sprite each OAM entry was built from: written into `record` by every
    // build from now on (nullptr past a screen's spriteCount). For the PC host's
    // resource monitor, which owns the record; without one (the DS) nothing is kept.
    void recordOwners(OamOwners *record) { ownerRecord_ = record; }

private:
    struct CollectedSprite
    {
        const Node2D *node;     // a Sprite2D or a TextureButton
        const Texture *texture;
        int frame;              // one the texture has
        Screens screens;
        int32_t sortKey;     // z, then walk order
        int z;
        Vector2 factor;      // how much a camera's scroll moves it: 1, 0 (CanvasLayer), a Parallax2D's scale
        bool affine;         // needs a matrix (rotated, scaled or flipped)
        AffineMatrix matrix; // screen -> texture, if affine
        uint8_t opacity;     // 1..16 (16: opaque; 0 isn't collected)
    };

    void collect(const Node &node, int parentZ, Vector2 factor);
    void finishScreen(Engine engine, const ScreenLayout &layout, DisplayState &out); // after collect()
    // World -> screen for a screen and a scroll factor: subtract this (whole pixels).
    void shiftFor(int screen, Vector2 factor, const ScreenLayout &layout, int &x, int &y) const;
    void buildScreen(Engine engine, const ScreenLayout &layout, ScreenState &out);
    void buildImages(Engine engine, const ScreenLayout &layout, ScreenState &out);
    // Copy the window of an image's cells (cellsWide x cellsHigh, row by row) that starts
    // at cell (col0, row0), each non-zero entry plus `add`.
    static void fillCells(const uint16_t *cells, int cellsWide, int cellsHigh, uint16_t add, int col0, int row0,
                          ImageMap &map);
    // The same for a tile map: each 8x8 cell from its tile's block in the tile set's
    // image, flipped with the tile.
    // `clock`: the tick that animated tiles are shown at (TileSet::shownTile).
    static void fillTiles(const TileMapData &data, uint16_t add, int col0, int row0, uint32_t clock, ImageMap &map);

    // What an image layer's window was built from, to skip rebuilding it.
    struct ImageWindowSource
    {
        const void *source = nullptr; // the Texture or the Keyboard
        uint32_t version = 0;         // a Keyboard's cells change without moving; so do animated tiles
        int col0 = 0, row0 = 0, tiles = -1, palette = -1; // col0, row0: the window's first cell
        bool operator==(const ImageWindowSource &) const = default;
    };
    ImageWindowSource imageKeys_[ENGINE_COUNT][IMAGE_LAYERS];
    ImageMap imageMaps_[ENGINE_COUNT][IMAGE_LAYERS];         // the windows, as last built
    uint32_t imageVersions_[ENGINE_COUNT][IMAGE_LAYERS] = {}; // +1 per rebuild

    CollectedSprite items_[MAX_COLLECTED];
    OamOwners *ownerRecord_ = nullptr;
    int count_ = 0;
    const Label *labels_[MAX_LABELS];
    int labelCount_ = 0;
    const Background2D *backgrounds_[MAX_BACKGROUNDS];
    int backgroundZ_[MAX_BACKGROUNDS];
    int backgroundOrder_[MAX_BACKGROUNDS];
    Vector2 backgroundFactor_[MAX_BACKGROUNDS];
    int backgroundCount_ = 0;
    const TileMapLayer *tileLayers_[MAX_TILE_LAYERS];
    int tileLayerZ_[MAX_TILE_LAYERS], tileLayerOrder_[MAX_TILE_LAYERS];
    Vector2 tileLayerFactor_[MAX_TILE_LAYERS];
    int tileLayerCount_ = 0;
    const Keyboard *keyboards_[MAX_KEYBOARDS];
    int keyboardZ_[MAX_KEYBOARDS];
    Vector2 keyboardFactor_[MAX_KEYBOARDS];
    uint32_t animationClock_ = 0; // builds so far (one per 1/60 s): animated tiles' clock
    Vector2 scroll_[ENGINE_COUNT]; // each screen's camera view minus the fixed layout's (0 without one)
    // Per screen: the z of what each image layer shows, and whether it shows anything.
    int layerZ_[ENGINE_COUNT][IMAGE_LAYERS];
    bool layerUsed_[ENGINE_COUNT][IMAGE_LAYERS];
    int layerOpacity_[ENGINE_COUNT][IMAGE_LAYERS] = {}; // what it shows: 0..16 (16: opaque)
    int spriteAlpha_[ENGINE_COUNT] = {-1, -1};         // the frontmost translucent sprite's opacity; -1: none
    void setAlpha(Engine engine, ScreenEffects &effects); // the screen's alpha level and translucent layers
    // Children of y-sorted nodes, being walked (a stack of slices).
    static constexpr int MAX_YSORT = 512;
    const Node *ySorted_[MAX_YSORT];
    int ySortUsed_ = 0;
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
