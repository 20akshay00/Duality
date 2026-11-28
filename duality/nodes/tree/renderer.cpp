#include "duality/nodes/tree/renderer.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "duality/render/debug_text.h"
#include "duality/render/label_text.h"
#include "duality/render/screen_effects.h"
#include "duality/nodes/2d/background2d.h"
#include "duality/nodes/2d/camera2d.h"
#include "duality/nodes/2d/canvas_layer.h"
#include "duality/nodes/2d/parallax2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/2d/tile_map_layer.h"
#include "duality/render/tile_map_data.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/gui/texture_button.h"
#include "duality/nodes/gui/texture_progress_bar.h"

#include <initializer_list>
#include <algorithm>
#include <cstdlib>

namespace {

// The hardware draws a sprite box's rows modulo 256. Rows 192..255 are
// off-screen, but rows past 255 wrap around to the top of the screen.
constexpr int OAM_Y_WRAP = 256;


// The hardware matrix maps screen -> texture: the inverse of the sprite's
// 2x2 matrix (texture -> screen), in fx8. Returns false if the sprite can't be
// drawn: scaled to nothing, or so small that the inverse overflows fx8's
// 16-bit storage (scale below ~1/128).
bool hardwareMatrix(const Transform2D &global, AffineMatrix &out)
{
    Transform2D basis = global;
    basis.origin = {};
    if (basis.determinant() == 0)
        return false;
    Transform2D inv = basis.inverse();

    fx8 entries[4] = {fx8(inv.a), fx8(inv.b), fx8(inv.c), fx8(inv.d)};
    for (fx8 e : entries)
        if (e.raw() < INT16_MIN || e.raw() > INT16_MAX)
            return false;
    out = {int16_t(entries[0].raw()), int16_t(entries[1].raw()),
           int16_t(entries[2].raw()), int16_t(entries[3].raw())};
    return true;
}

} // namespace

void Renderer::beginFrame()
{
    animationClock_++;
    stats_ = {};
}

void Renderer::build(const Node &root, const ScreenLayout &layout, DisplayState &out)
{
    beginFrame();
    build(root, layout, out, Screens::Both);
}

void Renderer::build(const Node &root, const ScreenLayout &layout, DisplayState &out, Screens screens)
{
    count_ = 0;
    labelCount_ = 0;
    backgroundCount_ = 0;
    tileLayerCount_ = 0;
    keyboardCount_ = 0;
    treeOrder_ = 0;
    ySortUsed_ = 0;
    for (Engine screen : {Engine::Main, Engine::Sub})
    {
        const int s = int(screen);
        const Camera2D *camera = root.tree() ? root.tree()->cameraFor(screen) : nullptr;
        scroll_[s] = camera ? camera->viewOrigin(screen, layout) - Vector2{0, layout.worldTop[s]} : Vector2{};
    }
    collect(root, 0, {1, 1});
    stats_.collected += count_;

    // Descending key: higher z first; within a z, later in the tree first.
    std::sort(items_, items_ + count_, [](const CollectedSprite &a, const CollectedSprite &b) { return a.sortKey > b.sortKey; });

    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens, screen))
            finishScreen(screen, layout, out);
    const uint32_t textStart = platform::ticks();
    for (int i = 0; i < labelCount_; i++) // tree order: later labels overwrite earlier ones' cells
        stats_.labelsRedrawn += label_text::update(labels_[i]->textBox(), labels_[i]->strip, layout, out);
    label_text::takeUploads(out);
    stats_.labels += labelCount_;
    stats_.textMicros += int(platform::ticksToMicros(platform::ticks() - textStart));
}

void Renderer::clear(Engine screen, const ScreenLayout &layout, DisplayState &out)
{
    count_ = labelCount_ = backgroundCount_ = tileLayerCount_ = keyboardCount_ = 0;
    scroll_[int(screen)] = {};
    finishScreen(screen, layout, out);
}

// The screen's alpha level: the frontmost translucent sprite's, else the front layer's, else the
// back's (sprites are in front of the layers but for those behind one). A translucent layer joins
// alphaTargets; one at another level than the screen's counts as a mismatch.
void Renderer::setAlpha(Engine screen, ScreenEffects &effects)
{
    const int s = int(screen);
    int level = spriteAlpha_[s];
    effects.alphaTargets = 0;
    for (ImageLayer layer : {ImageLayer::Front, ImageLayer::Back})
    {
        const int l = int(layer), opacity = layerOpacity_[s][l];
        if (!layerUsed_[s][l] || opacity >= 16)
            continue;
        effects.alphaTargets |= uint8_t(fx_target::BG2 << l);
        if (level < 0)
            level = opacity;
        else if (opacity != level)
            stats_.alphaMismatches[s]++;
    }
    effects.alpha = uint8_t(level < 0 ? 16 : level);
}

void Renderer::finishScreen(Engine screen, const ScreenLayout &layout, DisplayState &out)
{
    const uint32_t imageStart = platform::ticks();
    buildImages(screen, layout, out[screen]); // first: the layers' z place the sprites
    stats_.imageMicros += int(platform::ticksToMicros(platform::ticks() - imageStart));
    buildScreen(screen, layout, out[screen]);
    out[screen][BgLayer::Labels] = BgMap{};
    out[screen].effects = screen::effects(screen);
    setAlpha(screen, out[screen].effects);
    // Debug text is on the bottom screen.
    out[screen][BgLayer::Debug] = screen == Engine::Sub ? debug_text::map() : BgMap{};
}

namespace {
// A node's y for y-sort: its position's (+ ySortOrigin); nodes that aren't Node2Ds: 0.
int ySortY(const Node &n)
{
    const Node2D *n2 = n.as<Node2D>();
    return n2 ? n2->globalPosition().y.roundToInt() + n2->ySortOrigin : 0;
}
} // namespace

void Renderer::shiftFor(int s, Vector2 factor, const ScreenLayout &layout, int &x, int &y) const
{
    x = (scroll_[s].x * factor.x).roundToInt() - layout.shiftX[s]; // a slide moves the picture
    y = layout.worldTop[s] + (scroll_[s].y * factor.y).roundToInt() - layout.shiftY[s];
}

void Renderer::collect(const Node &node, int parentZ, Vector2 factor)
{
    int order = treeOrder_++;
    int z = parentZ;
    if (node.is<CanvasLayer>())
        factor = {};
    else if (const Parallax2D *p = node.as<Parallax2D>())
        factor = {factor.x * p->scrollScale.x, factor.y * p->scrollScale.y};
    if (const Node2D *n2 = node.as<Node2D>())
        z = std::clamp(n2->zAsRelative ? parentZ + n2->zIndex : n2->zIndex, -32768, 32767);
    if (const Label *label = node.as<Label>())
    {
        DL_ASSERT(labelCount_ < MAX_LABELS, "more than %d labels in the tree", MAX_LABELS);
        labels_[labelCount_++] = label;
    }
    if (const Background2D *background = node.as<Background2D>())
    {
        DL_ASSERT(backgroundCount_ < MAX_BACKGROUNDS, "more than %d Background2D nodes in the tree", MAX_BACKGROUNDS);
        if (background->isVisibleInTree() && background->texture())
        {
            backgroundZ_[backgroundCount_] = z;
            backgroundOrder_[backgroundCount_] = order;
            backgroundFactor_[backgroundCount_] = factor;
            backgrounds_[backgroundCount_++] = background;
        }
    }
    if (const TileMapLayer *tiles = node.as<TileMapLayer>())
    {
        DL_ASSERT(tileLayerCount_ < MAX_TILE_LAYERS, "more than %d TileMapLayer nodes in the tree", MAX_TILE_LAYERS);
        if (tiles->isVisibleInTree() && tiles->map())
        {
            tileLayers_[tileLayerCount_] = tiles;
            tileLayerZ_[tileLayerCount_] = z;
            tileLayerOrder_[tileLayerCount_] = order;
            tileLayerFactor_[tileLayerCount_++] = factor;
        }
    }
    if (const Keyboard *keyboard = node.as<Keyboard>())
    {
        DL_ASSERT(keyboardCount_ < MAX_KEYBOARDS, "more than %d Keyboard nodes in the tree", MAX_KEYBOARDS);
        if (keyboard->isVisibleInTree() && keyboard->drawn())
        {
            keyboardZ_[keyboardCount_] = z;
            keyboardFactor_[keyboardCount_] = factor;
            keyboards_[keyboardCount_++] = keyboard;
        }
    }
    // Sprites: Sprite2D, and the GUI nodes drawn from a texture's frames (TextureButton, TextureProgressBar).
    auto addSprite = [&](const Node2D &n, const Texture *texture, int frame, Screens screens, int opacity) {
        if (!n.isVisibleInTree() || !texture || count_ >= MAX_COLLECTED || opacity <= 0)
            return;
        CollectedSprite item{&n, texture, frame, screens, 0, z, factor, false, {}, uint8_t(std::min(opacity, 16))};
        const Transform2D &global = n.globalTransform();
        item.affine = !global.isTranslation();
        bool drawable = !item.affine || hardwareMatrix(global, item.matrix);
        if (drawable)
        {
            item.sortKey = int32_t(uint32_t(z) << 16 | uint32_t(order & 0xFFFF));
            items_[count_++] = item;
        }
    };
    if (const Sprite2D *sprite = node.as<Sprite2D>())
    {
        const Texture *t = sprite->texture();
        addSprite(*sprite, t, t && sprite->frame >= 0 && sprite->frame < t->frameCount() ? sprite->frame : 0,
                  sprite->screens(), sprite->opacity);
    }
    else if (const TextureButton *button = node.as<TextureButton>())
        addSprite(*button, button->texture(), button->shownFrame(), button->screens(), 16);
    else if (const TextureProgressBar *bar = node.as<TextureProgressBar>())
        addSprite(*bar, bar->texture(), bar->shownFrame(), bar->screens(), 16);

    const Node2D *n2 = node.as<Node2D>();
    if (!n2 || !n2->ySortEnabled)
    {
        for (const Node &child : node.children())
            collect(child, z, factor);
        return;
    }
    // y-sort: the children in order of their y (a stable sort: equal y keeps tree
    // order), each followed by its subtree. The list is a slice of ySorted_, given
    // back when done (nested y-sorts take the slices after it).
    const int first = ySortUsed_;
    for (const Node &child : node.children())
    {
        DL_ASSERT(ySortUsed_ < MAX_YSORT, "more than %d children under y-sorted nodes", MAX_YSORT);
        ySorted_[ySortUsed_++] = &child;
    }
    std::stable_sort(ySorted_ + first, ySorted_ + ySortUsed_,
                     [](const Node *a, const Node *b) { return ySortY(*a) < ySortY(*b); });
    const int end = ySortUsed_;
    for (int i = first; i < end; i++)
        collect(*ySorted_[i], z, factor);
    ySortUsed_ = first;
}

void Renderer::buildScreen(Engine screen, const ScreenLayout &layout, ScreenState &out)
{
    int s = int(screen);
    out.spriteCount = 0;
    out.matrixCount = 0;
    spriteAlpha_[s] = -1;

    for (int i = 0; i < count_; i++)
    {
        const CollectedSprite &item = items_[i];
        if (!includes(item.screens, screen))
            continue;
        TileHandle tiles = item.texture->tiles(screen, item.frame);
        if (!tiles.valid())
            continue; // not uploaded on this screen (shouldn't happen while in the tree)

        int w = item.texture->width(), h = item.texture->height();
        Vector2 centre = item.node->globalTransform().origin;
        int shiftX, shiftY;
        shiftFor(s, item.factor, layout, shiftX, shiftY);
        int cx = centre.x.roundToInt() - shiftX; // world -> screen
        int cy = centre.y.roundToInt() - shiftY;

        // Box placement: the texture's centre sits at the sprite's position.
        bool affine = item.affine;
        bool doubleSize = affine;
        auto boxW = [&] { return doubleSize ? 2 * w : w; };
        auto boxH = [&] { return doubleSize ? 2 * h : h; };

        // A doubled box near the bottom edge would wrap its lowest rows onto
        // the top of the screen. Prefer clipped corners over a ghost image.
        if (doubleSize && cy - boxH() / 2 + boxH() > OAM_Y_WRAP)
            doubleSize = false;

        auto onScreen = [&] {
            int x = cx - boxW() / 2, y = cy - boxH() / 2;
            return x + boxW() > 0 && x < layout.width && y + boxH() > 0 && y < layout.height;
        };
        if (!onScreen())
            continue;

        if (out.spriteCount == MAX_SPRITES)
        {
            stats_.dropped[s]++;
            continue;
        }

        int matrix = -1;
        if (affine)
        {
            for (int m = 0; m < out.matrixCount; m++)
                if (out.matrices[m] == item.matrix)
                    matrix = m; // share an identical matrix
            if (matrix < 0 && out.matrixCount < MAX_MATRICES)
            {
                matrix = out.matrixCount++;
                out.matrices[matrix] = item.matrix;
            }
            if (matrix < 0) // all 32 taken: draw it without rotation/scale
            {
                stats_.unrotated[s]++;
                doubleSize = false;
                if (!onScreen())
                    continue;
            }
        }

        // In front of a layer at the same z or below; behind one above it. (Behind
        // the back layer is behind the front one too: BG2 is always in front of BG3.)
        const bool belowFront = layerUsed_[s][int(ImageLayer::Front)] && item.z < layerZ_[s][int(ImageLayer::Front)];
        const bool belowBack = layerUsed_[s][int(ImageLayer::Back)] && item.z < layerZ_[s][int(ImageLayer::Back)];
        const uint8_t priority = belowBack ? 3 : belowFront ? 2 : 1;

        if (ownerRecord_)
            ownerRecord_->entries[s][out.spriteCount] = {item.node, item.texture};
        OamEntry &e = out.sprites[out.spriteCount++];
        e.x = int16_t(cx - boxW() / 2);
        e.y = int16_t(cy - boxH() / 2);
        e.width = uint8_t(w);
        e.height = uint8_t(h);
        e.matrix = int8_t(matrix);
        e.doubleSize = doubleSize;
        e.format = item.texture->format();
        e.palette = uint8_t(item.texture->paletteSlot(screen));
        e.tiles = tiles;
        e.priority = priority;
        e.translucent = item.opacity < 16;
        if (e.translucent)
        {
            if (spriteAlpha_[s] < 0)
                spriteAlpha_[s] = item.opacity; // front to back: the frontmost sets the screen's level
            else if (item.opacity != spriteAlpha_[s])
                stats_.alphaMismatches[s]++;
        }
    }

    if (ownerRecord_)
        for (int i = out.spriteCount; i < MAX_SPRITES; i++)
            ownerRecord_->entries[s][i] = {}; // no stale owners past the end (their nodes may be gone)
    stats_.sprites[s] = out.spriteCount;
    stats_.matrices[s] = out.matrixCount;
}

// Each image layer shows the window of its image that is on screen. With the
// image's top-left corner at screen pixel (ix, iy), screen pixel 0 shows image
// pixel ox = -ix: the window starts at image cell column ox >> 3 (rounding down,
// also for negative ox) and is scrolled by ox & 7 pixels; likewise for rows.
// Cells outside the image stay blank, so the image is clipped at its edges.
// The windows live here (imageMaps_); the DisplayState points at them. A layer
// whose image, first cell, tiles and palette are as last frame keeps its window
// and version: a still image costs neither a rebuild nor a copy into VRAM, and a
// scrolling one is rebuilt only when it crosses into another cell (each 8 pixels).
void Renderer::buildImages(Engine screen, const ScreenLayout &layout, ScreenState &out)
{
    const int s = int(screen);
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
    {
        ImageMap &map = imageMaps_[s][layer];
        out.images[layer].map = &map;

        // The last one in the tree on this layer that overlaps the screen.
        const Background2D *shown = nullptr;
        int ix = 0, iy = 0, shownZ = 0, shownOrder = -1;
        for (int i = 0; i < backgroundCount_; i++)
        {
            const Background2D &b = *backgrounds_[i];
            if (int(b.layer) != layer || !includes(b.screens(), screen) || !b.texture()->tiles(screen).valid())
                continue;
            const Vector2 corner = b.globalTransform().origin;
            int shiftX, shiftY;
            shiftFor(s, backgroundFactor_[i], layout, shiftX, shiftY);
            const int x = corner.x.roundToInt() - shiftX, y = corner.y.roundToInt() - shiftY;
            if (x >= layout.width || y >= layout.height || x + b.texture()->width() <= 0 ||
                y + b.texture()->height() <= 0)
                continue;
            if (shown)
                stats_.hiddenBackgrounds[s]++;
            shown = &b;
            shownZ = backgroundZ_[i];
            shownOrder = backgroundOrder_[i];
            ix = x;
            iy = y;
        }

        // A TileMapLayer later in the tree takes the layer from them.
        const TileMapLayer *tiles = nullptr;
        for (int i = 0; i < tileLayerCount_; i++)
        {
            const TileMapLayer &t = *tileLayers_[i];
            const TileSet &set = t.map()->tileSet();
            if (int(t.layer) != layer || !includes(t.screens(), screen) || !set.image().tiles(screen).valid() ||
                tileLayerOrder_[i] < shownOrder)
                continue;
            const Vector2 corner = t.globalTransform().origin;
            int shiftX, shiftY;
            shiftFor(s, tileLayerFactor_[i], layout, shiftX, shiftY);
            const int x = corner.x.roundToInt() - shiftX, y = corner.y.roundToInt() - shiftY;
            const int w = t.map()->width() * set.tileSize(), h = t.map()->height() * set.tileSize();
            if (x >= layout.width || y >= layout.height || x + w <= 0 || y + h <= 0)
                continue;
            if (shown || tiles)
                stats_.hiddenBackgrounds[s]++;
            tiles = &t;
            shown = nullptr;
            shownZ = tileLayerZ_[i];
            shownOrder = tileLayerOrder_[i];
            ix = x;
            iy = y;
        }

        // A Keyboard on this layer and engine wins over the backgrounds.
        const Keyboard *keyboard = nullptr;
        for (int i = 0; i < keyboardCount_; i++)
        {
            const Keyboard &k = *keyboards_[i];
            if (int(k.layer) != layer || k.engine() != screen)
                continue;
            const Vector2 corner = k.globalPosition() - k.size / 2;
            keyboard = &k;
            shownZ = keyboardZ_[i];
            int shiftX, shiftY;
            shiftFor(s, keyboardFactor_[i], layout, shiftX, shiftY);
            ix = corner.x.roundToInt() - shiftX;
            iy = corner.y.roundToInt() - shiftY;
        }

        if (keyboard)
            tiles = nullptr;
        const Texture *t = keyboard ? nullptr : shown ? shown->texture() : tiles ? &tiles->map()->tileSet().image() : nullptr;
        layerUsed_[s][layer] = t || keyboard;
        layerOpacity_[s][layer] = keyboard ? 16 : shown ? std::clamp(shown->opacity, 0, 16)
                                             : tiles ? std::clamp(tiles->opacity, 0, 16) : 16;
        layerZ_[s][layer] = shownZ;
        const int ox = t || keyboard ? -ix : 0, oy = t || keyboard ? -iy : 0;
        const int col0 = ox >> 3, row0 = oy >> 3;
        ImageWindowSource key{t, 0, col0, row0, t ? t->tiles(screen).value : -1, t ? t->paletteSlot(screen) : -1};
        if (tiles) // the map, not just its image, decides the cells; animations change them
        {
            key.source = tiles->map();
            key.version = tiles->map()->tileSet().lastAnimationChange(animationClock_);
        }
        if (keyboard)
            key = ImageWindowSource{keyboard, keyboard->version(), col0, row0, -1, -1};
        if (key != imageKeys_[s][layer])
        {
            imageKeys_[s][layer] = key;
            imageVersions_[s][layer]++;
            map = ImageMap{};
            if (keyboard) // its cells are hardware entries already
                fillCells(keyboard->cells(), keyboard->cellCols(), keyboard->cellRows(), 0, col0, row0, map);
            else if (tiles)
                fillTiles(*tiles->map(), uint16_t((t->tiles(screen).value - 1) | (t->paletteSlot(screen) << 12)), col0,
                          row0, animationClock_, map);
            else if (t)
            {
                // A map entry plus `add` is the hardware entry: the tile number moves to the
                // texture's run in the pool (map tile numbers are 1-based; the sum stays below
                // 1024), the flip bits stay, and the palette goes into bits 12-15.
                const uint16_t add = uint16_t((t->tiles(screen).value - 1) | (t->paletteSlot(screen) << 12));
                fillCells(t->data()->map, (t->width() + 7) / 8, (t->height() + 7) / 8, add, col0, row0, map);
            }
        }
        out.images[layer].version = imageVersions_[s][layer];
        out.images[layer].scrollX = uint8_t(ox & 7);
        out.images[layer].scrollY = uint8_t(oy & 7);
    }
}

void Renderer::fillCells(const uint16_t *cells, int cellsWide, int cellsHigh, uint16_t add, int col0, int row0,
                         ImageMap &map)
{
    for (int r = 0; r < IMAGE_ROWS; r++)
    {
        const int row = row0 + r;
        if (row < 0 || row >= cellsHigh)
            continue;
        const int c0 = std::max(0, -col0), c1 = std::min(IMAGE_COLS, cellsWide - col0);
        const uint16_t *src = cells + row * cellsWide; // the image's row; column col0 + c
        uint16_t *dst = map.cells[r];
        for (int c = c0; c < c1; c++)
        {
            const uint16_t e = src[col0 + c];
            dst[c] = e ? uint16_t(e + add) : 0; // 0: a blank cell (entries are never just flips)
        }
    }
}

void Renderer::fillTiles(const TileMapData &data, uint16_t add, int col0, int row0, uint32_t clock, ImageMap &map)
{
    const TileSet &set = data.tileSet();
    const int k = set.cellsPerTile();
    const int cellsWide = data.width() * k, cellsHigh = data.height() * k;
    constexpr uint16_t FX = 1u << 10, FY = 1u << 11; // the map entry's flips (texture.h)
    for (int r = 0; r < IMAGE_ROWS; r++)
    {
        const int cy = row0 + r;
        if (cy < 0 || cy >= cellsHigh)
            continue;
        const int ty = cy / k, sy = cy % k;
        for (int c = 0; c < IMAGE_COLS; c++)
        {
            const int cx = col0 + c;
            if (cx < 0 || cx >= cellsWide)
                continue;
            const uint16_t cell = data.cell(cx / k, ty);
            if (!cell)
                continue;
            // A flipped tile: its cells in mirrored order, each one flipped too.
            const bool fx = cell & tile_cell::FLIP_X, fy = cell & tile_cell::FLIP_Y;
            const int sx = cx % k;
            const int tile = set.animated() ? set.shownTile(tile_cell::tile(cell), clock) : tile_cell::tile(cell);
            const uint16_t e = set.cell(tile, fx ? k - 1 - sx : sx, fy ? k - 1 - sy : sy);
            if (e)
                map.cells[r][c] = uint16_t((e ^ (fx ? FX : 0) ^ (fy ? FY : 0)) + add);
        }
    }
}

namespace render {

// The shared palette is extended palette 0 (render/sprite_palettes.h): with
// extended palettes on, 8bpp sprites take their colours from there.
void setPalette(int first, const uint16_t *colors, int count)
{
    platform::setSpriteExtPalette(Engine::Main, 0, first, colors, count);
    platform::setSpriteExtPalette(Engine::Sub, 0, first, colors, count);
}

void setBackdrop(uint16_t color)
{
    platform::setBackdrop(Engine::Main, color);
    platform::setBackdrop(Engine::Sub, color);
}

} // namespace render
