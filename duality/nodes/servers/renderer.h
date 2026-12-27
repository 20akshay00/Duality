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
//      of its cells the screen sees plus a matrix (turned and scaled with its
//      node; display_state.h, ImageMap).
//   5. Engine effects: the scene's (screen_effects.h), as they are.
//   6. Over a hardware limit: sprites beyond 128 per screen are dropped, and
//      beyond 32 distinct matrices sprites are drawn unrotated. Both are
//      counted in stats() instead of failing.
//
// No hardware access here: it only fills in plain data, so it is tested on the PC.

#pragma once

#include "duality/core/math/linalg/transform.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/scalar/intrinsics.h" // DL_HOT
#include "duality/core/memory/engine_limits.h"
#include "duality/nodes/2d/canvas/sprite2d.h" // DrawAs
#include "duality/platform/display_state.h"
#include "duality/platform/screen_plan.h"
#include "duality/render/2d/bitmap_sprites.h"
#include "duality/render/2d/palette_tints.h"
#include "duality/render/3d/sprite_quads.h"

#include <cstdint>

class Background2D;
class GeometryList;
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

// Why a sprite was drawn as a quad (2D through 3D, docs/learning/3d.html section 5g), in the order checked.
enum class QuadReason : uint8_t
{
    Asked,    // drawAs Quad
    Large,    // no hardware sprite form: larger than 64 pixels, or imported for 3D only
    Order,    // behind another quad in the same place among the layers (all of the 3D layer is at one priority)
    Tint,     // tinted (a hardware sprite would need a palette copy)
    Alpha,    // its own alpha (a hardware sprite would be a bitmap sprite, or at the screen's level)
    Rotation, // turned or scaled with the 32 rotation matrices taken
    Count,    // past the 128 hardware sprites
};
constexpr int QUAD_REASONS = 7;

// Per sprite drawn as a quad, in the order drawn front to back (Renderer::recordQuads).
struct QuadOwner
{
    const Node2D *node = nullptr;
    const Texture *texture = nullptr;
    QuadReason reason = QuadReason::Asked;
};
struct QuadOwners
{
    static constexpr int MAX = 512;
    QuadOwner entries[MAX] = {};
    int count = 0;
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
    int windowsLeftOut[ENGINE_COUNT] = {};   // ScreenWindows past the screen's three hardware windows
    int alphaMismatches[ENGINE_COUNT] = {};  // translucent sprites and layers drawn at another's opacity
                                              // (one alpha level per screen: the frontmost's)
    int tintsLeftOut[ENGINE_COUNT] = {};     // tinted things drawn untinted: no palette slot was free
    int tintedPalettes[ENGINE_COUNT] = {};   // tinted palette copies in use (PaletteTints)
    int bitmapSprites[ENGINE_COUNT] = {};    // see-through sprites drawn as bitmaps (their own alpha)
    int gradientsLeftOut[ENGINE_COUNT] = {}; // backdrop colours per line dropped: the other screen has the DMA
    int layerMissing[ENGINE_COUNT] = {};     // backgrounds / tile maps on a layer the screen's plan lacks
    // Sprites drawn through 3D (the main engine, when it shows 3D).
    int quads = 0;                           // sprites drawn as quads
    int quadReasons[QUAD_REASONS] = {};      // why, by QuadReason
    int quadsOutOfOrder = 0;   // drawn in the wrong order: quads in another place among the layers than the
                               // frontmost quad's, or hardware sprites (drawAs Sprite) behind a quad drawn in front
    int quadsOverBudget = 0;   // wanted as quads, drawn as hardware sprites: the 3D list or polygons were full
    int quadsNotShown = 0;     // sprites with only a quad form where no quad can be drawn (no 3D on that screen)
    int overbrightLeftOut = 0; // overbright quads drawn without their brightening: the toon table's 32 entries
                               // (one per red level of the tint, nudged up to 2 steps) were taken
    int imageMicros = 0;              // time spent on image-layer windows this frame
    int spriteMicros = 0;             // time spent placing sprites (OAM) this frame
    int lineMicros = 0;               // time spent composing the line tables this frame
};

class ScreenWindow;
class LayerEffect;
class ScreenEffect;
class RawLineEffect;

class Renderer
{
public:
    // core/memory/engine_limits.h (a game's Project Settings > Engine limits).
    static constexpr int MAX_COLLECTED = DL_SPRITES_CONSIDERED; // sprites considered per frame
    static constexpr int MAX_LABELS = DL_LABELS;                // labels in the tree
    static constexpr int MAX_BACKGROUNDS = DL_BACKGROUNDS;      // Background2D nodes in the tree
    static constexpr int MAX_KEYBOARDS = DL_KEYBOARDS;          // Keyboard nodes in the tree
    static constexpr int MAX_TILE_LAYERS = DL_TILE_LAYERS;      // TileMapLayer nodes in the tree
    static constexpr int MAX_SCREEN_WINDOWS = DL_SCREEN_WINDOWS; // ScreenWindow nodes in the tree
    static constexpr int MAX_LINE_EFFECTS = DL_LINE_EFFECTS; // of each kind (LayerEffect, ScreenEffect, RawLineEffect)

    // Both screens from one tree (a frame of its own: beginFrame + build + composeLines).
    void build(const Node &root, const ScreenLayout &layout, DisplayState &out);

    // The frame's last step, after every tree is built and the transitions applied: each
    // screen's windows and, where anything changes from line to line, its line table
    // (display_state.h, LineTable): the layers' placement, then a transition's mask,
    // which takes the windows while it runs (docs/learning/compositor.html).
    void composeLines(DisplayState &out);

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
    // The same for the sprites drawn as quads (the resource monitor's).
    void recordQuads(QuadOwners *record) { quadRecord_ = record; }

    // 2D through 3D: the frame's 3D command list (SceneStage's; nullptr: no quads, as in a plain
    // build). While the main engine's plan shows 3D, sprites may become quads (Auto, drawAs); they
    // are kept in quads() and written by emitQuads() after the 3D nodes' commands. A finished list
    // (render run again without a new frame's commands) gets the same choices, nothing written.
    void setGeometry(GeometryList *list) { geometry_ = list; }
    // Toon / Highlight meshes have the 3D toon table this frame (renderer_3d.h): overbright quads
    // draw without their brightening (counted), and the table and HIGHLIGHT are left to the 3D side.
    void setToonTableTaken(bool taken) { toonTableTaken_ = taken; }
    const SpriteQuads &quads() const { return quads_; }
    void emitQuads(GeometryList &list) const { quads_.emit(list); }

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
        Color modulate;      // Node2D::drawnModulate: the tint and alpha (an alpha of 0 isn't collected)
        uint8_t mosaic;      // Node2D::drawnMosaic
        bool window;         // drawn as the object window's shape (Sprite2D::asWindow)
        DrawAs drawAs;
        int16_t offsetX = 0, offsetY = 0; // a nine-patch piece's centre from its node's position
    };
    // 2D through 3D.
    GeometryList *geometry_ = nullptr;
    bool toonTableTaken_ = false;
    SpriteQuads quads_;
    QuadOwners *quadRecord_ = nullptr;
    int quadBand_ = 0; // the main engine's 3D layer's priority this frame (1..3; 0: no quad yet)
    // Overbright quads: the toon table this frame (entry i: the brightening of quads whose red is i).
    uint16_t toon_[32] = {};
    uint32_t toonUsed_ = 0; // bit i: entry i taken
    bool brighten(Color modulate, SpriteQuad &quad); // false: no entry free
    bool quadsShown(Engine engine) const; // sprites may become quads on it this frame
    // Why item i (on the main engine) should be a quad, or false to stay a hardware sprite.
    bool wantsQuad(const CollectedSprite &item, int band, const ScreenState &out, QuadReason &reason) const;
    // 1: added; 0: no room (the list, its polygons or vertices, or quads_); -1: nothing of it on the screen.
    int addQuad(const CollectedSprite &item, int shiftX, int shiftY, QuadReason reason);

    void collect(const Node &node, int parentZ, Vector2 factor);
    void finishScreen(Engine engine, const ScreenLayout &layout, DisplayState &out); // after collect()
    // World -> screen for a screen and a scroll factor: subtract this (whole pixels).
    void shiftFor(int screen, Vector2 factor, const ScreenLayout &layout, int &x, int &y) const;
    void buildScreen(Engine engine, const ScreenLayout &layout, ScreenState &out);
    int spritePalette(Engine engine, const Texture &texture, Color modulate);
    void applyTint(Engine engine);
    static int imageLayerOf(Engine engine, const char *name);
    static int layerOf(Engine engine, const char *name, LayerRole role);
    void buildBitmap(Engine engine, const ScreenLayout &layout, int layer, ImageLayerState &state);
    const Texture *shownBitmap_[ENGINE_COUNT][IMAGE_LAYERS] = {}; // what each Bitmap layer shows, at which version
    uint32_t shownBitmapVersion_[ENGINE_COUNT][IMAGE_LAYERS] = {};
    uint32_t planGeneration_[ENGINE_COUNT] = {}; // the screen plan's generation last seen
    int32_t shownBackdrop_[ENGINE_COUNT] = {-1, -1}; // as last written (-1: not yet)
    void buildImages(Engine engine, const ScreenLayout &layout, ScreenState &out);
    // A rectangle of an image's cells, and where they go in the map: image cell (c, r) at
    // map cell ((c - baseCol) & 63, (r - baseRow) & 63). A window starting at the map's
    // corner has its first cell as base; a ring (display_state.h) has base (0, 0).
    struct CellRect
    {
        int col0 = 0, row0 = 0, cols = 0, rows = 0;
        int baseCol = 0, baseRow = 0;
        CellRect shifted(int dx, int dy) const { return {col0 - dx, row0 - dy, cols, rows, baseCol - dx, baseRow - dy}; }
    };
    // The map's rows (or columns) a rectangle covers, as bits.
    static uint64_t mapRows(const CellRect &r);
    static uint64_t mapCols(const CellRect &r);
    static void blankCells(const CellRect &r, ImageMap &map);
    // Copy a rectangle of an image's cells (cellsWide x cellsHigh, row by row), each non-zero
    // entry plus `add`. Cells outside the image are left as they are (blank).
    static void fillCells(const uint16_t *cells, int cellsWide, int cellsHigh, uint16_t add, const CellRect &r,
                          ImageMap &map);
    // Where an image of w x h pixels, placed by `global` and seen through the shift,
    // lands: its window of cells and the layer's matrix. False: not on the screen.
    struct ImageWindow
    {
        int col0 = 0, row0 = 0, cols = 0, rows = 0;
        int16_t pa = 256, pb = 0, pc = 0, pd = 256;
        int32_t refX = 0, refY = 0;
        bool unturned = false; // only moved: shown through a ring
    };
    static bool imageWindow(const Transform2D &global, int shiftX, int shiftY, int w, int h,
                            const ScreenLayout &layout, ImageWindow &out);
    // A repeating picture (Background2D / TileMapLayer `repeat`): the whole map filled with its
    // copies, wrapping, so it shows wherever it's placed; the placement from the map's corner,
    // taken modulo the map. False only for a transform it can't show (squashed flat, or scaled
    // down past 1/128).
    static bool repeatWindow(const Transform2D &global, int shiftX, int shiftY, ImageWindow &out);
    // The same for a tile map: each 8x8 cell from its tile's block in the tile set's
    // image, flipped with the tile.
    // `clock`: the tick that animated tiles are shown at (TileSet::shownTile).
    static void fillTiles(const TileMapData &data, uint16_t add, const CellRect &r, uint32_t clock, ImageMap &map);
    // Calls f(const MapCellRect &) for each animated tile of the map in a rectangle of image cells.
    template <class F> static void forEachAnimatedTile(const TileMapData &data, const CellRect &r, F f);

    // What an image layer's window was built from, to skip rebuilding it.
    struct ImageWindowSource
    {
        const void *source = nullptr; // the Texture or the Keyboard
        uint32_t version = 0;         // a Keyboard's cells change without moving
        int col0 = 0, row0 = 0, tiles = -1, palette = -1; // col0, row0: the window's first cell
        int cols = 0, rows = 0;                            // its size
        int whole = 0; // 0: the part the screen sees; 1: the whole image (a LayerEffect's); 2: repeated
        bool ring = false; // in a ring, the window moves without a rebuild (col0, row0 are 0)
        bool operator==(const ImageWindowSource &) const = default;
    };
    ImageWindowSource imageKeys_[ENGINE_COUNT][IMAGE_LAYERS];
    ImageMap imageMaps_[ENGINE_COUNT][IMAGE_LAYERS];         // the windows, as last built
    CellRect imageRects_[ENGINE_COUNT][IMAGE_LAYERS];        // where each window is now
    // The last change drawn of a map whose cells change (CellChanges); 0: none.
    uint32_t imageChanges_[ENGINE_COUNT][IMAGE_LAYERS] = {};
    // When the animated tiles last drawn began to show (TileSet::lastAnimationChange).
    uint32_t imageAnimationSteps_[ENGINE_COUNT][IMAGE_LAYERS] = {};
    // A ring scrolled further than this in a frame is refilled whole (strips that wide cost as much).
    static constexpr int RING_STEP_MAX = 8;
    // How far around its window a streamed map's chunks are read ahead, in image cells (64 px).
    static constexpr int MAP_PREFETCH_CELLS = 8;
    LineTable lineTables_[2][ENGINE_COUNT]; // two per screen, in turn (the DS reads last frame's)
    int lineBuffer_ = 0;
    uint32_t imageVersions_[ENGINE_COUNT][IMAGE_LAYERS] = {}; // +1 per rebuild

    CollectedSprite items_[MAX_COLLECTED]; // in walk order
    // The draw order: items_ sorted through these small records, not the entries themselves (moving
    // 56-byte entries made sorting 64 particles cost about 680 us in melonDS).
    struct SortedSprite
    {
        int32_t sortKey;
        uint16_t index; // into items_
    };
    SortedSprite sorted_[MAX_COLLECTED];
    static_assert(MAX_COLLECTED <= 65536, "SortedSprite::index is 16 bits");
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
    PaletteTints tints_; // tinted palette copies (Node2D::modulate)
    BitmapSprites bitmaps_; // sprites drawn at their own alpha
    // Labels on each screen this frame (after their update): how many, how many see-through,
    // the first see-through one's level (labels share one layer: BG1).
    int labelsShown_[ENGINE_COUNT] = {}, labelsTranslucent_[ENGINE_COUNT] = {}, labelLevel_[ENGINE_COUNT] = {};
    int labelsMosaic_[ENGINE_COUNT] = {}, labelMosaic_[ENGINE_COUNT] = {}; // pixelated labels, their largest size
    int layerMosaic_[ENGINE_COUNT][IMAGE_LAYERS] = {}; // what each image layer shows: its node's mosaic
    void setLabelAlpha(Engine engine, ScreenEffects &effects);

    // The compositor's nodes, as collected, then per screen (finishScreen: placeWindows).
    const ScreenWindow *screenWindows_[MAX_SCREEN_WINDOWS];
    Vector2 screenWindowFactor_[MAX_SCREEN_WINDOWS];
    int screenWindowCount_ = 0;
    const LayerEffect *layerEffects_[MAX_LINE_EFFECTS];
    const ScreenEffect *screenEffects_[MAX_LINE_EFFECTS];
    const RawLineEffect *rawEffects_[MAX_LINE_EFFECTS];
    int layerEffectCount_ = 0, screenEffectCount_ = 0, rawEffectCount_ = 0;
    struct PlacedWindow
    {
        bool used = false;
        bool ellipse = false;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0; // screen pixels, x0 <= x < x1, y0 <= y < y1
        uint8_t inside = window_rule::ALL;
    };
    PlacedWindow placedWindows_[ENGINE_COUNT][WINDOWS];
    uint8_t outsideRule_[ENGINE_COUNT] = {window_rule::ALL, window_rule::ALL};
    // Per screen, the line effects that apply to it (placeWindows, and the Labels' after their update):
    // layer effects with the layer they change (TEXT_LAYER: the Labels'; THREE_D_LAYER: the 3D picture on BG0).
    static constexpr uint8_t TEXT_LAYER = IMAGE_LAYERS, THREE_D_LAYER = IMAGE_LAYERS + 1;
    struct AttachedLayerEffect
    {
        const LayerEffect *effect;
        uint8_t layer; // ImageLayer, TEXT_LAYER or THREE_D_LAYER
    };
    AttachedLayerEffect layerEffectsFor_[ENGINE_COUNT][MAX_LINE_EFFECTS];
    const ScreenEffect *screenEffectsFor_[ENGINE_COUNT][MAX_LINE_EFFECTS];
    const RawLineEffect *rawEffectsFor_[ENGINE_COUNT][MAX_LINE_EFFECTS];
    int layerEffectCountFor_[ENGINE_COUNT] = {}, screenEffectCountFor_[ENGINE_COUNT] = {},
        rawEffectCountFor_[ENGINE_COUNT] = {};
    const Node *layerNode_[ENGINE_COUNT][IMAGE_LAYERS] = {}; // what each image layer shows (buildImages)
    void placeWindows(Engine engine, const ScreenLayout &layout); // and the screen and raw effects
    void attachLayerEffects(Engine engine);                      // the image layers' (after buildImages)
    void attachTextEffects(Screens screens);                     // the Labels' (after their update)
    DL_HOT void buildLineTables(DisplayState &out); // composeLines, timed (stats_.lineMicros)
    DL_HOT void runLayerEffects(int screen, LineTable &table, const ScreenEffects &e);
    DL_HOT void runScreenEffects(int screen, LineTable &table, const ScreenEffects &e);
    static uint16_t windowSpan(const PlacedWindow &window, int y);
    static uint16_t latchSafeSpan(uint16_t span, uint16_t nextLine);
    int spriteAlpha_[ENGINE_COUNT] = {-1, -1};         // the frontmost translucent sprite's opacity; -1: none
    int spriteMosaic_[ENGINE_COUNT] = {1, 1};          // the largest mosaic of the sprites drawn
    void setAlpha(Engine engine, ScreenEffects &effects); // the screen's alpha level and translucent layers
    // Children of y-sorted nodes, being walked (a stack of slices), each with its sort key: its y times
    // MAX_YSORT plus its place among its siblings, so an in-place sort keeps equal y in tree order.
    static constexpr int MAX_YSORT = DL_YSORT_CHILDREN;
    struct YSorted
    {
        const Node *node;
        int32_t key;
    };
    YSorted ySorted_[MAX_YSORT];
    int ySortUsed_ = 0;
    int keyboardCount_ = 0;
    int treeOrder_ = 0;
    RenderStats stats_;
};

namespace render {

// The shared 256-colour sprite palette, the same on both screens.
// Entry 0 is transparent; colours are rgb15 (duality/core/color.h).
void setPalette(int first, const uint16_t *colors, int count);

// The colour shown where nothing is drawn, on both screens (a ScreenEnvironment's
// backdrop overrides it on its screens).
void setBackdrop(uint16_t color);
extern uint16_t defaultBackdrop; // as set

} // namespace render
