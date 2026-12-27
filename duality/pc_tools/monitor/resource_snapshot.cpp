#include "duality/pc_tools/monitor/resource_snapshot.h"

#include "duality/app.h"
#include "duality/audio/audio.h"
#include "duality/audio/music_stream.h"
#include "duality/render/2d/map_chunk_cache.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/object/group_memberships.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/tween.h"
#include "duality/pc_tools/pc_tools.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/text/label_text.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"
#include "duality/render/textures/textures_3d.h"
#include "duality/story/loaded_story.h"
#include "config.h" // inkcpp's limits (DL_INK_*)

#include <algorithm>
#include <cstdio>

namespace {

constexpr int EFFECT_CHANNELS = 16;

// Plain names (the two screens' counters share one: the monitor shows them side by side),
// and what each is, for the monitor's tooltips.
const char *const SPRITES_HELP = "Hardware sprites on this screen: each Sprite2D, AnimatedSprite2D or button "
                                 "shown is one. 128 per screen; past that, sprites aren't drawn.";
const char *const SLOTS_HELP = "Each rotated or scaled sprite needs one (sprites with the same rotation and scale "
                               "share it). 32 per screen; past that, sprites are drawn unrotated.";
const char *const DROPPED_HELP = "Sprites past the 128 a screen can show, left out of the frame. Show fewer at "
                                 "once, or spread them over both screens.";
const char *const UNROTATED_HELP = "Rotated or scaled sprites drawn plain, because all 32 rotation/scale slots "
                                   "were taken.";
const char *const INK_HELP = "One of ink's fixed limits (a DL_INK_* setting), the most that any loaded story "
                             "(DialogueRunner) uses now. A story past one stops on the crash screen; "
                             "third_party/inkcpp/README.md lists them and how to raise one.";
const char *const ALPHA_HELP = "See-through sprites and layers (modulate's alpha below 255) drawn at another's "
                               "level: a screen has one alpha level, the frontmost's. Give them the same alpha.";
const char *const TINTS_HELP = "Tinted things (modulate not white) drawn untinted: each tinted palette needs a "
                               "palette slot of its own, and none was free. Things with the same art and tint "
                               "share one.";
const char *const BITMAPS_HELP = "See-through sprites drawn as bitmap sprites, because their alpha differs from the "
                                 "screen's (one level per screen for the rest). Each takes 2 bytes per pixel of "
                                 "sprite graphics: 4x a 16-colour texture, 2x a 256-colour one.";
const char *const MISSING_HELP = "Backgrounds and tile maps not shown because their `layer` names a layer the "
                                 "screen's plan doesn't have (project.json or the scene's \"screenPlan\").";
const char *const WINDOWS_HELP = "ScreenWindows left out: a screen has two shaped windows (rectangles, ellipses) "
                                 "and one made of sprites. The first ones in the tree get them.";
const char *const SPRITE_VRAM_HELP = "Video memory for sprite textures: 128 KB per screen with the 2D VRAM recipe, "
                                     "less with some 3D ones (docs/learning/3d.html). A texture is stored "
                                     "once however many sprites show it, once on each screen that shows it.";
const char *const IMAGE_TILES_HELP = "Tiles of background images (Background2D, tile maps): 1024 per screen. "
                                     "Identical tiles are stored once.";
const char *const LABEL_TILES_HELP = "Tiles that Labels draw their text into: a strip per Label, sized by its "
                                     "box. 1023 per screen.";
const char *const PALETTES4_HELP = "Textures with up to 15 colours use one of 16 small palettes per screen; "
                                   "textures with the same colours share one.";
const char *const PALETTES8_HELP = "Textures with more than 15 colours use one of 15 large palettes per screen; "
                                   "textures with the same colours share one.";
const char *const BG_PALETTES_HELP = "The palettes of background images: 16 per screen; images with the same "
                                     "colours share one.";
const char *const LABEL_PALETTES_HELP = "One per text colour (with its outline) in use: 15 per screen.";

// Not const: the sprite graphics' capacity follows the VRAM recipe (set by collectCounters).
CounterInfo COUNTER_INFO[COUNTER_COUNT] = {
    {"Sprites", MAX_SPRITES, "", false, SPRITES_HELP},
    {"Sprites", MAX_SPRITES, "", false, SPRITES_HELP},
    {"Rotation/scale slots", MAX_MATRICES, "", false, SLOTS_HELP},
    {"Rotation/scale slots", MAX_MATRICES, "", false, SLOTS_HELP},
    {"Sprites not drawn", 0, "", true, DROPPED_HELP},
    {"Sprites not drawn", 0, "", true, DROPPED_HELP},
    {"Sprites drawn unrotated", 0, "", true, UNROTATED_HELP},
    {"Sprites drawn unrotated", 0, "", true, UNROTATED_HELP},
    {"Drawn at another opacity", 0, "", true, ALPHA_HELP},
    {"Drawn at another opacity", 0, "", true, ALPHA_HELP},
    {"Windows left out", 0, "", true, WINDOWS_HELP},
    {"Windows left out", 0, "", true, WINDOWS_HELP},
    {"Drawn untinted", 0, "", true, TINTS_HELP},
    {"Drawn untinted", 0, "", true, TINTS_HELP},
    {"Bitmap sprites", MAX_SPRITES, "", false, BITMAPS_HELP},
    {"Bitmap sprites", MAX_SPRITES, "", false, BITMAPS_HELP},
    {"Not on a planned layer", 0, "", true, MISSING_HELP},
    {"Not on a planned layer", 0, "", true, MISSING_HELP},
    {"Sprite graphics", SPRITE_VRAM_BYTES, "B", false, SPRITE_VRAM_HELP},
    {"Sprite graphics", SPRITE_VRAM_BYTES, "B", false, SPRITE_VRAM_HELP},
    {"Background image tiles", IMAGE_TILES, "", false, IMAGE_TILES_HELP},
    {"Background image tiles", IMAGE_TILES, "", false, IMAGE_TILES_HELP},
    {"Text tiles", BG_TILES - 1, "", false, LABEL_TILES_HELP},
    {"Text tiles", BG_TILES - 1, "", false, LABEL_TILES_HELP},
    {"16-colour sprite palettes", sprite_palettes::SLOTS, "", false, PALETTES4_HELP},
    {"16-colour sprite palettes", sprite_palettes::SLOTS, "", false, PALETTES4_HELP},
    {"256-colour sprite palettes", sprite_palettes::SLOTS - 1, "", false, PALETTES8_HELP},
    {"256-colour sprite palettes", sprite_palettes::SLOTS - 1, "", false, PALETTES8_HELP},
    {"Background palettes", sprite_palettes::SLOTS, "", false, BG_PALETTES_HELP},
    {"Background palettes", sprite_palettes::SLOTS, "", false, BG_PALETTES_HELP},
    {"Text palettes", label_text::PALETTES, "", false, LABEL_PALETTES_HELP},
    {"Text palettes", label_text::PALETTES, "", false, LABEL_PALETTES_HELP},
    {"Scene memory", DL_SCENE_MEMORY, "B", false,
     "Where the scene's nodes live. Measured with the PC's sizes (8-byte pointers), a little larger than on the DS."},
    {"Per-frame scratch memory", 16 * 1024, "B", false,
     "Temporary memory the engine uses within a frame (sorting, text layout), emptied every frame."},
    {"Nodes", 0, "", false, "Nodes in the tree. No fixed limit: they take scene memory."},
    {"Signal connections", DL_CONNECTIONS, "", false,
     "Connected signals, such as a button's pressed to a method. A fixed pool (DL_CONNECTIONS)."},
    {"Tweens running", DL_TWEENS, "", false, "Animations made with createTween(). A fixed pool (DL_TWEENS)."},
    {"Tween steps", DL_TWEEN_STEPS, "", false,
     "The steps of the running tweens (each tweenProperty is one). A fixed pool (DL_TWEEN_STEPS)."},
    {"Coroutines running", DL_COROUTINES, "", false,
     "Functions waiting at a co_await, and the one running. A fixed pool (DL_COROUTINES)."},
    {"Largest coroutine", DL_COROUTINE_FRAME_BYTES, "B", false,
     "The most bytes one coroutine has needed since the game started: its local variables and waits. "
     "Each takes a frame of DL_COROUTINE_FRAME_BYTES; a bigger one panics."},
    {"Group memberships", GroupMemberships::CAPACITY, "", false,
     "Each node in each of its groups counts one, in the tree or not. A fixed pool (DL_GROUP_MEMBERSHIPS)."},
    {"Sound effects playing", EFFECT_CHANNELS, "", false,
     "Effects playing at once. The DS has 16 sound channels, shared with the music."},
    {"Music stream gaps", 0, "", true,
     "Times a streamed recording ran out and paused since it started: a frame (a scene load) took longer "
     "than the stream's buffer lasts, about a second (docs/learning/streaming.html)."},
    {"Map chunks", DL_MAP_CHUNKS, "", false,
     "Pieces of 32x32 cells of large maps (wider or taller than 64 cells) in RAM now, read from the card as "
     "the camera nears them. Full is normal: the piece used longest ago makes room. Set by project.json's "
     "\"limits\": { \"mapChunks\": N }, 2 KB each."},
    {"Map chunk stalls", 0, "", true,
     "Pieces of large maps read the moment they were needed, since the start: by collision or code far from "
     "the camera, a jump of the camera, or too few map chunks to hold what the screens show. Each costs a "
     "read from the card in that frame."},
    {"3D polygons", GX_MAX_POLYGONS, "", false,
     "Polygons the 3D hardware keeps this frame, of the 2048 it holds (it drops the rest): back faces and "
     "polygons wholly off screen don't count, polygons cut at the screen's edges do."},
    {"3D vertices", GX_MAX_VERTICES, "", false,
     "Vertices the 3D hardware keeps this frame, of the 6144 it holds. Strips share their vertices; a polygon "
     "cut at the screen's edges gains some."},
    {"3D busiest line", 0, "", false,
     "The most polygons that touch one line of the 3D picture. The DS draws the picture line by line while "
     "the screen shows it; a line crowded with many large polygons can run out of time and show wrong, "
     "which the PC doesn't copy. The limit depends on the polygons' sizes: check crowded scenes on a DS."},
    {"3D command list", DL_GEOMETRY_WORDS * 4, "B", false,
     "The frame's own 3D commands (matrices, materials, sprites drawn as quads), built during process() and "
     "sent to the hardware at the end of the frame. Its size is DL_GEOMETRY_WORDS (words of 4 bytes). Meshes "
     "don't take room in it: they are sent from where they are."},
    {"3D sent", 0, "B", false,
     "Everything sent to the 3D hardware this frame: the list's own commands and the meshes'. Sending takes "
     "time while the CPU waits for VBlank; app::showFrameTimes(true) shows how long on a DS."},
    {"3D meshes", DL_GEOMETRY_CALLS, "", false,
     "Meshes drawn this frame, each sent from where it is (a call in the 3D command list), of "
     "DL_GEOMETRY_CALLS."},
    {"3D meshes culled", 0, "", false,
     "Meshes left out this frame because their bounding box is wholly outside the camera's view (the "
     "geometry engine's box test): they cost nothing to send. Skinned meshes are always sent."},
    {"3D outline colours wrong", 0, "", true,
     "Materials' outline colours drawn in another colour this frame. The DS has 8 outline colours, one per "
     "group of 8 polygon IDs: outline colours take groups from the last down, and a material without one "
     "uses its polygonId's group. Past 8 colours, or when a plain polygonId falls in a group an outline "
     "colour took (give those materials small polygonIds), the outlines share a colour."},
    {"Particle room", DL_PARTICLES, "", false,
     "Particles that Particles3D layers have taken room for, of DL_PARTICLES (shared by the whole stage, in "
     "blocks of 32). A layer that finds too little room gets less and looks thinner: raise DL_PARTICLES in the "
     "Makefile, or lower layers' rates or lifetimes."},
    {"Particles drawn", 0, "", false,
     "Particles drawn this frame, each a square: one polygon and about 16 words of the 3D command list. Those "
     "behind the camera or fully faded aren't drawn."},
    {"Sprite3Ds drawn", 0, "", false,
     "Sprite3Ds drawn this frame, each a textured square standing in the world: one polygon and a few words of "
     "the 3D command list. Those behind the camera, larger than 16 m or fully transparent aren't drawn."},
    {"3D texture memory", 0, "B", false,
     "Video memory for 3D textures (materials' albedo textures, sprites drawn as quads, Sprite3Ds, particles), "
     "of what the VRAM recipe gives to 3D: 128 KB per texture slot (\"3D\" maps one; \"3DBigTextures\" and "
     "\"3DAllVram\" more). The 3D tab shows who holds what."},
    {"3D texture palettes", 0, "B", false,
     "Video memory for 3D textures' palettes, of what the VRAM recipe gives (up to 96 KB). Palette4 palettes "
     "take 8 bytes, Palette16 32, Palette256 512."},
    {"Sprites as quads", 0, "", false,
     "Sprites the 3D engine draws as textured squares on the screen showing 3D, instead of hardware sprites: "
     "tinted, see-through, larger than 64 pixels, past 128 or past 32 rotations (drawAs: Auto), or asked to "
     "(drawAs: Quad). Each is a polygon of the 2048 (docs/learning/3d.html, 5g)."},
    {"Out of order around quads", 0, "", true,
     "Sprites drawn in the wrong order: quads all share the 3D layer's place among the image layers (the "
     "frontmost quad's), and a hardware sprite (drawAs: Sprite) behind a quad still shows in front of it."},
    {"Quads over budget", 0, "", true,
     "Sprites that would be quads but were drawn as hardware sprites: the 3D command list or the polygons "
     "were full (raise DL_GEOMETRY_WORDS, or draw fewer)."},
    {"Overbright left out", 0, "", true,
     "Overbright quads (modulate above 1) drawn without their brightening: the 32 entries of the toon table "
     "were taken by other brightenings."},
    {"ink string bytes", DL_INK_STRING_BYTES, "B", false, INK_HELP},
    {"ink strings", DL_INK_STRINGS, "", false, INK_HELP},
    {"ink global variables", DL_INK_GLOBAL_VARIABLES, "", false, INK_HELP},
    {"ink runtime stack", DL_INK_RUNTIME_STACK, "", false, INK_HELP},
    {"ink reference stack", DL_INK_REFERENCE_STACK, "", false, INK_HELP},
    {"ink evaluation stack", DL_INK_EVAL_STACK, "", false, INK_HELP},
    {"ink container depth", DL_INK_CONTAINER_DEPTH, "", false, INK_HELP},
    {"ink thread depth", DL_INK_THREAD_DEPTH, "", false, INK_HELP},
    {"ink choices", DL_INK_CHOICES, "", false, INK_HELP},
    {"ink tags on a line", DL_INK_ACTIVE_TAGS, "", false, INK_HELP},
    {"ink output pieces", DL_INK_OUTPUT_SIZE, "", false, INK_HELP},
    {"ink lists", DL_INK_LISTS, "", false, INK_HELP},
    {"ink list items", DL_INK_LIST_FLAGS, "", false, INK_HELP},
    {"ink editable lists", DL_INK_EDITABLE_LISTS, "", false, INK_HELP},
    {"ink variable observers", DL_INK_VARIABLE_OBSERVERS, "", false, INK_HELP},
};

void set(ResourceSnapshot &out, Counter c, size_t value) { out.counters[int(c)] = int(value); }
Counter forScreen(Counter top, int screen) { return Counter(int(top) + screen); }

void copyName(char *to, const char *from)
{
    std::snprintf(to, MONITOR_NAME_CHARS, "%s", from && *from ? from : "(unnamed)");
}

// What a walk of the tree finds for the details.
struct TreeWalk
{
    std::vector<const Label *> labels;
    std::vector<const Keyboard *> keyboards;
    std::vector<const Particles3D *> particles;
    std::vector<NodeTypeRow> types;

    void visit(const Node &node)
    {
        const TypeInfo &type = node.type();
        auto row = std::find_if(types.begin(), types.end(), [&](const NodeTypeRow &r) { return r.type == &type; });
        if (row == types.end())
            types.push_back({&type, 1, type.size});
        else
        {
            row->count++;
            row->bytes += type.size;
        }
        if (node.is<Label>())
            labels.push_back(static_cast<const Label *>(&node));
        if (node.is<Keyboard>())
            keyboards.push_back(static_cast<const Keyboard *>(&node));
        if (node.is<Particles3D>())
            particles.push_back(static_cast<const Particles3D *>(&node));
        for (const Node &child : node.children())
            visit(child);
    }
};

// Starts a map: every block free.
void beginMap(VramMap &map, const char *title, int blocks, int blockBytes)
{
    map.title = title;
    map.blocks = blocks;
    map.blockBytes = blockBytes;
    map.runs.clear();
    std::fill(std::begin(map.runAt), std::end(map.runAt), int16_t(-1));
}

void addRun(VramMap &map, int first, int count, VramOwnerKind kind, const char *name, const void *owner, int users)
{
    VramRun run{first, count, kind, {}, owner, users};
    copyName(run.name, name);
    map.runs.push_back(run);
}

// Sorts the runs (largest first), marks each block with its run, counts. Not-mapped blocks are
// neither used nor free.
void finishMap(VramMap &map)
{
    auto bytes = [&](const VramRun &r) { return r.bytes > 0 ? r.bytes : r.count * map.blockBytes; };
    std::stable_sort(map.runs.begin(), map.runs.end(), [&](const VramRun &a, const VramRun &b) {
        if ((a.kind == VramOwnerKind::NotMapped) != (b.kind == VramOwnerKind::NotMapped))
            return b.kind == VramOwnerKind::NotMapped; // last in the table
        return bytes(a) > bytes(b);
    });
    for (int r = 0; r < int(map.runs.size()); r++)
        for (int b = map.runs[r].first; b < map.runs[r].first + map.runs[r].count && b < map.blocks; b++)
            map.runAt[b] = int16_t(r);
    map.used = 0;
    map.notMapped = 0;
    map.largestFree = 0;
    int free = 0;
    for (int b = 0; b < map.blocks; b++)
    {
        const int r = map.runAt[b];
        const bool notMapped = r >= 0 && map.runs[size_t(r)].kind == VramOwnerKind::NotMapped;
        map.notMapped += notMapped;
        map.used += r >= 0 && !notMapped;
        free = r >= 0 ? 0 : free + 1;
        map.largestFree = std::max(map.largestFree, free);
    }
}

// A run of `size` bytes from byte `start`, in a map whose blocks may hold several runs (3D memory):
// it marks every block it touches and keeps its exact size.
void addByteRun(VramMap &map, int32_t start, int32_t size, VramOwnerKind kind, const char *name, const void *owner,
                int users)
{
    const int first = start / map.blockBytes, last = (start + size - 1) / map.blockBytes;
    addRun(map, first, last - first + 1, kind, name, owner, users);
    map.runs.back().bytes = size;
}

// Who holds what in 3D texture memory and palette memory: textures' quad forms, textures_3d's own
// (solid colours, the shared palette), whole slots (the rear plane, unmapped slots).
void collect3DMemory(ResourceSnapshot &out)
{
    const TextureMemory &books = textures_3d::memory();
    const textures_3d::Texture3DHolders held = textures_3d::holders();

    VramMap &texels = out.textureMemory3D;
    beginMap(texels, "3D texture memory", VramMap::MAX_BLOCKS, TEXTURE_MEMORY_BYTES / VramMap::MAX_BLOCKS);
    const TextureMemory::TexelSpans &texelSpans = books.texelSpans();
    for (int i = 0; i < texelSpans.spanCount(); i++)
    {
        const auto &span = texelSpans.span(i);
        char name[MONITOR_NAME_CHARS];
        VramOwnerKind kind = VramOwnerKind::Unknown;
        const void *owner = nullptr;
        int users = 1;
        std::snprintf(name, sizeof name, "(unknown)");
        for (const Texture *t = Texture::first(); t && kind == VramOwnerKind::Unknown; t = t->next())
        {
            const UploadedTexture3D &q = t->quadUpload();
            if (!q.current())
                continue;
            if (q.texels.texelOffset == span.start || q.texels.blockIndexOffset == span.start)
            {
                kind = VramOwnerKind::Texture;
                owner = t;
                users = t->quadUsers();
                std::snprintf(name, sizeof name, "%s%s", t->name(),
                              q.texels.blockIndexOffset == span.start ? " (block indices)" : "");
            }
        }
        const bool wholeSlot = span.start % TEXTURE_SLOT_BYTES == 0 && span.size == TEXTURE_SLOT_BYTES;
        const int slot = span.start / TEXTURE_SLOT_BYTES;
        if (kind == VramOwnerKind::Unknown)
        {
            if (span.start == held.solidTexels)
            {
                kind = VramOwnerKind::Engine;
                std::snprintf(name, sizeof name, "solid colours' texels");
            }
            else if (wholeSlot && !((books.slotMask() >> slot) & 1))
            {
                kind = VramOwnerKind::NotMapped;
                std::snprintf(name, sizeof name, "slot %d (not mapped by the recipe)", slot);
            }
            else if (wholeSlot) // only the rear plane takes a slot whole (textures_3d::reserveRearPlane)
            {
                kind = VramOwnerKind::Engine;
                std::snprintf(name, sizeof name, "rear plane bitmap (slot %d)", slot);
            }
        }
        addByteRun(texels, span.start, span.size, kind, name, owner, kind == VramOwnerKind::NotMapped ? 0 : users);
    }
    finishMap(texels);

    VramMap &palettes = out.texturePalettes3D;
    const int paletteBytes = books.paletteBytes();
    int blockBytes = (paletteBytes + VramMap::MAX_BLOCKS - 1) / VramMap::MAX_BLOCKS;
    blockBytes = std::max(8, (blockBytes + 7) & ~7); // palettes start at multiples of 8
    beginMap(palettes, "3D texture palettes", (paletteBytes + blockBytes - 1) / blockBytes, blockBytes);
    const TextureMemory::PaletteSpans &paletteSpans = books.paletteSpans();
    for (int i = 0; i < paletteSpans.spanCount(); i++)
    {
        const auto &span = paletteSpans.span(i);
        const Texture *found = nullptr;
        for (const Texture *t = Texture::first(); t && !found; t = t->next())
            if (t->quadUpload().current() && t->quadUpload().paletteOffset == span.start)
                found = t;
        if (found)
            addByteRun(palettes, span.start, span.size, VramOwnerKind::Texture, found->name(), found, found->quadUsers());
        else if (span.start == held.sharedPalette)
            addByteRun(palettes, span.start, span.size, VramOwnerKind::Engine, "shared sprite palette", nullptr, 1);
        else if (std::find(held.solidPalettes, held.solidPalettes + held.solidColours, span.start) !=
                 held.solidPalettes + held.solidColours)
            addByteRun(palettes, span.start, span.size, VramOwnerKind::Engine, "solid colour (Toon/Highlight)", nullptr, 1);
        else
            addByteRun(palettes, span.start, span.size, VramOwnerKind::Unknown, "(unknown)", nullptr, 0);
    }
    finishMap(palettes);
}

// Each node's meshes drawn this frame: the list's calls, matched to the mesh surfaces they send.
void collectMeshDraws(const GeometryList &list, CallOwnerRecord calls, std::vector<MeshDrawRow> &out)
{
    out.clear();
    const int count = std::min(calls.count, list.callCount());
    for (int i = 0; i < count; i++)
    {
        const Node *node = calls.nodes[i];
        const GeometrySegment call = list.segment(2 * i + 1);
        const Mesh *mesh = nullptr;
        const MeshSurface *surface = nullptr;
        for (int m = 0; m < Mesh::count() && !surface; m++)
            for (int s = 0; s < Mesh::at(m).surfaceCount && !surface; s++)
                if (Mesh::at(m).surfaces[s].words == call.words)
                {
                    mesh = &Mesh::at(m);
                    surface = &mesh->surfaces[s];
                }
        auto row = std::find_if(out.begin(), out.end(), [&](const MeshDrawRow &r) { return r.node == node; });
        if (row == out.end())
        {
            MeshDrawRow fresh{node, {}, {}};
            copyName(fresh.name, node ? node->name() : nullptr);
            copyName(fresh.mesh, mesh ? mesh->name : "(not a known mesh)");
            out.push_back(fresh);
            row = out.end() - 1;
        }
        row->surfaces++;
        row->bytes += call.wordCount * 4;
        if (surface)
        {
            row->polygons += surface->polygons;
            row->vertices += surface->vertices;
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const MeshDrawRow &a, const MeshDrawRow &b) { return a.polygons > b.polygons; });
}

// Runs an allocator holds that no owner claimed.
template <int Blocks>
void addUnclaimed(VramMap &map, const BlockAllocator<Blocks> &blocks)
{
    for (int b = 0; b < Blocks; b++)
    {
        const int length = blocks.runLength(b);
        if (length == 0)
            continue;
        const bool claimed = std::any_of(map.runs.begin(), map.runs.end(), [&](const VramRun &r) { return r.first == b; });
        if (!claimed)
            addRun(map, b, length, VramOwnerKind::Unknown, "(unknown)", nullptr, 0);
    }
}

void addOwner(PaletteBank &bank, int slot, const char *owner)
{
    if (slot >= 0 && slot < int(bank.slots.size()))
        bank.slots[size_t(slot)].owners.push_back(owner);
}

void fillSlot(PaletteSlotRow &row, const sprite_palettes::SlotContents &c)
{
    row.users = c.users;
    row.colours = c.colors ? c.count : 0;
    for (int i = 0; i < row.colours; i++)
        row.colors[i + 1] = c.colors[i];
}

} // namespace

const CounterInfo &counterInfo(Counter counter) { return COUNTER_INFO[int(counter)]; }

void collectCounters(const DisplayEmulator &display, const DisplayState &state, ResourceSnapshot &out)
{
    (void)state;
    const RenderStats &stats = app::renderStats();
    const SceneStage &stage = app::stage(); // both engines' trees (scene_stage.h)
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        const Engine screen = Engine(s);
        set(out, forScreen(Counter::SpritesTop, s), stats.sprites[s]);
        set(out, forScreen(Counter::MatricesTop, s), stats.matrices[s]);
        set(out, forScreen(Counter::DroppedTop, s), stats.dropped[s]);
        set(out, forScreen(Counter::UnrotatedTop, s), stats.unrotated[s]);
        set(out, forScreen(Counter::AlphaMismatchTop, s), stats.alphaMismatches[s]);
        set(out, forScreen(Counter::WindowsLeftOutTop, s), stats.windowsLeftOut[s]);
        set(out, forScreen(Counter::TintsLeftOutTop, s), stats.tintsLeftOut[s]);
        set(out, forScreen(Counter::BitmapSpritesTop, s), stats.bitmapSprites[s]);
        set(out, forScreen(Counter::LayerMissingTop, s), stats.layerMissing[s]);
        set(out, forScreen(Counter::SpriteVramTop, s), display.vramBytesUsed(screen));
        COUNTER_INFO[int(forScreen(Counter::SpriteVramTop, s))].capacity = display.vram().engines[s].spriteBytes;
        set(out, forScreen(Counter::ImageTilesTop, s), display.imageTilesUsed(screen));
        set(out, forScreen(Counter::LabelTilesTop, s), label_text::tilesUsed(screen));
        set(out, forScreen(Counter::Palettes4Top, s), sprite_palettes::used(screen, SpriteFormat::Bpp4));
        set(out, forScreen(Counter::Palettes8Top, s), sprite_palettes::used(screen, SpriteFormat::Bpp8));
        set(out, forScreen(Counter::BgPalettesTop, s), sprite_palettes::usedBackground(screen));
        set(out, forScreen(Counter::LabelPalettesTop, s), label_text::palettesUsed(screen));
    }
    // One block of scene memory, the two trees' scenes from its two ends; one frame block.
    const SceneTree &main = stage.tree(Engine::Main), &sub = stage.tree(Engine::Sub);
    set(out, Counter::SceneMemory, main.sceneMemory().used() + sub.sceneMemory().used());
    set(out, Counter::FrameMemory, main.frameMemory().used());
    set(out, Counter::Nodes, main.nodeCount() + sub.nodeCount());
    set(out, Counter::Connections, size_t(signals::connectionsUsed()));
    set(out, Counter::Tweens, size_t(tweens::running()));
    set(out, Counter::TweenSteps, size_t(tweens::stepsUsed()));
    set(out, Counter::Coroutines, size_t(coroutines::running()));
    set(out, Counter::CoroutineFrameLargest, size_t(coroutines::largestFrameBytes()));
    set(out, Counter::GroupMemberships, size_t(GroupMemberships::count()));
    for (int k = 0; k < INK_COUNTERS; k++)
        set(out, Counter(int(Counter::InkStringBytes) + k), 0);
    for (int i = 0; i < story::loadedCount(); i++)
    {
        LoadedStory::LimitUse uses[INK_COUNTERS];
        const int n = story::loadedAt(i)->limitUses(uses, INK_COUNTERS);
        for (int k = 0; k < n && k < INK_COUNTERS; k++)
        {
            int &counter = out.counters[int(Counter::InkStringBytes) + k];
            counter = std::max(counter, uses[k].used);
        }
    }
    PlayingEffect playing[EFFECT_CHANNELS];
    set(out, Counter::Effects, size_t(pc_tools::effectLog().playing(audio::frame(), playing, EFFECT_CHANNELS)));
    set(out, Counter::StreamGaps, music_stream::gaps());
    set(out, Counter::MapChunks, size_t(MapChunkCache::instance().stats().used));
    set(out, Counter::MapChunkStalls, size_t(MapChunkCache::instance().stats().stalls));
    const GeometryList &geometry = stage.geometry();
    const PolygonList &kept = display.geometry().polygons(); // as the DS's RAM_COUNT reads
    set(out, Counter::Polygons3D, size_t(kept.polygonCount));
    set(out, Counter::Vertices3D, size_t(kept.vertexCount));
    set(out, Counter::BusiestLine3D, size_t(display.rendering().busiestLinePolygons()));
    set(out, Counter::GeometryWords, size_t(geometry.wordCount()) * 4);
    set(out, Counter::GeometryWordsSent, size_t(geometry.wordsSent()) * 4);
    set(out, Counter::GeometryCalls, size_t(geometry.callCount()));
    set(out, Counter::MeshesCulled3D, size_t(stage.frame3D().culled));
    set(out, Counter::OutlinesLeftOut3D, size_t(stage.frame3D().outlinesLeftOut));
    set(out, Counter::ParticleRoom, size_t(stage.particlePool().blocksInUse() * ParticlePool::BLOCK));
    set(out, Counter::ParticlesDrawn, size_t(stage.frame3D().particles.quads));
    set(out, Counter::Sprites3DDrawn, size_t(stage.frame3D().sprites.quads));
    const TextureMemory &books = textures_3d::memory();
    COUNTER_INFO[int(Counter::TextureMemory3D)].capacity = books.texelBytesMapped();
    COUNTER_INFO[int(Counter::TexturePalettes3D)].capacity = books.paletteBytes();
    set(out, Counter::TextureMemory3D, size_t(books.texelBytesTaken()));
    set(out, Counter::TexturePalettes3D, size_t(books.paletteBytesTaken()));
    const RenderStats &quads = app::renderer().stats();
    set(out, Counter::QuadSprites, size_t(quads.quads));
    set(out, Counter::QuadsOutOfOrder, size_t(quads.quadsOutOfOrder));
    set(out, Counter::QuadsOverBudget, size_t(quads.quadsOverBudget));
    set(out, Counter::OverbrightLeftOut, size_t(quads.overbrightLeftOut));
}

void collectDetails(const DisplayEmulator &display, const DisplayState &state, const OamOwners &owners,
                    const QuadOwners &quads, CallOwnerRecord calls, ResourceSnapshot &out)
{
    static const char *const REASONS[QUAD_REASONS] = {"asked (drawAs Quad)", "larger than a sprite", "behind a quad",
                                                      "tinted", "its own alpha", "rotations taken", "past 128"};
    out.quads.clear();
    for (int i = 0; i < quads.count; i++)
    {
        const QuadOwner &q = quads.entries[i];
        QuadRow row{q.node, {}, q.texture ? q.texture->name() : "?", REASONS[int(q.reason)]};
        copyName(row.name, q.node ? q.node->name() : nullptr);
        out.quads.push_back(row);
    }

    const SceneStage &stage = app::stage();

    TreeWalk walk;
    for (int t = 0; t < ENGINE_COUNT; t++)
        if (const Node *root = stage.tree(Engine(t)).root())
            walk.visit(*root);

    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        const Engine screen = Engine(s);

        // --- OAM ---
        out.sprites[s].clear();
        for (int i = 0; i < state[screen].spriteCount; i++)
        {
            const OamOwner &owner = owners.entries[s][i];
            const Node2D *sprite = owner.node;
            SpriteRow row{sprite, {}, sprite ? sprite->type().name : "?", owner.texture ? owner.texture->name() : "?",
                          state[screen].sprites[i]};
            // "parent/name": a sprite is often a child named "sprite" of what it shows.
            const Node *parent = sprite ? sprite->parent() : nullptr;
            if (parent && *parent->name())
                std::snprintf(row.name, MONITOR_NAME_CHARS, "%s/%s", parent->name(),
                              *sprite->name() ? sprite->name() : "(unnamed)");
            else
                copyName(row.name, sprite ? sprite->name() : nullptr);
            out.sprites[s].push_back(row);
        }

        // --- Sprite VRAM: sprite textures ---
        VramMap &sprites = out.spriteVram[s];
        beginMap(sprites, "Sprite graphics", display.spriteVramAllocator(screen).limit(), SPRITE_BLOCK_BYTES);
        const auto &spriteAllocator = display.spriteVramAllocator(screen);
        for (const Texture *t = Texture::first(); t; t = t->next())
            if (!t->isBackground() && t->users(screen) > 0 && t->tiles(screen).valid())
            {
                const int first = t->tiles(screen).value;
                addRun(sprites, first, spriteAllocator.runLength(first), VramOwnerKind::Texture, t->name(), t,
                       t->users(screen));
            }
        addUnclaimed(sprites, spriteAllocator);
        finishMap(sprites);

        // --- Image tiles: background textures, keyboards, the blank tile ---
        VramMap &images = out.imageTiles[s];
        beginMap(images, "Background image tiles", IMAGE_TILES, IMAGE_TILE_BYTES);
        const auto &imageAllocator = display.imageTileAllocator(screen);
        addRun(images, 0, imageAllocator.runLength(0), VramOwnerKind::Reserved, "blank tile", nullptr, 1);
        for (const Texture *t = Texture::first(); t; t = t->next())
            if (t->isBackground() && t->users(screen) > 0 && t->tiles(screen).valid())
            {
                const int first = t->tiles(screen).value;
                addRun(images, first, imageAllocator.runLength(first), VramOwnerKind::Background, t->name(), t,
                       t->users(screen));
            }
        for (const Keyboard *k : walk.keyboards)
            if (k->drawn() && k->engine() == screen)
                addRun(images, k->firstImageTile(), imageAllocator.runLength(k->firstImageTile()),
                       VramOwnerKind::Keyboard, k->name(), k, 1);
        addUnclaimed(images, imageAllocator);
        finishMap(images);

        // --- Label tiles (BG1): each label's strip ---
        VramMap &labels = out.labelTiles[s];
        beginMap(labels, "Text tiles", BG_TILES, BG_TILE_BYTES);
        addRun(labels, 0, 1, VramOwnerKind::Reserved, "blank tile", nullptr, 1);
        for (const Label *l : walk.labels)
            if (l->strip.screen == s && l->strip.capacity > 0)
                addRun(labels, l->strip.firstTile, l->strip.capacity, VramOwnerKind::Label, l->name(), l, 1);
        finishMap(labels);

        // --- Palettes ---
        PaletteBank *banks = out.palettes[s];
        const char *titles[4] = {"16-colour sprite palettes", "256-colour sprite palettes", "Background palettes",
                                 "Text palettes"};
        const int slotCounts[4] = {sprite_palettes::SLOTS, sprite_palettes::SLOTS, sprite_palettes::SLOTS,
                                   label_text::PALETTES};
        for (int b = 0; b < 4; b++)
        {
            banks[b].title = titles[b];
            banks[b].slots.assign(size_t(slotCounts[b]), PaletteSlotRow{});
        }
        for (int i = 0; i < sprite_palettes::SLOTS; i++)
        {
            fillSlot(banks[0].slots[size_t(i)], sprite_palettes::contents(screen, SpriteFormat::Bpp4, i));
            fillSlot(banks[1].slots[size_t(i)], sprite_palettes::contents(screen, SpriteFormat::Bpp8, i));
            fillSlot(banks[2].slots[size_t(i)], sprite_palettes::contentsBackground(screen, i));
        }
        banks[1].slots[sprite_palettes::SHARED_SLOT].shared = true;
        for (const Texture *t = Texture::first(); t; t = t->next())
        {
            if (t->users(screen) == 0)
                continue;
            const int bank = t->isBackground() ? 2 : t->format() == SpriteFormat::Bpp4 ? 0 : 1;
            addOwner(banks[bank], t->paletteSlot(screen), t->name());
        }
        for (const Keyboard *k : walk.keyboards)
            if (k->engine() == screen)
                for (int which = 0; which < 2; which++)
                    addOwner(banks[2], k->paletteSlot(which), k->name());
        for (const Label *l : walk.labels)
            if (l->strip.screen == s && l->strip.palette >= 0)
            {
                addOwner(banks[3], l->strip.palette, l->name());
                banks[3].slots[size_t(l->strip.palette)].users++;
            }
    }

    // --- 3D ---
    collect3DMemory(out);
    collectMeshDraws(stage.geometry(), calls, out.meshDraws);
    out.particleEmitters.clear();
    for (const Particles3D *p : walk.particles)
    {
        ParticleRow row{p, {}};
        copyName(row.name, p->name());
        for (int l = 0; l < Particles3D::MAX_LAYERS; l++)
            row.layers += p->layer(l).data() != nullptr;
        row.alive = p->aliveCount();
        out.particleEmitters.push_back(row);
    }
    std::stable_sort(out.particleEmitters.begin(), out.particleEmitters.end(),
                     [](const ParticleRow &a, const ParticleRow &b) { return a.alive > b.alive; });

    // --- Memory ---
    out.nodeTypes = walk.types;
    std::sort(out.nodeTypes.begin(), out.nodeTypes.end(),
              [](const NodeTypeRow &a, const NodeTypeRow &b) { return a.bytes > b.bytes; });
    out.pools.clear();
    for (int t = 0; t < ENGINE_COUNT; t++)
    for (const ScenePoolBase *p = stage.tree(Engine(t)).firstPool(); p; p = p->nextPool())
        out.pools.push_back({p->scene() ? p->scene()->name : "?", p->active(), p->capacity(),
                             p->slotBytes() * size_t(p->capacity()), p->grows()});

    // --- Audio ---
    PlayingEffect playing[EFFECT_CHANNELS];
    const int n = pc_tools::effectLog().playing(audio::frame(), playing, EFFECT_CHANNELS);
    out.effects.assign(playing, playing + n);
    out.music = audio::music();
    out.jingle = audio::jingle();
}
