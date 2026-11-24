#include "duality/render/renderer.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "duality/render/debug_text.h"
#include "duality/render/label_text.h"
#include "duality/scene/label.h"
#include "duality/scene/sprite2d.h"

#include <initializer_list>
#include <algorithm>
#include <cstdlib>

namespace {

// The hardware draws a sprite box's rows modulo 256. Rows 192..255 are
// off-screen, but rows past 255 wrap around to the top of the screen.
constexpr int OAM_Y_WRAP = 256;

bool isIdentity(const Transform2D &t) { return t.a == 1 && t.b == 0 && t.c == 0 && t.d == 1; }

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

void Renderer::build(const Node &root, const ScreenLayout &layout, DisplayState &out)
{
    stats_ = {};
    count_ = 0;
    labelCount_ = 0;
    treeOrder_ = 0;
    collect(root);
    stats_.collected = count_;

    // Descending key: higher z first; within a z, later in the tree first.
    std::sort(items_, items_ + count_, [](const Item &a, const Item &b) { return a.sortKey > b.sortKey; });

    for (Screen screen : {Screen::Top, Screen::Bottom})
    {
        buildScreen(screen, layout, out[screen]);
        out[screen][BgLayer::Labels] = BgMap{};
    }
    const uint32_t textStart = platform::ticks();
    for (int i = 0; i < labelCount_; i++) // tree order: later labels overwrite earlier ones' cells
        stats_.labelsRedrawn += label_text::update(*labels_[i], layout, out);
    label_text::takeUploads(out);
    stats_.labels = labelCount_;
    stats_.textMicros = int(platform::ticksToMicros(platform::ticks() - textStart));

    // Debug text is on the bottom screen.
    out[Screen::Top][BgLayer::Debug] = BgMap{};
    out[Screen::Bottom][BgLayer::Debug] = debug_text::map();
}

void Renderer::collect(const Node &node)
{
    int order = treeOrder_++;
    if (const Label *label = node.as<Label>())
    {
        DL_ASSERT(labelCount_ < MAX_LABELS, "more than %d labels in the tree", MAX_LABELS);
        labels_[labelCount_++] = label;
    }
    if (const Sprite2D *sprite = node.as<Sprite2D>())
    {
        if (sprite->isVisibleInTree() && sprite->texture() && count_ < MAX_COLLECTED)
        {
            Item item{sprite, 0, false, {}};
            const Transform2D &global = sprite->globalTransform();
            item.affine = !isIdentity(global);
            bool drawable = !item.affine || hardwareMatrix(global, item.matrix);
            if (drawable)
            {
                int z = std::clamp(sprite->z, -32768, 32767);
                item.sortKey = (z << 16) | (order & 0xFFFF);
                items_[count_++] = item;
            }
        }
    }
    for (const Node &child : node.children())
        collect(child);
}

void Renderer::buildScreen(Screen screen, const ScreenLayout &layout, ScreenState &out)
{
    int s = int(screen);
    out.spriteCount = 0;
    out.matrixCount = 0;
    int worldTop = layout.worldTop[s];

    for (int i = 0; i < count_; i++)
    {
        const Item &item = items_[i];
        const Sprite2D &sprite = *item.sprite;
        if (!includes(sprite.screens(), screen))
            continue;
        const int frame = sprite.frame >= 0 && sprite.frame < sprite.texture()->frameCount() ? sprite.frame : 0;
        TileHandle tiles = sprite.texture()->tiles(screen, frame);
        if (!tiles.valid())
            continue; // not uploaded on this screen (shouldn't happen while in the tree)

        int w = sprite.texture()->width(), h = sprite.texture()->height();
        Vec2 centre = sprite.globalTransform().origin;
        int cx = centre.x.roundToInt();
        int cy = centre.y.roundToInt() - worldTop; // world -> screen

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

        OamEntry &e = out.sprites[out.spriteCount++];
        e.x = int16_t(cx - boxW() / 2);
        e.y = int16_t(cy - boxH() / 2);
        e.width = uint8_t(w);
        e.height = uint8_t(h);
        e.matrix = int8_t(matrix);
        e.doubleSize = doubleSize;
        e.format = sprite.texture()->format();
        e.palette = uint8_t(sprite.texture()->paletteSlot(screen));
        e.tiles = tiles;
    }

    stats_.sprites[s] = out.spriteCount;
    stats_.matrices[s] = out.matrixCount;
}

namespace render {

// The shared palette is extended palette 0 (render/sprite_palettes.h): with
// extended palettes on, 8bpp sprites take their colours from there.
void setPalette(int first, const uint16_t *colors, int count)
{
    platform::setSpriteExtPalette(Screen::Top, 0, first, colors, count);
    platform::setSpriteExtPalette(Screen::Bottom, 0, first, colors, count);
}

void setBackdrop(uint16_t color)
{
    platform::setBackdrop(Screen::Top, color);
    platform::setBackdrop(Screen::Bottom, color);
}

} // namespace render
