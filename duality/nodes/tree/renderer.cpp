#include "duality/nodes/tree/renderer.h"

#include "duality/core/assert.h"
#include "duality/core/math/intrinsics.h"
#include "duality/platform/platform.h"
#include "duality/render/debug_text.h"
#include "duality/render/label_text.h"
#include "duality/render/screen_effects.h"
#include "duality/nodes/2d/background2d.h"
#include "duality/nodes/2d/camera2d.h"
#include "duality/nodes/2d/canvas_layer.h"
#include "duality/nodes/2d/line_effect.h"
#include "duality/nodes/2d/parallax2d.h"
#include "duality/nodes/2d/screen_window.h"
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
    composeLines(out);
}

void Renderer::composeLines(DisplayState &out)
{
    lineBuffer_ ^= 1;
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        ScreenState &screen = out.screens[s];
        const ScreenEffects &e = screen.effects;
        screen.windows = WindowState{};
        const PlacedWindow *placed = placedWindows_[s];
        const bool windows = placed[0].used || placed[1].used || placed[2].used;
        if (!e.mask && !windows && effectCountFor_[s] == 0)
        {
            screen.lines = nullptr; // nothing changes from line to line: the registers, once
            continue;
        }
        LineTable &table = lineTables_[lineBuffer_][s];
        // The baseline: where the renderer put the layers. A rotation layer's reference point
        // moves by (pb, pd) per line, as the hardware moves it when nothing writes it.
        for (int y = 0; y <= 192; y++)
        {
            LineState &l = table.lines[y];
            l.labelScrollX = uint16_t(-e.slideX);
            l.labelScrollY = uint16_t(-e.slideY);
            for (int layer = 0; layer < IMAGE_LAYERS; layer++)
            {
                ImagePlacement p = screen.images[layer].placement;
                const int line = y < 192 ? y : 0;
                p.refX += p.pb * line;
                p.refY += p.pd * line;
                l.images[layer] = p;
            }
            l.window0 = l.window1 = 0;
        }
        // The game's windows: their edges line by line, and the rules.
        if (windows)
        {
            WindowState &w = screen.windows;
            for (int k = 0; k < WINDOWS; k++)
            {
                w.enabled[k] = placed[k].used;
                w.inside[k] = placed[k].inside;
            }
            w.outside = outsideRule_[s];
            for (int k = 0; k < 2; k++)
                if (placed[k].used)
                    for (int y = 0; y < 192; y++)
                        (k == 0 ? table.lines[y].window0 : table.lines[y].window1) = windowSpan(placed[k], y);
        }
        // The line programs, in tree order, each on what the one before left.
        for (int i = 0; i < effectCountFor_[s]; i++)
            for (int y = 0; y < 192; y++)
                effectsFor_[s][i]->line(Engine(s), y, table.lines[y]);
        table.lines[192] = table.lines[0]; // copied after the last line: harmless, the next frame starts over
        // A transition's mask takes both windows: inside them only the backdrop shows and the
        // colour effect applies (fading it); outside, every layer, with effects only if the mask
        // just hides (a slide).
        if (e.mask)
        {
            for (int y = 0; y <= 192; y++)
            {
                table.lines[y].window0 = uint16_t(e.mask->lines[y]);
                table.lines[y].window1 = uint16_t(e.mask->lines[y] >> 16);
            }
            WindowState &w = screen.windows;
            w = WindowState{};
            w.enabled[int(Window::W0)] = w.enabled[int(Window::W1)] = true;
            w.inside[int(Window::W0)] = w.inside[int(Window::W1)] = window_rule::EFFECTS;
            w.outside = e.maskKeepsEffects ? window_rule::ALL : uint8_t(window_rule::ALL & ~window_rule::EFFECTS);
        }
        screen.lines = &table;
    }
}

void Renderer::build(const Node &root, const ScreenLayout &layout, DisplayState &out, Screens screens)
{
    count_ = 0;
    labelCount_ = 0;
    backgroundCount_ = 0;
    tileLayerCount_ = 0;
    keyboardCount_ = 0;
    screenWindowCount_ = 0;
    lineEffectCount_ = 0;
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
    label_text::takeUploads(out, screens);
    stats_.labels += labelCount_;
    stats_.textMicros += int(platform::ticksToMicros(platform::ticks() - textStart));
}

void Renderer::clear(Engine screen, const ScreenLayout &layout, DisplayState &out)
{
    count_ = labelCount_ = backgroundCount_ = tileLayerCount_ = keyboardCount_ = 0;
    screenWindowCount_ = lineEffectCount_ = 0;
    scroll_[int(screen)] = {};
    finishScreen(screen, layout, out);
    label_text::takeUploads(out, screensOf(screen)); // nothing drawn for it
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

// The ScreenWindows on this screen, in tree order, onto its three hardware windows: Rect and
// Ellipse take window 0, then 1; Sprites the object window; the rest are left out. The first
// one sets what shows outside. Also the LineEffects that apply to this screen.
void Renderer::placeWindows(Engine screen, const ScreenLayout &layout)
{
    const int s = int(screen);
    for (PlacedWindow &p : placedWindows_[s])
        p = PlacedWindow{};
    outsideRule_[s] = window_rule::ALL;
    bool first = true;
    for (int i = 0; i < screenWindowCount_; i++)
    {
        const ScreenWindow &w = *screenWindows_[i];
        if (!includes(w.screens, screen))
            continue;
        if (first)
            outsideRule_[s] = w.outsideRule();
        first = false;
        int slot = int(Window::Object);
        if (w.shape != WindowShape::Sprites)
            slot = !placedWindows_[s][0].used ? 0 : 1;
        PlacedWindow &p = placedWindows_[s][slot];
        if (p.used)
        {
            stats_.windowsLeftOut[s]++;
            continue;
        }
        int shiftX, shiftY;
        shiftFor(s, screenWindowFactor_[i], layout, shiftX, shiftY);
        const Vector2 centre = w.globalPosition();
        const int cx = centre.x.roundToInt() - shiftX, cy = centre.y.roundToInt() - shiftY;
        const int hw = std::max(0, w.size.x.roundToInt()) / 2, hh = std::max(0, w.size.y.roundToInt()) / 2;
        p = {true, w.shape == WindowShape::Ellipse, cx - hw, cy - hh, cx + hw, cy + hh, w.insideRule()};
    }
    effectCountFor_[s] = 0;
    for (int i = 0; i < lineEffectCount_; i++)
        if (includes(lineEffects_[i]->screens, screen))
            effectsFor_[s][effectCountFor_[s]++] = lineEffects_[i];
}

// A window's edges on line y (maskSpan): a rectangle's rows, or an ellipse's chord. A window
// is at most 255 pixels wide: a full-width one leaves the last column out.
uint16_t Renderer::windowSpan(const PlacedWindow &p, int y)
{
    if (y < p.y0 || y >= p.y1 || p.x1 <= p.x0)
        return 0;
    int x0 = p.x0, x1 = p.x1;
    if (p.ellipse)
    {
        // Half the chord at the line's middle: rx * sqrt(1 - (dy / ry)^2), in halves of pixels.
        const int64_t rx2 = p.x1 - p.x0, ry2 = p.y1 - p.y0;      // the diameters
        const int64_t dy2 = 2 * y + 1 - (p.y0 + p.y1);           // twice the distance from the middle
        if (ry2 <= 0 || dy2 * dy2 >= ry2 * ry2)
            return 0;
        const int64_t root16 = int64_t(hw::sqrt64(uint64_t(ry2 * ry2 - dy2 * dy2) << 8)); // 16 ry2 sqrt(1 - ..)
        const int width = int((2 * rx2 * root16 + 16 * ry2) / (32 * ry2));                // the chord, rounded
        x0 = (p.x0 + p.x1 - width) / 2;                                             // centred
        x1 = x0 + width;
    }
    x0 = std::clamp(x0, 0, 255);
    x1 = std::clamp(x1, 0, 256);
    if (x0 == 0 && x1 == 256)
        x1 = 255;
    return maskSpan(x0, x1);
}

void Renderer::finishScreen(Engine screen, const ScreenLayout &layout, DisplayState &out)
{
    placeWindows(screen, layout); // first: a LineEffect may own an image layer
    const uint32_t imageStart = platform::ticks();
    buildImages(screen, layout, out[screen]); // then: the layers' z place the sprites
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
    if (const ScreenWindow *window = node.as<ScreenWindow>())
    {
        DL_ASSERT(screenWindowCount_ < MAX_SCREEN_WINDOWS, "more than %d ScreenWindow nodes in the tree",
                  MAX_SCREEN_WINDOWS);
        if (window->isVisibleInTree())
        {
            screenWindowFactor_[screenWindowCount_] = factor;
            screenWindows_[screenWindowCount_++] = window;
        }
    }
    if (const LineEffect *effect = node.as<LineEffect>())
    {
        DL_ASSERT(lineEffectCount_ < MAX_LINE_EFFECTS, "more than %d LineEffect nodes in the tree", MAX_LINE_EFFECTS);
        if (effect->isVisibleInTree())
            lineEffects_[lineEffectCount_++] = effect;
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
    auto addSprite = [&](const Node2D &n, const Texture *texture, int frame, Screens screens, int opacity,
                         bool window = false) {
        if (!n.isVisibleInTree() || !texture || count_ >= MAX_COLLECTED || (opacity <= 0 && !window))
            return;
        CollectedSprite item{&n,     texture, frame, screens, 0, z, factor, false, {}, uint8_t(std::min(opacity, 16)),
                             window};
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
                  sprite->screens(), sprite->opacity, sprite->asWindow);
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
        e.window = item.window;
        e.translucent = item.opacity < 16 && !item.window;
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

// Each image layer shows the window of its image's cells that the screen sees (imageWindow).
// Cells outside the image stay blank, so the image is clipped at its edges. The windows
// live here (imageMaps_); the DisplayState points at them. A layer whose image, window,
// tiles and palette are as last frame keeps its window and version: a still image costs
// neither a rebuild nor a copy into VRAM, and a scrolling one is rebuilt only when it
// crosses into another cell (each 8 pixels). A turned or scaled one is rebuilt when the
// cells around the turned screen change.
bool Renderer::imageWindow(const Transform2D &global, int shiftX, int shiftY, int w, int h,
                           const ScreenLayout &layout, ImageWindow &out)
{
    const int x = global.origin.x.roundToInt() - shiftX, y = global.origin.y.roundToInt() - shiftY;
    if (global.isTranslation())
    {
        // The image's top-left corner at screen (x, y): screen pixel 0 shows image pixel
        // ox = -x, in the window starting at cell ox >> 3 (rounding down, also for negative
        // ox), ox & 7 pixels in; likewise for rows.
        if (x >= layout.width || y >= layout.height || x + w <= 0 || y + h <= 0)
            return false;
        const int ox = -x, oy = -y;
        out = {ox >> 3, oy >> 3, IMAGE_COLS, IMAGE_ROWS, 256, 0, 0, 256, (ox & 7) << 8, (oy & 7) << 8};
        return true;
    }
    Transform2D basis = global;
    basis.origin = {};
    if (basis.determinant() == 0)
        return false;
    const Transform2D inv = basis.inverse(); // screen offset -> image offset
    const fx8 m[4] = {fx8(inv.a), fx8(inv.b), fx8(inv.c), fx8(inv.d)};
    for (fx8 e : m)
        if (e.raw() < INT16_MIN || e.raw() > INT16_MAX)
            return false; // scaled down past 1/128: too small to show
    // The image points at the screen's corners: their bounds, clipped to the image.
    auto imagePoint = [&](int sx, int sy) { return inv.applyBasis(Vector2{sx - x, sy - y}); };
    const Vector2 corners[4] = {imagePoint(0, 0), imagePoint(layout.width, 0), imagePoint(0, layout.height),
                                imagePoint(layout.width, layout.height)};
    fx12 minX = corners[0].x, maxX = minX, minY = corners[0].y, maxY = minY;
    for (const Vector2 &c : corners)
    {
        minX = std::min(minX, c.x);
        maxX = std::max(maxX, c.x);
        minY = std::min(minY, c.y);
        maxY = std::max(maxY, c.y);
    }
    const int x0 = std::max(0, minX.floorToInt()), x1 = std::min(w, maxX.floorToInt() + 1);
    const int y0 = std::max(0, minY.floorToInt()), y1 = std::min(h, maxY.floorToInt() + 1);
    if (x0 >= x1 || y0 >= y1)
        return false;
    out.col0 = x0 >> 3;
    out.row0 = y0 >> 3;
    out.cols = std::min(IMAGE_MAP_CELLS, ((x1 + 7) >> 3) - out.col0);
    out.rows = std::min(IMAGE_MAP_CELLS, ((y1 + 7) >> 3) - out.row0);
    out.pa = int16_t(m[0].raw());
    out.pb = int16_t(m[1].raw());
    out.pc = int16_t(m[2].raw());
    out.pd = int16_t(m[3].raw());
    // Screen pixel (0, 0) in the window, in 1/256 pixel.
    out.refX = (corners[0].x - fx12(out.col0 * 8)).raw() >> 4;
    out.refY = (corners[0].y - fx12(out.row0 * 8)).raw() >> 4;
    return true;
}

void Renderer::buildImages(Engine screen, const ScreenLayout &layout, ScreenState &out)
{
    const int s = int(screen);
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
    {
        ImageMap &map = imageMaps_[s][layer];
        out.images[layer].map = &map;

        // The last one in the tree on this layer that overlaps the screen.
        const Background2D *shown = nullptr;
        ImageWindow window;
        int shownZ = 0, shownOrder = -1;
        for (int i = 0; i < backgroundCount_; i++)
        {
            const Background2D &b = *backgrounds_[i];
            if (int(b.layer) != layer || !includes(b.screens(), screen) || !b.texture()->tiles(screen).valid())
                continue;
            int shiftX, shiftY;
            shiftFor(s, backgroundFactor_[i], layout, shiftX, shiftY);
            ImageWindow w;
            if (!imageWindow(b.globalTransform(), shiftX, shiftY, b.texture()->width(), b.texture()->height(), layout,
                             w))
                continue;
            if (shown)
                stats_.hiddenBackgrounds[s]++;
            shown = &b;
            shownZ = backgroundZ_[i];
            shownOrder = backgroundOrder_[i];
            window = w;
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
            int shiftX, shiftY;
            shiftFor(s, tileLayerFactor_[i], layout, shiftX, shiftY);
            ImageWindow w;
            if (!imageWindow(t.globalTransform(), shiftX, shiftY, t.map()->width() * set.tileSize(),
                             t.map()->height() * set.tileSize(), layout, w))
                continue;
            if (shown || tiles)
                stats_.hiddenBackgrounds[s]++;
            tiles = &t;
            shown = nullptr;
            shownZ = tileLayerZ_[i];
            shownOrder = tileLayerOrder_[i];
            window = w;
        }

        // A Keyboard on this layer and engine wins over the backgrounds (never turned).
        const Keyboard *keyboard = nullptr;
        for (int i = 0; i < keyboardCount_; i++)
        {
            const Keyboard &k = *keyboards_[i];
            if (int(k.layer) != layer || k.engine() != screen)
                continue;
            int shiftX, shiftY;
            shiftFor(s, keyboardFactor_[i], layout, shiftX, shiftY);
            Transform2D at;
            at.origin = k.globalPosition() - k.size / 2;
            ImageWindow w;
            if (!imageWindow(at, shiftX, shiftY, k.cellCols() * 8, k.cellRows() * 8, layout, w))
                continue;
            keyboard = &k;
            shownZ = keyboardZ_[i];
            window = w;
        }

        if (keyboard)
            tiles = nullptr;
        // A LineEffect that places this layer itself (PerspectiveEffect) gets the image whole, from
        // its top-left cell at the identity placement; repeated to fill the map if it tiles it.
        int whole = 0;
        if (!keyboard && (shown || tiles))
            for (int i = 0; i < effectCountFor_[s]; i++)
                if (effectsFor_[s][i]->ownedLayers() & (1u << layer))
                    whole = std::max(whole, effectsFor_[s][i]->tilesLayers() ? 2 : 1);
        if (whole)
        {
            const int w = shown ? shown->texture()->width() : tiles->map()->width() * tiles->map()->tileSet().tileSize();
            const int h = shown ? shown->texture()->height() : tiles->map()->height() * tiles->map()->tileSet().tileSize();
            window = ImageWindow{};
            window.cols = whole == 2 ? IMAGE_MAP_CELLS : std::min(IMAGE_MAP_CELLS, (w + 7) / 8);
            window.rows = whole == 2 ? IMAGE_MAP_CELLS : std::min(IMAGE_MAP_CELLS, (h + 7) / 8);
        }
        out.images[layer].wrap = whole == 2;
        const Texture *t = keyboard ? nullptr : shown ? shown->texture() : tiles ? &tiles->map()->tileSet().image() : nullptr;
        layerUsed_[s][layer] = t || keyboard;
        layerOpacity_[s][layer] = keyboard ? 16 : shown ? std::clamp(shown->opacity, 0, 16)
                                             : tiles ? std::clamp(tiles->opacity, 0, 16) : 16;
        layerZ_[s][layer] = shownZ;
        if (!t && !keyboard)
            window = ImageWindow{};
        const int col0 = window.col0, row0 = window.row0;
        ImageWindowSource key{t, 0, col0, row0, t ? t->tiles(screen).value : -1, t ? t->paletteSlot(screen) : -1,
                              window.cols, window.rows, whole};
        if (tiles) // the map, not just its image, decides the cells; animations change them
        {
            key.source = tiles->map();
            key.version = tiles->map()->tileSet().lastAnimationChange(animationClock_);
        }
        if (keyboard)
            key = ImageWindowSource{keyboard, keyboard->version(), col0, row0, -1, -1, window.cols, window.rows};
        if (key != imageKeys_[s][layer])
        {
            imageKeys_[s][layer] = key;
            imageVersions_[s][layer]++;
            for (int r = 0; r < map.rows; r++) // blank the last window (the rest is blank already)
                std::fill(map.cells[r], map.cells[r] + map.cols, uint16_t(0));
            map.cols = uint8_t(window.cols);
            map.rows = uint8_t(window.rows);
            // Repeated (whole == 2): the image once per block of its size, across the map.
            const int imageCols = keyboard ? 1 : tiles ? tiles->map()->width() * tiles->map()->tileSet().cellsPerTile()
                                               : t ? (t->width() + 7) / 8 : 1;
            const int imageRows = keyboard ? 1 : tiles ? tiles->map()->height() * tiles->map()->tileSet().cellsPerTile()
                                               : t ? (t->height() + 7) / 8 : 1;
            const int stepX = whole == 2 ? imageCols : IMAGE_MAP_CELLS, stepY = whole == 2 ? imageRows : IMAGE_MAP_CELLS;
            for (int by = 0; by < (whole == 2 ? IMAGE_MAP_CELLS : 1); by += stepY)
                for (int bx = 0; bx < (whole == 2 ? IMAGE_MAP_CELLS : 1); bx += stepX)
                {
                    if (keyboard) // its cells are hardware entries already
                        fillCells(keyboard->cells(), keyboard->cellCols(), keyboard->cellRows(), 0, col0, row0, map);
                    else if (tiles)
                        fillTiles(*tiles->map(),
                                  uint16_t((t->tiles(screen).value - 1) | (t->paletteSlot(screen) << 12)), col0 - bx,
                                  row0 - by, animationClock_, map);
                    else if (t)
                    {
                        // A map entry plus `add` is the hardware entry: the tile number moves to the
                        // texture's run in the pool (map tile numbers are 1-based; the sum stays below
                        // 1024), the flip bits stay, and the palette goes into bits 12-15.
                        const uint16_t add = uint16_t((t->tiles(screen).value - 1) | (t->paletteSlot(screen) << 12));
                        fillCells(t->data()->map, (t->width() + 7) / 8, (t->height() + 7) / 8, add, col0 - bx,
                                  row0 - by, map);
                    }
                }
        }
        ImageLayerState &state = out.images[layer];
        state.version = imageVersions_[s][layer];
        state.placement = {window.pa, window.pb, window.pc, window.pd, window.refX, window.refY};
    }
}

void Renderer::fillCells(const uint16_t *cells, int cellsWide, int cellsHigh, uint16_t add, int col0, int row0,
                         ImageMap &map)
{
    for (int r = 0; r < map.rows; r++)
    {
        const int row = row0 + r;
        if (row < 0 || row >= cellsHigh)
            continue;
        const int c0 = std::max(0, -col0), c1 = std::min(int(map.cols), cellsWide - col0);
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
    for (int r = 0; r < map.rows; r++)
    {
        const int cy = row0 + r;
        if (cy < 0 || cy >= cellsHigh)
            continue;
        const int ty = cy / k, sy = cy % k;
        for (int c = 0; c < map.cols; c++)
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
