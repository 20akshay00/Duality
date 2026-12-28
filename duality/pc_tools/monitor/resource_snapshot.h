// ResourceSnapshot: what the game uses of the DS's fixed resources, read from the
// engine's own books after a frame is built (the PC host's resource monitor, F4).
// PC only; plain data, no SDL or ImGui.
//
// Two levels, so the monitor costs little while its window is closed:
//   counters   numbers with a capacity (sprites of 128, VRAM blocks of 1024, ...);
//              collected every frame, so high-water marks (counter_marks.h) are
//              right even for what happened while the window was closed;
//   details    who uses what: OAM entries and their nodes, VRAM runs and their
//              textures, palette slots, node types, pools, sounds; collected only
//              while the window is open.
//
// The numbers come from the engine's allocators and lists (the same ones that
// panic when full), so they are exact, with one exception: node sizes are the
// PC's (sizeof with 8-byte pointers), larger than on the DS.
//
// Nothing here keeps a pointer that it dereferences later: names are copied, and
// node and texture pointers are kept only to compare with (which row is selected).

#pragma once

#include "duality/pc_tools/monitor/effect_log.h"
#include "duality/platform/display_state.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class DisplayEmulator;
struct OamOwners;
struct QuadOwners;
class Node;
class Texture;
struct TypeInfo;
struct SoundEntry;

// The counters, one per resource and screen. COUNTER_INFO (resource_snapshot.cpp)
// gives each a name and a capacity.
enum class Counter : uint8_t
{
    SpritesTop, SpritesBottom,           // OAM entries, of 128
    MatricesTop, MatricesBottom,         // affine matrices, of 32
    DroppedTop, DroppedBottom,           // sprites beyond 128 (not drawn)
    UnrotatedTop, UnrotatedBottom,       // sprites drawn unrotated: 32 matrices taken
    AlphaMismatchTop, AlphaMismatchBottom, // translucent things drawn at another's opacity
    WindowsLeftOutTop, WindowsLeftOutBottom, // ScreenWindows past the three hardware windows
    TintsLeftOutTop, TintsLeftOutBottom, // tinted things drawn untinted: no palette slot free
    BitmapSpritesTop, BitmapSpritesBottom, // see-through sprites drawn as bitmaps (their own alpha)
    LayerMissingTop, LayerMissingBottom, // backgrounds on a layer the screen plan doesn't have
    SpriteVramTop, SpriteVramBottom,     // sprite VRAM, 128-byte blocks of 1024
    ImageTilesTop, ImageTilesBottom,     // image-layer tiles (BG2/BG3), of 1024
    LabelTilesTop, LabelTilesBottom,     // label tiles (BG1), of 1023
    Palettes4Top, Palettes4Bottom,       // 4bpp sprite palettes, of 16
    Palettes8Top, Palettes8Bottom,       // 8bpp extended sprite palettes, of 15
    BgPalettesTop, BgPalettesBottom,     // extended background palettes, of 16
    LabelPalettesTop, LabelPalettesBottom, // label palettes, of 15
    SceneMemory,                         // bytes of scene memory (PC sizes)
    FrameMemory,                         // bytes of the frame's scratch memory
    Nodes,                               // nodes in the tree
    Connections,                         // signal connections, of DL_CONNECTIONS
    Tweens,                              // running tweens, of DL_TWEENS
    TweenSteps,                          // their steps, of DL_TWEEN_STEPS
    Coroutines,                          // coroutines running, of DL_COROUTINES
    CoroutineFrameLargest,               // the largest coroutine frame since start-up, of DL_COROUTINE_FRAME_BYTES
    GroupMemberships,                    // {group, node} pairs, of DL_GROUP_MEMBERSHIPS
    Effects,                             // sound effects playing, of 16 channels
    StreamGaps,                          // times streamed music ran dry since it started
    MapChunks,                           // chunks of streamed maps in RAM, of DL_MAP_CHUNKS
    MapChunkStalls,                      // chunks read because a cell was asked for before it was prefetched
    Polygons3D,                          // polygons the 3D hardware keeps, of 2048 (GeometryEngine)
    Vertices3D,                          // vertices it keeps, of 6144
    BusiestLine3D,                       // the most polygons on one line of the 3D picture (RenderingEngine)
    GeometryWords,                       // the 3D command list's own words, of DL_GEOMETRY_WORDS
    GeometryWordsSent,                   // words sent to the 3D hardware: own and the meshes' (calls)
    GeometryCalls,                       // meshes sent from where they are, of DL_GEOMETRY_CALLS
    MeshesCulled3D,                      // meshes left out by the box test (outside the view)
    OutlinesLeftOut3D,                   // outline colours drawn in another's colour (Frame3D::outlinesLeftOut)
    ParticleRoom,                        // particles' room taken by Particles3D layers, of DL_PARTICLES
    ParticlesDrawn,                      // particles drawn as quads this frame (Frame3D::particles)
    Sprites3DDrawn,                      // Sprite3Ds drawn as quads this frame (Frame3D::sprites)
    TextureMemory3D,                     // bytes of 3D texture memory taken, of what the recipe maps
    TexturePalettes3D,                   // bytes of 3D texture palette memory taken, of the recipe's
    QuadSprites,                        // sprites drawn as quads (2D through 3D)
    QuadsOutOfOrder,                     // drawn in the wrong order around quads
    QuadsOverBudget,                     // wanted as quads, drawn as hardware sprites: the 3D list was full
    OverbrightLeftOut,                   // overbright quads drawn without brightening: toon table full
    // ink's fixed limits (DL_INK_*), the most any loaded story uses; in LoadedStory::limitUses' order.
    InkStringBytes, InkStrings, InkGlobalVariables, InkRuntimeStack, InkReferenceStack, InkEvalStack,
    InkContainerDepth, InkThreadDepth, InkChoices, InkActiveTags, InkOutputSize, InkLists, InkListFlags,
    InkEditableLists, InkVariableObservers,
};
constexpr int COUNTER_COUNT = int(Counter::InkVariableObservers) + 1;
constexpr int INK_COUNTERS = int(Counter::InkVariableObservers) - int(Counter::InkStringBytes) + 1;

struct CounterInfo
{
    const char *name;
    int capacity;     // 0: no fixed limit shown
    const char *unit; // "" or "B"
    bool failure = false; // counts things that went wrong (sprites not drawn): any is bad
    const char *help = ""; // what it is, in plain words (the monitor's tooltips)
};
const CounterInfo &counterInfo(Counter counter);

// How long a copied name may be (longer ones are cut).
constexpr int MONITOR_NAME_CHARS = 48;

// One OAM entry and what it was built from.
struct SpriteRow
{
    const Node *node; // to compare with only
    char name[MONITOR_NAME_CHARS];
    const char *type;    // the node's registered type (a static string)
    const char *texture; // a static string (textures are globals)
    OamEntry oam;
};

// A sprite drawn as a quad (2D through 3D), and why.
struct QuadRow
{
    const Node *node; // to compare with only
    char name[MONITOR_NAME_CHARS];
    const char *texture; // a static string
    const char *reason;  // a static string
};

// Who holds a run of blocks in one of a screen's VRAM pools.
enum class VramOwnerKind : uint8_t
{
    Texture,    // a sprite texture
    Background, // a background texture (Background2D, a tile set's image)
    Keyboard,   // a Keyboard node's generated image
    Label,      // a Label's strip of tiles
    Reserved,   // tile 0 of a background pool: always blank
    Unknown,    // allocated, but no owner found (a bug, or an owner the monitor doesn't know)
    NotMapped,  // a 3D texture slot the VRAM recipe doesn't give to 3D
    Engine,     // held by the engine itself (3D: the solid colours, the shared palette, the rear plane)
};

struct VramRun
{
    int first, count; // blocks
    VramOwnerKind kind;
    char name[MONITOR_NAME_CHARS];
    const void *owner; // Texture, Keyboard or Label: to compare with only
    int users;         // nodes sharing it (textures), else 1
    int bytes = 0;     // exact size, where runs are smaller than blocks (3D memory); 0: count x block bytes
};

// One pool of blocks on one screen: sprite VRAM, the image tile pool or the label tiles.
struct VramMap
{
    static constexpr int MAX_BLOCKS = 1024;
    const char *title = "";
    int blocks = 0, blockBytes = 0;
    std::vector<VramRun> runs;   // largest first
    int16_t runAt[MAX_BLOCKS];   // per block: its run's index in `runs`, or -1 if free
    int used = 0, largestFree = 0;
    int notMapped = 0; // blocks of NotMapped runs: neither used nor free
};

struct PaletteSlotRow
{
    int users = 0, colours = 0;     // colours: entries 1..colours
    uint16_t colors[256] = {};      // copied, rgb15
    std::vector<const char *> owners; // texture or node names (static strings or scene data)
    bool shared = false;            // slot 0 of the 8bpp sprite palettes: procedural textures
};

struct PaletteBank
{
    const char *title = "";
    std::vector<PaletteSlotRow> slots;
};

struct NodeTypeRow
{
    const TypeInfo *type;
    int count;
    size_t bytes; // count x sizeof on the PC
};

struct PoolRow
{
    const char *scene;
    int active, capacity;
    size_t bytes; // capacity x slot bytes
    bool grows;   // takes more slots when they are all in use: full slots are no warning
};

// A node's meshes drawn this frame (its calls in the 3D command list), summed.
struct MeshDrawRow
{
    const Node *node; // to compare with only
    char name[MONITOR_NAME_CHARS];
    char mesh[MONITOR_NAME_CHARS];
    int surfaces = 0;            // calls (a shadow volume's surface counts twice)
    int polygons = 0, vertices = 0; // as sent, before the hardware drops back faces and off-screen ones
    int bytes = 0;               // of the meshes' commands sent
};

// A Particles3D node.
struct ParticleRow
{
    const Node *node; // to compare with only
    char name[MONITOR_NAME_CHARS];
    int layers = 0;
    int alive = 0; // its particles alive (each drawn is one polygon)
};

struct ResourceSnapshot
{
    int counters[COUNTER_COUNT] = {};
    int operator[](Counter c) const { return counters[int(c)]; }

    // Details (collectDetails).
    std::vector<SpriteRow> sprites[ENGINE_COUNT];
    std::vector<QuadRow> quads; // front to back
    VramMap spriteVram[ENGINE_COUNT], imageTiles[ENGINE_COUNT], labelTiles[ENGINE_COUNT];
    PaletteBank palettes[ENGINE_COUNT][4]; // 4bpp sprites, 8bpp sprites, backgrounds, labels
    std::vector<NodeTypeRow> nodeTypes;   // most bytes first
    std::vector<PoolRow> pools;
    std::vector<PlayingEffect> effects;
    const SoundEntry *music = nullptr, *jingle = nullptr;
    VramMap textureMemory3D, texturePalettes3D; // runs may be smaller than a block: VramRun::bytes
    std::vector<MeshDrawRow> meshDraws;         // most polygons first
    std::vector<ParticleRow> particleEmitters;  // most alive first
};

// Which node drew each call of the frame's 3D list (SceneStage::recordCallOwners fills it).
struct CallOwnerRecord
{
    const Node *const *nodes = nullptr;
    int count = 0; // valid entries: min(record capacity, the list's calls)
};

// Fill in the counters (every frame).
void collectCounters(const DisplayEmulator &display, const DisplayState &state, ResourceSnapshot &out);

// Fill in the details (while the monitor's window is open). Call after collectCounters.
// `owners`: the renderer's record of which sprite each OAM entry came from; `quads`: of the sprites
// it drew as quads; `calls`: of the meshes in the 3D list.
void collectDetails(const DisplayEmulator &display, const DisplayState &state, const OamOwners &owners,
                    const QuadOwners &quads, CallOwnerRecord calls, ResourceSnapshot &out);
