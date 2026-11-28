#include "duality/platform/pc/monitor/resource_snapshot.h"

#include "duality/app.h"
#include "duality/audio/audio.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/tween.h"
#include "duality/platform/pc/display_emulator.h"
#include "duality/platform/pc/pc_audio.h"
#include "duality/render/label_text.h"
#include "duality/render/sprite_palettes.h"
#include "duality/render/texture.h"

#include <algorithm>
#include <cstdio>

namespace {

constexpr int EFFECT_CHANNELS = 16;

const CounterInfo COUNTER_INFO[COUNTER_COUNT] = {
    {"sprites, top", MAX_SPRITES, ""},
    {"sprites, bottom", MAX_SPRITES, ""},
    {"matrices, top", MAX_MATRICES, ""},
    {"matrices, bottom", MAX_MATRICES, ""},
    {"dropped sprites, top", 0, "", true},
    {"dropped sprites, bottom", 0, "", true},
    {"unrotated sprites, top", 0, "", true},
    {"unrotated sprites, bottom", 0, "", true},
    {"sprite VRAM, top", SPRITE_VRAM_BYTES, "B"},
    {"sprite VRAM, bottom", SPRITE_VRAM_BYTES, "B"},
    {"image tiles, top", IMAGE_TILES, ""},
    {"image tiles, bottom", IMAGE_TILES, ""},
    {"label tiles, top", BG_TILES - 1, ""},
    {"label tiles, bottom", BG_TILES - 1, ""},
    {"4bpp palettes, top", sprite_palettes::SLOTS, ""},
    {"4bpp palettes, bottom", sprite_palettes::SLOTS, ""},
    {"8bpp palettes, top", sprite_palettes::SLOTS - 1, ""},
    {"8bpp palettes, bottom", sprite_palettes::SLOTS - 1, ""},
    {"background palettes, top", sprite_palettes::SLOTS, ""},
    {"background palettes, bottom", sprite_palettes::SLOTS, ""},
    {"label palettes, top", label_text::PALETTES, ""},
    {"label palettes, bottom", label_text::PALETTES, ""},
    {"scene memory (PC sizes)", DL_SCENE_MEMORY, "B"},
    {"frame memory", 16 * 1024, "B"},
    {"nodes", 0, ""},
    {"signal connections", DL_CONNECTIONS, ""},
    {"tweens", DL_TWEENS, ""},
    {"tween steps", DL_TWEEN_STEPS, ""},
    {"sound effects", EFFECT_CHANNELS, ""},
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

// Sorts the runs (largest first), marks each block with its run, counts.
void finishMap(VramMap &map)
{
    std::stable_sort(map.runs.begin(), map.runs.end(), [](const VramRun &a, const VramRun &b) { return a.count > b.count; });
    for (int r = 0; r < int(map.runs.size()); r++)
        for (int b = map.runs[r].first; b < map.runs[r].first + map.runs[r].count && b < map.blocks; b++)
            map.runAt[b] = int16_t(r);
    map.used = 0;
    map.largestFree = 0;
    int free = 0;
    for (int b = 0; b < map.blocks; b++)
    {
        map.used += map.runAt[b] >= 0;
        free = map.runAt[b] >= 0 ? 0 : free + 1;
        map.largestFree = std::max(map.largestFree, free);
    }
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
    const SceneTree &tree = app::tree();
    for (int s = 0; s < SCREEN_COUNT; s++)
    {
        const Screen screen = Screen(s);
        set(out, forScreen(Counter::SpritesTop, s), stats.sprites[s]);
        set(out, forScreen(Counter::MatricesTop, s), stats.matrices[s]);
        set(out, forScreen(Counter::DroppedTop, s), stats.dropped[s]);
        set(out, forScreen(Counter::UnrotatedTop, s), stats.unrotated[s]);
        set(out, forScreen(Counter::SpriteVramTop, s), display.vramBytesUsed(screen));
        set(out, forScreen(Counter::ImageTilesTop, s), display.imageTilesUsed(screen));
        set(out, forScreen(Counter::LabelTilesTop, s), label_text::tilesUsed(screen));
        set(out, forScreen(Counter::Palettes4Top, s), sprite_palettes::used(screen, SpriteFormat::Bpp4));
        set(out, forScreen(Counter::Palettes8Top, s), sprite_palettes::used(screen, SpriteFormat::Bpp8));
        set(out, forScreen(Counter::BgPalettesTop, s), sprite_palettes::usedBackground(screen));
        set(out, forScreen(Counter::LabelPalettesTop, s), label_text::palettesUsed(screen));
    }
    set(out, Counter::SceneMemory, tree.sceneMemory().used());
    set(out, Counter::FrameMemory, tree.frameMemory().used());
    set(out, Counter::Nodes, tree.nodeCount());
    set(out, Counter::Connections, size_t(signals::connectionsUsed()));
    set(out, Counter::Tweens, size_t(tweens::running()));
    set(out, Counter::TweenSteps, size_t(tweens::stepsUsed()));
    PlayingEffect playing[EFFECT_CHANNELS];
    set(out, Counter::Effects, size_t(pc_audio::effectLog().playing(audio::frame(), playing, EFFECT_CHANNELS)));
}

void collectDetails(const DisplayEmulator &display, const DisplayState &state, const OamOwners &owners,
                    ResourceSnapshot &out)
{
    const SceneTree &tree = app::tree();

    TreeWalk walk;
    if (const Node *root = tree.root())
        walk.visit(*root);

    for (int s = 0; s < SCREEN_COUNT; s++)
    {
        const Screen screen = Screen(s);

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
        beginMap(sprites, "sprite VRAM", SPRITE_BLOCKS, SPRITE_BLOCK_BYTES);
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
        beginMap(images, "image tiles (BG2/BG3)", IMAGE_TILES, IMAGE_TILE_BYTES);
        const auto &imageAllocator = display.imageTileAllocator(screen);
        addRun(images, 0, imageAllocator.runLength(0), VramOwnerKind::Reserved, "blank tile", nullptr, 1);
        for (const Texture *t = Texture::first(); t; t = t->next())
            if (t->isBackground() && t->users(screen) > 0 && t->tiles(screen).valid())
            {
                const int first = t->tiles(screen).value;
                addRun(images, first, imageAllocator.runLength(first), VramOwnerKind::Background, t->name(), t,
                       t->users(screen));
            }
        if (screen == Screen::Bottom)
            for (const Keyboard *k : walk.keyboards)
                if (k->drawn())
                    addRun(images, k->firstImageTile(), imageAllocator.runLength(k->firstImageTile()),
                           VramOwnerKind::Keyboard, k->name(), k, 1);
        addUnclaimed(images, imageAllocator);
        finishMap(images);

        // --- Label tiles (BG1): each label's strip ---
        VramMap &labels = out.labelTiles[s];
        beginMap(labels, "label tiles (BG1)", BG_TILES, BG_TILE_BYTES);
        addRun(labels, 0, 1, VramOwnerKind::Reserved, "blank tile", nullptr, 1);
        for (const Label *l : walk.labels)
            if (l->strip.screen == s && l->strip.capacity > 0)
                addRun(labels, l->strip.firstTile, l->strip.capacity, VramOwnerKind::Label, l->name(), l, 1);
        finishMap(labels);

        // --- Palettes ---
        PaletteBank *banks = out.palettes[s];
        const char *titles[4] = {"4bpp sprite palettes", "8bpp sprite palettes (extended)",
                                 "background palettes (extended)", "label palettes"};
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
        if (screen == Screen::Bottom)
            for (const Keyboard *k : walk.keyboards)
                for (int which = 0; which < 2; which++)
                    addOwner(banks[2], k->paletteSlot(which), k->name());
        for (const Label *l : walk.labels)
            if (l->strip.screen == s && l->strip.palette >= 0)
            {
                addOwner(banks[3], l->strip.palette, l->name());
                banks[3].slots[size_t(l->strip.palette)].users++;
            }
    }

    // --- Memory ---
    out.nodeTypes = walk.types;
    std::sort(out.nodeTypes.begin(), out.nodeTypes.end(),
              [](const NodeTypeRow &a, const NodeTypeRow &b) { return a.bytes > b.bytes; });
    out.pools.clear();
    for (const ScenePoolBase *p = tree.firstPool(); p; p = p->nextPool())
        out.pools.push_back({p->scene() ? p->scene()->name : "?", p->active(), p->capacity(),
                             p->slotBytes() * size_t(p->capacity())});

    // --- Audio ---
    PlayingEffect playing[EFFECT_CHANNELS];
    const int n = pc_audio::effectLog().playing(audio::frame(), playing, EFFECT_CHANNELS);
    out.effects.assign(playing, playing + n);
    out.music = audio::music();
    out.jingle = audio::jingle();
}
