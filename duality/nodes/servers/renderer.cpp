#include "duality/core/hash.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/render/textures/bitmap_palette.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/sprite_palettes.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/intrinsics.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/world_label2d.h"
#include "duality/nodes/2d/canvas/parallax2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/effects/layer_effect.h"
#include "duality/nodes/2d/effects/raw_line_effect.h"
#include "duality/nodes/2d/effects/screen_effect.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/2d/effects/screen_window.h"
#include "duality/nodes/2d/particles/particles2d.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/gui/nine_patch_rect.h"
#include "duality/nodes/gui/texture_button.h"
#include "duality/nodes/gui/texture_progress_bar.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/platform.h"
#include "duality/render/2d/map_chunk_cache.h"
#include "duality/render/2d/screen_effects.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/text/debug_text.h"
#include "duality/render/text/label_text.h"

#include <initializer_list>
#include <algorithm>
#include <cstdlib>
#include <cstring>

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
    MapChunkCache::instance().newFrame();
    animationClock_++;
    sprite_palettes::animate(animationClock_); // palette cycles (render/textures/texture.h)
    stats_ = {};
    quads_.clear();
    quadBand_ = 0;
    toonUsed_ = 0;
    if (quadRecord_)
        quadRecord_->count = 0;
}

void Renderer::build(const Node &root, const ScreenLayout &layout, DisplayState &out)
{
    beginFrame();
    build(root, layout, out, Screens::Both);
    composeLines(out);
}

void Renderer::composeLines(DisplayState &out)
{
    const uint32_t lineStart = platform::ticks();
    buildLineTables(out);
    stats_.lineMicros += int(platform::ticksToMicros(platform::ticks() - lineStart));
}

void Renderer::buildLineTables(DisplayState &out)
{
    lineBuffer_ ^= 1;
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        ScreenState &screen = out.screens[s];
        const ScreenEffects &e = screen.effects;
        screen.windows = WindowState{};
        screen.lines = nullptr;
        const PlacedWindow *placed = placedWindows_[s];
        const bool windows = placed[0].used || placed[1].used || placed[2].used;
        if (!e.mask && !windows && layerEffectCountFor_[s] == 0 && screenEffectCountFor_[s] == 0 &&
            rawEffectCountFor_[s] == 0)
            continue; // nothing changes from line to line: the registers, once
        // The game's windows: which are on, and their rules.
        if (windows)
        {
            WindowState &w = screen.windows;
            for (int k = 0; k < WINDOWS; k++)
            {
                w.enabled[k] = placed[k].used;
                w.inside[k] = placed[k].inside;
            }
            w.outside = outsideRule_[s];
        }
        // The baseline: the frame's registers (where the renderer put the layers, the rules, the
        // blending), then the windows' edges line by line.
        LineTable &table = lineTables_[lineBuffer_][s];
        // Line 0 encoded once and copied; only a turned layer's reference point moves from line
        // to line (by pb, pd: the matrix's second column).
        table.lines[0] = lineRegisters(screen, 0);
        for (int y = 1; y <= 192; y++)
            table.lines[y] = table.lines[0];
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        {
            const ImagePlacement &p = table.lines[0].images[layer];
            if (p.pb == 0 && p.pd == 0)
                continue;
            for (int y = 1; y < 192; y++)
            {
                table.lines[y].images[layer].refX = p.refX + p.pb * y;
                table.lines[y].images[layer].refY = p.refY + p.pd * y;
            }
        }
        for (int k = 0; k < 2; k++)
            if (placed[k].used)
            {
                uint16_t spans[192];
                for (int y = 0; y < 192; y++)
                    spans[y] = windowSpan(placed[k], y);
                for (int y = 0; y < 192; y++) // (the last line's latch carries into the next frame's first)
                    (k == 0 ? table.lines[y].window0 : table.lines[y].window1) =
                        latchSafeSpan(spans[y], spans[y < 191 ? y + 1 : 0]);
            }
        // The effects: the layers', the screens', the raw ones; each kind in tree order.
        table.hasBackdrop = false;
        runLayerEffects(s, table, e);
        runScreenEffects(s, table, e);
        for (int i = 0; i < rawEffectCountFor_[s]; i++)
            for (int y = 0; y < 192; y++)
                rawEffectsFor_[s][i]->line(Engine(s), y, table.lines[y]);
        table.lines[192] = table.lines[0]; // copied after the last line: harmless, the next frame starts over
        table.backdrop[192] = table.backdrop[0];
        // A transition's mask takes both windows: inside them only the backdrop shows and the
        // colour effect applies (fading it); outside, every layer, with effects only if the mask
        // just hides (a slide).
        if (e.mask)
        {
            WindowState &w = screen.windows;
            w = WindowState{};
            w.enabled[int(Window::W0)] = w.enabled[int(Window::W1)] = true;
            w.inside[int(Window::W0)] = w.inside[int(Window::W1)] = window_rule::EFFECTS;
            w.outside = e.maskKeepsEffects ? window_rule::ALL : uint8_t(window_rule::ALL & ~window_rule::EFFECTS);
            for (int y = 0; y <= 192; y++)
            {
                LineState &l = table.lines[y];
                l.window0 = uint16_t(e.mask->lines[y]);
                l.window1 = uint16_t(e.mask->lines[y] >> 16);
                l.windowIn = encodeWindowIn(w);
                l.windowOut = encodeWindowOut(w);
            }
        }
        // How much the DMA copies: the window rules, mosaic and blending too, if they vary.
        // (Compared as whole words, inline: the C library's memcmp goes byte by byte.)
        table.words = LINE_SHORT_WORDS;
        static_assert(sizeof(LineState) == LINE_WORDS * 4);
        const uint32_t *first = reinterpret_cast<const uint32_t *>(&table.lines[0]);
        for (int y = 1; y < 192 && table.words == LINE_SHORT_WORDS; y++)
        {
            const uint32_t *line = reinterpret_cast<const uint32_t *>(&table.lines[y]);
            for (int w = LINE_SHORT_WORDS; w < LINE_WORDS; w++)
                if (line[w] != first[w])
                {
                    table.words = LINE_WORDS;
                    break;
                }
        }
        screen.lines = &table;
    }
    // A backdrop colour per line takes a DMA channel of its own: one screen at a time, the main engine's.
    LineTable *main = out.screens[0].lines ? &lineTables_[lineBuffer_][0] : nullptr;
    LineTable *sub = out.screens[1].lines ? &lineTables_[lineBuffer_][1] : nullptr;
    if (main && sub && main->hasBackdrop && sub->hasBackdrop)
    {
        sub->hasBackdrop = false;
        stats_.gradientsLeftOut[1]++;
    }
}

// The layer effects, layer by layer (back, front, then the text): each line's placement and
// opacity as the effects leave them. A layer at another opacity than the frame's on a line
// makes that line alpha-blend it (the line's fade is off: one mode per line), at its level;
// the frontmost such layer's level wins (it's done last).
void Renderer::runLayerEffects(int s, LineTable &table, const ScreenEffects &e)
{
    if (layerEffectCountFor_[s] == 0)
        return;
    for (int layer : {int(ImageLayer::Back), int(ImageLayer::Front), int(TEXT_LAYER), int(THREE_D_LAYER)})
    {
        bool any = false;
        for (int i = 0; i < layerEffectCountFor_[s]; i++)
            any |= layerEffectsFor_[s][i].layer == layer;
        if (!any)
            continue;
        // (The renderer holds the effects as const, for drawing; beginLines updates their caches.)
        for (int i = 0; i < layerEffectCountFor_[s]; i++)
            if (layerEffectsFor_[s][i].layer == layer)
                const_cast<LayerEffect *>(layerEffectsFor_[s][i].effect)->beginLines(Engine(s));
        const bool text = layer == TEXT_LAYER;
        if (layer == THREE_D_LAYER) // the 3D picture: only its horizontal scroll (refX), no opacity
        {
            for (int y = 0; y < 192; y++)
            {
                LineState &r = table.lines[y];
                LayerLine l;
                l.placement.refX = int32_t(int16_t(r.threeDScrollX)) * 256;
                for (int i = 0; i < layerEffectCountFor_[s]; i++)
                    if (layerEffectsFor_[s][i].layer == layer)
                        layerEffectsFor_[s][i].effect->line(Engine(s), y, l);
                r.threeDScrollX = uint16_t((l.placement.refX >> 8) & 0x1FF); // BG0HOFS: 9 bits
            }
            continue;
        }
        const uint8_t bit = text ? fx_target::BG1 : uint8_t(fx_target::BG2 << layer);
        const int frameOpacity = text ? (e.alphaTargets & fx_target::BG1 ? e.alpha : 16) : layerOpacity_[s][layer];
        for (int y = 0; y < 192; y++)
        {
            LineState &r = table.lines[y];
            LayerLine l;
            if (text)
            {
                l.placement.refX = int32_t(int16_t(r.labelScrollX)) * 256;
                l.placement.refY = int32_t(int16_t(r.labelScrollY)) * 256;
            }
            else
                l.placement = r.images[layer];
            l.opacity = frameOpacity;
            for (int i = 0; i < layerEffectCountFor_[s]; i++)
                if (layerEffectsFor_[s][i].layer == layer)
                    layerEffectsFor_[s][i].effect->line(Engine(s), y, l);
            if (text)
            {
                r.labelScrollX = uint16_t(l.placement.refX >> 8);
                r.labelScrollY = uint16_t(l.placement.refY >> 8);
            }
            else
                r.images[layer] = l.placement;
            if (l.opacity == frameOpacity)
                continue;
            const int opacity = std::clamp(l.opacity, 0, 16);
            const bool alphaMode = (r.blendControl >> BLEND_MODE_SHIFT & 3) == 1;
            uint16_t first = alphaMode ? uint16_t(r.blendControl & 0x3F) : uint16_t(e.alphaTargets & 0x3F);
            first = opacity < 16 ? uint16_t(first | bit) : uint16_t(first & ~bit);
            r.blendControl = uint16_t((first ? BLEND_MODE_ALPHA : 0) | first | BLEND_SECOND_TARGETS);
            if (opacity < 16)
                r.blendAlpha = encodeBlendAlpha(opacity);
        }
    }
}

// The screen effects: each line's backdrop colour and fade as they leave them. A fade on a
// line is that line's colour effect (on the ScreenEnvironment's fade layers, or the game's
// layers); a backdrop that differs from the frame's on any line makes the table carry one per line.
void Renderer::runScreenEffects(int s, LineTable &table, const ScreenEffects &e)
{
    if (screenEffectCountFor_[s] == 0)
        return;
    const uint16_t frameBackdrop = uint16_t(shownBackdrop_[s] < 0 ? 0 : shownBackdrop_[s]);
    const int frameFade = e.effect == ColorEffect::Darken ? -int(e.level) : e.effect == ColorEffect::Brighten ? e.level : 0;
    const uint8_t fadeLayers = e.effect != ColorEffect::None ? e.targets : uint8_t(screen::Layers::Game);
    for (int y = 0; y < 192; y++)
    {
        ScreenLine l;
        l.backdrop = Color(frameBackdrop);
        l.fade = frameFade;
        for (int i = 0; i < screenEffectCountFor_[s]; i++)
            screenEffectsFor_[s][i]->line(Engine(s), y, l);
        table.backdrop[y] = uint16_t(l.backdrop.value & 0x7FFF);
        table.hasBackdrop |= table.backdrop[y] != frameBackdrop;
        if (l.fade == frameFade)
            continue;
        LineState &r = table.lines[y];
        const int fade = std::clamp(l.fade, -MAX_EFFECT_LEVEL, MAX_EFFECT_LEVEL);
        if (fade == 0)
        {
            ScreenEffects none = e;
            none.effect = ColorEffect::None;
            r.blendControl = encodeBlendControl(none);
            continue;
        }
        const ColorEffect mode = fade < 0 ? ColorEffect::Darken : ColorEffect::Brighten;
        r.blendControl = uint16_t(uint16_t(mode) << BLEND_MODE_SHIFT | fadeLayers | BLEND_SECOND_TARGETS);
        r.blendFade = uint16_t(fade < 0 ? -fade : fade);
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
    layerEffectCount_ = screenEffectCount_ = rawEffectCount_ = 0;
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
    for (int i = 0; i < count_; i++)
        sorted_[i] = {items_[i].sortKey, uint16_t(i)};
    std::sort(sorted_, sorted_ + count_, [](const SortedSprite &a, const SortedSprite &b) { return a.sortKey > b.sortKey; });

    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens, screen))
            finishScreen(screen, layout, out);
    const uint32_t textStart = platform::ticks();
    for (int s = 0; s < ENGINE_COUNT; s++)
        labelsShown_[s] = labelsTranslucent_[s] = labelLevel_[s] = labelsMosaic_[s] = labelMosaic_[s] = 0;
    for (int i = 0; i < labelCount_; i++) // tree order: later labels overwrite earlier ones' cells
    {
        const Label &label = *labels_[i];
        label_text::TextBox box = label.textBox();
        const int opacity = label.drawnModulate().opacity16();
        box.visible = box.visible && opacity > 0;
        stats_.labelsRedrawn += label_text::update(box, labels_[i]->strip, layout, out);
        const int s = label.strip.screen;
        if (!box.visible || s < 0 || !includes(screens, Engine(s)))
            continue;
        labelsShown_[s]++;
        if (opacity < 16 && labelsTranslucent_[s]++ == 0)
            labelLevel_[s] = opacity;
        if (label.drawnMosaic() > 1)
        {
            labelsMosaic_[s]++;
            labelMosaic_[s] = std::max(labelMosaic_[s], label.drawnMosaic());
        }
    }
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens, screen))
            setLabelAlpha(screen, out[screen].effects);
    attachTextEffects(screens);
    label_text::takeUploads(out, screens);
    stats_.labels += labelCount_;
    stats_.textMicros += int(platform::ticksToMicros(platform::ticks() - textStart));
}

void Renderer::clear(Engine screen, const ScreenLayout &layout, DisplayState &out)
{
    count_ = labelCount_ = backgroundCount_ = tileLayerCount_ = keyboardCount_ = 0;
    screenWindowCount_ = layerEffectCount_ = screenEffectCount_ = rawEffectCount_ = 0;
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

// Labels share one layer (BG1), so it's see-through only if every label shown on the screen
// is: at the first one's level, or the screen's if anything else set one. Otherwise the
// see-through ones are drawn opaque. Either way, those at another level are counted.
void Renderer::setLabelAlpha(Engine screen, ScreenEffects &effects)
{
    const int s = int(screen), translucent = labelsTranslucent_[s];
    if (labelsMosaic_[s] > 0 && labelsMosaic_[s] == labelsShown_[s]) // the text layer pixelates: all asked to
    {
        effects.mosaicLayers |= fx_target::BG1;
        effects.layerMosaic = uint8_t(std::max(int(effects.layerMosaic), labelMosaic_[s]));
    }
    if (translucent == 0)
        return;
    if (translucent < labelsShown_[s])
    {
        stats_.alphaMismatches[s] += translucent;
        return;
    }
    const bool levelSet = effects.alpha < 16 || spriteAlpha_[s] >= 0;
    if (!levelSet)
        effects.alpha = uint8_t(labelLevel_[s]);
    effects.alphaTargets |= fx_target::BG1;
    if (labelLevel_[s] != effects.alpha)
        stats_.alphaMismatches[s]++;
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
    screenEffectCountFor_[s] = rawEffectCountFor_[s] = layerEffectCountFor_[s] = 0;
    for (int i = 0; i < screenEffectCount_; i++)
        if (const ScreenEnvironment *env = screenEffects_[i]->parent()->as<ScreenEnvironment>();
            env && env->appliesTo(screen))
            screenEffectsFor_[s][screenEffectCountFor_[s]++] = screenEffects_[i];
    for (int i = 0; i < rawEffectCount_; i++)
        if (includes(rawEffects_[i]->screens, screen))
            rawEffectsFor_[s][rawEffectCountFor_[s]++] = rawEffects_[i];
}

// The layer effects whose parent shows an image layer on this screen (buildImages chose it), and
// on the main engine with 3D on BG0, those under the current Camera3D: the 3D picture's.
void Renderer::attachLayerEffects(Engine screen)
{
    const int s = int(screen);
    const bool threeD = screen == Engine::Main && screen_plan::current(screen).roles[0] == LayerRole::ThreeD;
    for (int i = 0; i < layerEffectCount_; i++)
    {
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
            if (layerNode_[s][layer] && layerEffects_[i]->parent() == layerNode_[s][layer])
                layerEffectsFor_[s][layerEffectCountFor_[s]++] = {layerEffects_[i], uint8_t(layer)};
        if (const Camera3D *camera = layerEffects_[i]->parent()->as<Camera3D>(); threeD && camera && camera->isCurrent())
            layerEffectsFor_[s][layerEffectCountFor_[s]++] = {layerEffects_[i], THREE_D_LAYER};
    }
}

// The layer effects under Labels: the text layer of the screen their Label is on.
void Renderer::attachTextEffects(Screens screens)
{
    for (int i = 0; i < layerEffectCount_; i++)
        if (const Label *label = layerEffects_[i]->parent()->as<Label>())
        {
            const int s = label->strip.screen;
            if (s >= 0 && includes(screens, Engine(s)) && label->isVisibleInTree())
                layerEffectsFor_[s][layerEffectCountFor_[s]++] = {layerEffects_[i], TEXT_LAYER};
        }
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

// The DS's window edges are a latch: inside from x == X1 until x == X2, not reset between lines.
// A span to the right edge (X2 = 0: 256) leaves it set into the next line, which is then also lit
// from x 0 to its own X2 (a stray line across the screen, where an ellipse narrows away from the
// edge) unless that line clears it at x 0 (X2 = 0: empty, or to the edge too) or starts there
// (X1 = 0). Only then does the span end at 255 instead: that line is one pixel short.
uint16_t Renderer::latchSafeSpan(uint16_t span, uint16_t nextLine)
{
    if (span == 0 || (span & 0xFF) != 0)
        return span; // nothing, or it ends before the edge: the latch is clear after it
    if ((nextLine & 0xFF) == 0 || (nextLine >> 8) == 0)
        return span;
    const int x1 = span >> 8;
    return x1 < 255 ? uint16_t((x1 << 8) | 255) : 0;
}

void Renderer::finishScreen(Engine screen, const ScreenLayout &layout, DisplayState &out)
{
    placeWindows(screen, layout);
    tints_.begin(screen);
    const uint32_t imageStart = platform::ticks();
    buildImages(screen, layout, out[screen]); // then: the layers' z place the sprites
    attachLayerEffects(screen);
    stats_.imageMicros += int(platform::ticksToMicros(platform::ticks() - imageStart));
    bitmaps_.begin(screen);
    const uint32_t spriteStart = platform::ticks();
    buildScreen(screen, layout, out[screen]);
    stats_.spriteMicros += int(platform::ticksToMicros(platform::ticks() - spriteStart));
    bitmaps_.end(screen);
    tints_.end(screen);
    stats_.tintsLeftOut[int(screen)] += tints_.leftOut(screen);
    stats_.tintedPalettes[int(screen)] = tints_.used(screen);
    out[screen][BgLayer::Labels] = BgMap{};
    out[screen].effects = screen::effects(screen);
    setAlpha(screen, out[screen].effects);
    applyTint(screen);
    ScreenEffects &e = out[screen].effects; // the nodes' mosaic (labels add theirs later)
    e.spriteMosaic = uint8_t(spriteMosaic_[int(screen)]);
    e.layerMosaic = 1;
    e.mosaicLayers = 0;
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        if (layerUsed_[int(screen)][layer] && layerMosaic_[int(screen)][layer] > 1)
        {
            e.mosaicLayers |= uint8_t(fx_target::BG2 << layer);
            e.layerMosaic = uint8_t(std::max(int(e.layerMosaic), layerMosaic_[int(screen)][layer]));
        }
    // Debug text is on the bottom screen.
    out[screen][BgLayer::Debug] = screen == Engine::Sub ? debug_text::map() : BgMap{};
    if (screen == Engine::Main) // the 3D layer: behind all 2D, or where its frontmost quad is
    {
        out.threeD.priority = uint8_t(quadBand_ ? quadBand_ : THREE_D_PRIORITY);
        // Overbright quads: highlight shading and their toon table, unless Toon / Highlight meshes
        // have it this frame (then the 3D renderer set both).
        if (!toonTableTaken_ && toonUsed_)
        {
            out.threeD.control |= gx_control::HIGHLIGHT;
            for (int i = 0; i < 32; i++)
                out.threeD.toonTable[i] = (toonUsed_ >> i) & 1u ? toon_[i] : 0;
        }
        else if (!toonTableTaken_)
            out.threeD.control &= uint16_t(~gx_control::HIGHLIGHT);
    }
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

namespace {

// node.as<T>() on its type, already read.
template <class T> const T *asType(const Node &node, const TypeInfo &type)
{
    return Node::typeIs<T>(type) ? static_cast<const T *>(&node) : nullptr;
}

// TypeInfo::drawnKinds2D's bits. A type can have several (a Particles2D is a Sprite2D).
namespace kind2D {
enum : uint16_t
{
    KNOWN = 1 << 0, // the others are worked out
    CANVAS_LAYER = 1 << 1,
    PARALLAX = 1 << 2,
    NODE_2D = 1 << 3,
    LABEL = 1 << 4,
    WORLD_LABEL = 1 << 5,
    BACKGROUND = 1 << 6,
    TILE_LAYER = 1 << 7,
    SCREEN_WINDOW = 1 << 8,
    EFFECT = 1 << 9, // LayerEffect, ScreenEffect or RawLineEffect
    KEYBOARD = 1 << 10,
    PARTICLES = 1 << 11,
    SPRITE = 1 << 12,
    GUI_PICTURE = 1 << 13, // TextureButton, TextureProgressBar or NinePatchRect
};

template <class T> uint16_t bitIf(const TypeInfo &type, int bit) { return uint16_t(Node::typeIs<T>(type) ? bit : 0); }

uint16_t of(const TypeInfo &type)
{
    if (type.drawnKinds2D == 0)
        type.drawnKinds2D = uint16_t(
            KNOWN | bitIf<CanvasLayer>(type, CANVAS_LAYER) | bitIf<Parallax2D>(type, PARALLAX) |
            bitIf<Node2D>(type, NODE_2D) | bitIf<Label>(type, LABEL) | bitIf<WorldLabel2D>(type, WORLD_LABEL) |
            bitIf<Background2D>(type, BACKGROUND) | bitIf<TileMapLayer>(type, TILE_LAYER) |
            bitIf<ScreenWindow>(type, SCREEN_WINDOW) | bitIf<LayerEffect>(type, EFFECT) |
            bitIf<ScreenEffect>(type, EFFECT) | bitIf<RawLineEffect>(type, EFFECT) | bitIf<Keyboard>(type, KEYBOARD) |
            bitIf<Particles2D>(type, PARTICLES) | bitIf<Sprite2D>(type, SPRITE) |
            bitIf<TextureButton>(type, GUI_PICTURE) | bitIf<TextureProgressBar>(type, GUI_PICTURE) |
            bitIf<NinePatchRect>(type, GUI_PICTURE));
    return type.drawnKinds2D;
}
} // namespace kind2D

// node as a T if `kinds` has the bit for it.
template <class T> const T *ifKind(const Node &node, uint16_t kinds, int bit)
{
    return kinds & bit ? static_cast<const T *>(&node) : nullptr;
}

} // namespace

void Renderer::collect(const Node &node, int parentZ, Vector2 factor)
{
    const TypeInfo &type = node.type();
    const uint16_t kinds = kind2D::of(type);
    int order = treeOrder_++;
    int z = parentZ;
    if (kinds & kind2D::CANVAS_LAYER)
        factor = {};
    else if (const Parallax2D *p = ifKind<Parallax2D>(node, kinds, kind2D::PARALLAX))
        factor = {factor.x * p->scrollScale.x, factor.y * p->scrollScale.y};
    const Node2D *n2 = ifKind<Node2D>(node, kinds, kind2D::NODE_2D);
    if (n2)
        z = std::clamp(n2->zAsRelative ? parentZ + n2->zIndex : n2->zIndex, -32768, 32767);
    const Label *label = ifKind<Label>(node, kinds, kind2D::LABEL);
    const WorldLabel2D *worldLabel = ifKind<WorldLabel2D>(node, kinds, kind2D::WORLD_LABEL);
    if (label && !worldLabel)
    {
        DL_ASSERT(labelCount_ < MAX_LABELS, "more than %d Labels in the tree "
                  "(Project Settings > Engine limits > Labels)", MAX_LABELS);
        labels_[labelCount_++] = label;
    }
    if (const Background2D *background = ifKind<Background2D>(node, kinds, kind2D::BACKGROUND))
    {
        DL_ASSERT(backgroundCount_ < MAX_BACKGROUNDS, "more than %d Background2D nodes in the tree "
                  "(Project Settings > Engine limits > Background2Ds)", MAX_BACKGROUNDS);
        if (background->isVisibleInTree() && background->texture())
        {
            backgroundZ_[backgroundCount_] = z;
            backgroundOrder_[backgroundCount_] = order;
            backgroundFactor_[backgroundCount_] = factor;
            backgrounds_[backgroundCount_++] = background;
        }
    }
    if (const TileMapLayer *tiles = ifKind<TileMapLayer>(node, kinds, kind2D::TILE_LAYER))
    {
        DL_ASSERT(tileLayerCount_ < MAX_TILE_LAYERS, "more than %d TileMapLayer nodes in the tree "
                  "(Project Settings > Engine limits > TileMapLayers)", MAX_TILE_LAYERS);
        if (tiles->isVisibleInTree() && tiles->map())
        {
            tileLayers_[tileLayerCount_] = tiles;
            tileLayerZ_[tileLayerCount_] = z;
            tileLayerOrder_[tileLayerCount_] = order;
            tileLayerFactor_[tileLayerCount_++] = factor;
        }
    }
    if (const ScreenWindow *window = ifKind<ScreenWindow>(node, kinds, kind2D::SCREEN_WINDOW))
    {
        DL_ASSERT(screenWindowCount_ < MAX_SCREEN_WINDOWS, "more than %d ScreenWindow nodes in the tree "
                  "(Project Settings > Engine limits > ScreenWindows)",
                  MAX_SCREEN_WINDOWS);
        if (window->isVisibleInTree())
        {
            screenWindowFactor_[screenWindowCount_] = factor;
            screenWindows_[screenWindowCount_++] = window;
        }
    }
    const bool lineEffect = kinds & kind2D::EFFECT;
    if (const LayerEffect *effect = lineEffect ? asType<LayerEffect>(node, type) : nullptr)
    {
        DL_ASSERT(layerEffectCount_ < MAX_LINE_EFFECTS, "more than %d LayerEffect nodes in the tree "
                  "(Project Settings > Engine limits > Line effects)", MAX_LINE_EFFECTS);
        if (effect->isVisibleInTree() && effect->parent())
            layerEffects_[layerEffectCount_++] = effect;
    }
    if (const ScreenEffect *effect = lineEffect ? asType<ScreenEffect>(node, type) : nullptr)
    {
        DL_ASSERT(screenEffectCount_ < MAX_LINE_EFFECTS, "more than %d ScreenEffect nodes in the tree "
                  "(Project Settings > Engine limits > Line effects)",
                  MAX_LINE_EFFECTS);
        if (effect->isVisibleInTree() && effect->parent())
            screenEffects_[screenEffectCount_++] = effect;
    }
    if (const RawLineEffect *effect = lineEffect ? asType<RawLineEffect>(node, type) : nullptr)
    {
        DL_ASSERT(rawEffectCount_ < MAX_LINE_EFFECTS, "more than %d RawLineEffect nodes in the tree "
                  "(Project Settings > Engine limits > Line effects)", MAX_LINE_EFFECTS);
        if (effect->isVisibleInTree())
            rawEffects_[rawEffectCount_++] = effect;
    }
    if (const Keyboard *keyboard = ifKind<Keyboard>(node, kinds, kind2D::KEYBOARD))
    {
        DL_ASSERT(keyboardCount_ < MAX_KEYBOARDS, "more than %d Keyboard nodes in the tree "
                  "(Project Settings > Engine limits > Keyboards)", MAX_KEYBOARDS);
        if (keyboard->isVisibleInTree() && keyboard->drawn())
        {
            keyboardZ_[keyboardCount_] = z;
            keyboardFactor_[keyboardCount_] = factor;
            keyboards_[keyboardCount_++] = keyboard;
        }
    }
    // Sprites: Sprite2D, and the GUI nodes drawn from a texture's frames (TextureButton, TextureProgressBar).
    // A nine-patch piece (`piece`) sits at an offset from the node's position, never turned or scaled.
    auto addSprite = [&](const Node2D &n, const Texture *texture, int frame, Screens screens, DrawAs drawAs,
                         bool window = false, bool piece = false, int offsetX = 0, int offsetY = 0) {
        const Color modulate = n.drawnModulate();
        if (!n.isVisibleInTree() || !texture || count_ >= MAX_COLLECTED || (modulate.opacity16() == 0 && !window))
            return;
        const Transform2D &global = n.globalTransform();
        CollectedSprite &item = items_[count_]; // written in place, and kept only if it can be drawn
        item.affine = !piece && !global.isTranslation();
        if (item.affine && !hardwareMatrix(global, item.matrix))
            return;
        item.node = &n;
        item.texture = texture;
        item.frame = frame;
        item.screens = screens;
        item.sortKey = int32_t(uint32_t(z) << 16 | uint32_t(order & 0xFFFF));
        item.z = z;
        item.factor = factor;
        item.modulate = modulate;
        item.mosaic = uint8_t(n.drawnMosaic());
        item.window = window;
        item.drawAs = drawAs;
        item.offsetX = int16_t(offsetX);
        item.offsetY = int16_t(offsetY);
        count_++;
    };
    if (worldLabel)
    {
        if (worldLabel->isVisibleInTree()) // hidden: not drawn, and its picture kept
            if (const Texture *picture = worldLabel->updatePicture())
            {
                const Transform2D &global = worldLabel->globalTransform();
                const Vector2 offset = global * worldLabel->pictureOffset() - global.origin;
                addSprite(*worldLabel, picture, 0, worldLabel->screens, DrawAs::Auto, false, false,
                          offset.x.roundToInt(), offset.y.roundToInt());
            }
    }
    else if (const Particles2D *particles = ifKind<Particles2D>(node, kinds, kind2D::PARTICLES))
    {
        // One unrotated sprite per living particle, at its offset from the node; each takes the next walk
        // order, so the sort keeps them oldest behind newest every frame (std::sort isn't stable). The
        // first goes through addSprite; the rest copy its entry, since all a node's particles share its
        // checks and colours (drawnModulate's divisions, measured at about 16 us a sprite in melonDS).
        const Texture *t = particles->texture();
        const Transform2D &global = particles->globalTransform();
        const int ox = global.origin.x.roundToInt(), oy = global.origin.y.roundToInt();
        const Particle2D *list = particles->particles();
        int first = -1; // the entry the others copy
        for (int i = 0; i < particles->aliveCount(); i++)
        {
            const Vector2 at = particles->localCoords ? global * list[i].position : list[i].position;
            const int dx = at.x.roundToInt() - ox, dy = at.y.roundToInt() - oy;
            if (dx < INT16_MIN || dx > INT16_MAX || dy < INT16_MIN || dy > INT16_MAX)
                continue;
            order = treeOrder_++;
            const int frame = particles->particleFrame(list[i]);
            if (first < 0)
            {
                const int before = count_;
                addSprite(*particles, t, frame, particles->screens(), particles->drawAs, false, true, dx, dy);
                if (count_ == before)
                    break; // hidden, transparent, no texture, or the list is full
                first = before;
                continue;
            }
            if (count_ >= MAX_COLLECTED)
                break;
            CollectedSprite &item = items_[count_++];
            item = items_[first];
            item.frame = frame;
            item.offsetX = int16_t(dx);
            item.offsetY = int16_t(dy);
            item.sortKey = int32_t(uint32_t(z) << 16 | uint32_t(order & 0xFFFF));
        }
    }
    else if (const Sprite2D *sprite = ifKind<Sprite2D>(node, kinds, kind2D::SPRITE))
    {
        const Texture *t = sprite->texture();
        addSprite(*sprite, t, t && sprite->frame >= 0 && sprite->frame < t->frameCount() ? sprite->frame : 0,
                  sprite->screens(), sprite->drawAs, sprite->asWindow);
    }
    else if (!(kinds & kind2D::GUI_PICTURE))
        ;
    else if (const TextureButton *button = asType<TextureButton>(node, type))
        addSprite(*button, button->texture(), button->shownFrame(), button->screens(), button->drawAs);
    else if (const TextureProgressBar *bar = asType<TextureProgressBar>(node, type))
        addSprite(*bar, bar->texture(), bar->shownFrame(), bar->screens(), bar->drawAs);
    else if (const NinePatchRect *panel = asType<NinePatchRect>(node, type))
    {
        const Texture *t = panel->texture();
        if (const NinePatchData *patch = t ? t->ninePatch() : nullptr)
        {
            const int w = panel->drawnWidth(), h = panel->drawnHeight();
            nine_patch::forEachPiece(*patch, w, h, [&](int piece, int x, int y) {
                const NinePatchPiece &p = patch->pieces[piece]; // offsets: the piece's centre from the box's
                addSprite(*panel, t, piece, panel->screens(), DrawAs::Sprite, false, true,
                          x + p.width / 2 - w / 2, y + p.height / 2 - h / 2);
            });
        }
    }

    if (!n2 || !n2->ySortEnabled)
    {
        for (const Node &child : node.children())
            collect(child, z, factor);
        return;
    }
    // y-sort: the children in order of their y (equal y keeps tree order), each followed
    // by its subtree. The list is a slice of ySorted_, given back when done (nested y-sorts
    // take the slices after it). Each y is read once into the key; std::sort sorts in place
    // (std::stable_sort takes a buffer from the heap). y is clamped so the key can't overflow.
    const int first = ySortUsed_;
    constexpr int32_t Y_LIMIT = INT32_MAX / MAX_YSORT - 1;
    for (const Node &child : node.children())
    {
        DL_ASSERT(ySortUsed_ < MAX_YSORT, "more than %d children under y-sorted nodes "
                  "(Project Settings > Engine limits > Y-sorted children)", MAX_YSORT);
        const int32_t y = std::clamp<int32_t>(ySortY(child), -Y_LIMIT, Y_LIMIT);
        ySorted_[ySortUsed_] = {&child, y * MAX_YSORT + (ySortUsed_ - first)};
        ySortUsed_++;
    }
    std::sort(ySorted_ + first, ySorted_ + ySortUsed_,
              [](const YSorted &a, const YSorted &b) { return a.key < b.key; });
    const int end = ySortUsed_;
    for (int i = first; i < end; i++)
        collect(*ySorted_[i].node, z, factor);
    ySortUsed_ = first;
}

// The screen's tint and backdrop (ScreenEnvironment): palettes are uploaded through the tint;
// both are written only when they change.
void Renderer::applyTint(Engine screen)
{
    const Color tint = screen::tint(screen);
    sprite_palettes::setScreenTint(screen, tint);
    label_text::setScreenTint(screen, tint);
    bitmap_palette::setScreenTint(screen, tint);
    const Color chosen = screen::backdrop(screen);
    const uint16_t backdrop = tint.tint(chosen.alpha ? chosen.value : render::defaultBackdrop);
    if (backdrop != shownBackdrop_[int(screen)])
    {
        shownBackdrop_[int(screen)] = backdrop;
        platform::setBackdrop(screen, backdrop);
    }
}

// The image layer (0: BG2, 1: BG3) a node's `layer` names in the screen's plan, or -1 if the plan
// has no Image layer of that name there (platform/screen_plan.h).
int Renderer::imageLayerOf(Engine screen, const char *name) { return layerOf(screen, name, LayerRole::Image); }

int Renderer::layerOf(Engine screen, const char *name, LayerRole role)
{
    const ScreenPlan &plan = screen_plan::current(screen);
    const int bg = name ? plan.layerNamed(core::hashName(name)) : -1;
    return bg >= 2 && plan.roles[bg] == role ? bg - 2 : -1;
}

// A Bitmap or Camera layer: the last Background2D in the tree on it (a bitmap texture: a canvas, or
// imported; the camera's: a direct colour one) that the screen sees, placed as an image is (its top-left at the node, turned and
// scaled with it); the rows changed since the version the layer shows (render/textures/texture.h).
void Renderer::buildBitmap(Engine screen, const ScreenLayout &layout, int layer, ImageLayerState &state)
{
    const int s = int(screen);
    const LayerRole role = screen_plan::current(screen).roles[2 + layer];
    const Background2D *shown = nullptr;
    ImageWindow window;
    int shownZ = 0;
    for (int i = 0; i < backgroundCount_; i++)
    {
        const Background2D &b = *backgrounds_[i];
        if (layerOf(screen, b.layer, role) != layer || !includes(b.screens(), screen) ||
            (role == LayerRole::Camera ? !b.texture()->directPixels()
                                       : !b.texture()->isBitmap() || !b.texture()->bitmapPixels()))
            continue;
        int shiftX, shiftY;
        shiftFor(s, backgroundFactor_[i], layout, shiftX, shiftY);
        ImageWindow w;
        const bool placedByEffect = [&] {
            for (int k = 0; k < layerEffectCount_; k++)
                if (layerEffects_[k]->parent() == &b && layerEffects_[k]->placesLayer())
                    return true;
            return false;
        }();
        if (!imageWindow(b.globalTransform(), shiftX, shiftY, b.texture()->width(), b.texture()->height(), layout,
                         w) &&
            !placedByEffect)
            continue;
        if (shown)
            stats_.hiddenBackgrounds[s]++;
        shown = &b;
        shownZ = backgroundZ_[i];
        window = w;
    }
    layerNode_[s][layer] = shown;
    layerUsed_[s][layer] = shown != nullptr;
    layerZ_[s][layer] = shownZ;
    layerOpacity_[s][layer] = shown ? shown->drawnModulate().opacity16() : 16;
    layerMosaic_[s][layer] = shown ? shown->drawnMosaic() : 1;
    state.map = nullptr;
    state.wrap = false;
    // The placement: the window's reference point, back to the picture's top-left.
    state.placement = {window.pa, window.pb, window.pc, window.pd, window.refX + window.col0 * 8 * 256,
                       window.refY + window.row0 * 8 * 256};
    Texture *t = shown ? shown->texture() : nullptr;
    state.fresh = false;
    state.changedTop = state.changedBottom = 0;
    if (t)
        t->commitDrawn(); // what was drawn this frame becomes a version
    const uint32_t version = t ? t->bitmapVersion() : 0;
    if (t != shownBitmap_[s][layer])
    {
        state.fresh = true; // another picture (or none): cleared, then all of it
        state.changedBottom = uint16_t(t ? t->height() : 0);
    }
    else if (t && version == shownBitmapVersion_[s][layer] + 1)
    {
        state.changedTop = uint16_t(t->changedTop());
        state.changedBottom = uint16_t(t->changedBottom());
    }
    else if (t && version != shownBitmapVersion_[s][layer])
        state.changedBottom = uint16_t(t->height()); // further behind than one change: all of it
    if (state.fresh || state.changedBottom > state.changedTop)
        state.version = ++imageVersions_[s][layer];
    shownBitmap_[s][layer] = t;
    shownBitmapVersion_[s][layer] = version;
    state.bitmap = t ? t->bitmapPixels() : nullptr;
    state.directBitmap = t ? t->directPixels() : nullptr;
    state.bitmapWidth = uint16_t(t ? t->width() : 0);
    state.bitmapHeight = uint16_t(t ? t->height() : 0);
}

// The palette a sprite is drawn with: its texture's, or a tinted copy (Node2D::modulate).
// Procedural textures share extended palette 0, so their copies are of that.
int Renderer::spritePalette(Engine screen, const Texture &texture, Color modulate)
{
    const TextureData *data = texture.data();
    const PaletteKind kind = texture.format() == SpriteFormat::Bpp4 ? PaletteKind::Sprite4 : PaletteKind::Sprite8;
    return data ? tints_.slotFor(screen, kind, data->palette, data->colourCount, texture.paletteSlot(screen), modulate,
                                 data->cycles, data->cycleCount)
                : tints_.slotFor(screen, kind, sprite_palettes::shared + 1, 255, texture.paletteSlot(screen), modulate);
}

bool Renderer::quadsShown(Engine engine) const
{
    return engine == Engine::Main && geometry_ && screen_plan::current(Engine::Main).roles[0] == LayerRole::ThreeD;
}

bool Renderer::wantsQuad(const CollectedSprite &item, int band, const ScreenState &out, QuadReason &reason) const
{
    if (item.drawAs == DrawAs::Sprite || item.window || !item.texture->quadReady())
        return false;
    auto matrixFree = [&] {
        for (int m = 0; m < out.matrixCount; m++)
            if (out.matrices[m] == item.matrix)
                return true;
        return out.matrixCount < MAX_MATRICES;
    };
    if (item.drawAs == DrawAs::Quad)
        reason = QuadReason::Asked;
    else if (!item.texture->hasOamForm())
        reason = QuadReason::Large;
    else if (item.mosaic > 1)
        return false; // quads can't pixelate one by one (the 3D layer's mosaic is all or nothing)
    else if (quadBand_ == band)
        reason = QuadReason::Order;
    else if (item.modulate.tints())
        reason = QuadReason::Tint;
    else if (item.modulate.opacity16() < 16)
        reason = QuadReason::Alpha;
    else if (item.affine && !matrixFree())
        reason = QuadReason::Rotation;
    else if (out.spriteCount == MAX_SPRITES)
        reason = QuadReason::Count;
    else
        return false;
    return true;
}

int Renderer::addQuad(const CollectedSprite &item, int shiftX, int shiftY, QuadReason reason)
{
    const int n = quads_.count() + 1;
    if (quads_.full())
        return 0;
    if (!geometry_->finished() &&
        (geometry_->wordsLeft() - SpriteQuads::SETUP_WORDS - 4 < n * SpriteQuads::MAX_WORDS_PER_QUAD ||
         geometry_->polygons() + n > GX_MAX_POLYGONS || geometry_->vertices() + 4 * n > GX_MAX_VERTICES))
        return 0;
    const int alpha = (item.modulate.alpha * 31 + 127) / 255;
    SpriteQuad q;
    // A particle or nine-patch piece: unturned, at its offset from the node.
    Transform2D placed = item.node->globalTransform();
    if (!item.affine)
        placed = {1, 0, 0, 1, placed.origin};
    if (alpha == 0 || !SpriteQuads::place(placed, item.texture->width(), item.texture->height(),
                                          shiftX - item.offsetX, shiftY - item.offsetY, q))
        return -1;
    q.image = item.texture->quadImage(item.frame);
    q.palette = item.texture->quadPalette();
    q.colour = screen::tint(Engine::Main).tint(item.modulate.value); // the screen's tint on top (as on palettes)
    q.alpha = uint8_t(alpha);
    q.highlight = false;
    if (item.modulate.brightens() && !brighten(item.modulate, q))
        stats_.overbrightLeftOut++;
    if (quadRecord_ && quadRecord_->count < QuadOwners::MAX)
        quadRecord_->entries[quadRecord_->count++] = {item.node, item.texture, reason};
    quads_.add(q);
    stats_.quads++;
    stats_.quadReasons[int(reason)]++;
    return 1;
}

// Overbright (docs/learning/3d.html, section 5g): highlight mode multiplies the texels by the vertex red
// (all three channels: the tint below 1 becomes grey, its largest channel) and adds the toon table's
// entry at that red. So the red picks the entry: the tint's level, or a step or two either side when
// another brightening has it (a change of brightness no one sees).
bool Renderer::brighten(Color modulate, SpriteQuad &quad)
{
    if (toonTableTaken_)
        return false; // Toon / Highlight meshes have the table
    const int grey = std::max({modulate.red(), modulate.green(), modulate.blue()});
    for (int d : {0, -1, 1, -2, 2})
    {
        const int i = grey + d;
        if (i < 0 || i > 31)
            continue;
        if ((toonUsed_ >> i) & 1u)
        {
            if (toon_[i] != modulate.boost)
                continue;
        }
        else
        {
            toonUsed_ |= 1u << i;
            toon_[i] = modulate.boost;
        }
        quad.colour = rgb15(i, i, i);
        quad.highlight = true;
        return true;
    }
    return false;
}

void Renderer::buildScreen(Engine screen, const ScreenLayout &layout, ScreenState &out)
{
    int s = int(screen);
    out.spriteCount = 0;
    out.matrixCount = 0;
    spriteAlpha_[s] = -1;
    spriteMosaic_[s] = 1;

    const bool quadScreen = quadsShown(screen);
    for (int i = 0; i < count_; i++)
    {
        const CollectedSprite &item = items_[sorted_[i].index];
        if (!includes(item.screens, screen))
            continue;
        int shiftX, shiftY;
        shiftFor(s, item.factor, layout, shiftX, shiftY);

        // In front of a layer at the same z or below; behind one above it. (Behind
        // the back layer is behind the front one too: BG2 is always in front of BG3.)
        const bool belowFront = layerUsed_[s][int(ImageLayer::Front)] && item.z < layerZ_[s][int(ImageLayer::Front)];
        const bool belowBack = layerUsed_[s][int(ImageLayer::Back)] && item.z < layerZ_[s][int(ImageLayer::Back)];
        const uint8_t priority = belowBack ? 3 : belowFront ? 2 : 1;

        // 2D through 3D: a quad instead of a hardware sprite (docs/learning/3d.html, section 5g).
        QuadReason reason;
        if (quadScreen && wantsQuad(item, priority, out, reason))
        {
            const int added = addQuad(item, shiftX, shiftY, reason);
            if (added > 0)
            {
                if (quadBand_ == 0)
                    quadBand_ = priority; // the frontmost quad places the 3D layer
                else if (priority != quadBand_)
                    stats_.quadsOutOfOrder++;
            }
            if (added != 0)
                continue; // drawn, or nothing of it on the screen
            stats_.quadsOverBudget++;
        }
        else if (quadScreen && quadBand_ == priority)
            stats_.quadsOutOfOrder++; // a hardware sprite (drawAs Sprite, a window) drawn in front of a quad
        if (!item.texture->hasOamForm())
        {
            stats_.quadsNotShown++;
            continue;
        }
        TileHandle tiles = item.texture->tiles(screen, item.frame);
        if (!tiles.valid())
            continue; // not uploaded on this screen (shouldn't happen while in the tree)

        int w = item.texture->frameWidth(item.frame), h = item.texture->frameHeight(item.frame);
        Vector2 centre = item.node->globalTransform().origin;
        int cx = centre.x.roundToInt() + item.offsetX - shiftX; // world -> screen
        int cy = centre.y.roundToInt() + item.offsetY - shiftY;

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
        e.tiles = tiles;
        e.priority = priority;
        e.window = item.window;
        e.mosaic = item.mosaic > 1;
        if (e.mosaic && item.mosaic > spriteMosaic_[s])
            spriteMosaic_[s] = item.mosaic;
        const int opacity = item.modulate.opacity16();
        e.translucent = opacity < 16 && !item.window;
        if (e.translucent)
        {
            if (spriteAlpha_[s] < 0)
                spriteAlpha_[s] = opacity; // front to back: the frontmost sets the screen's level
            else if (opacity != spriteAlpha_[s])
            {
                // Another level than the screen's: a bitmap sprite, at its own alpha (1..15:
                // (alpha + 1) / 16), tinted into its pixels. Without VRAM for it: the screen's level.
                // (Not for nine-patch pieces: bitmap copies are made per texture, at its one frame size.)
                const TileHandle bitmap = item.texture->ninePatch()
                                              ? TileHandle{}
                                              : bitmaps_.frameFor(screen, *item.texture, item.frame, item.modulate);
                if (bitmap.valid())
                {
                    e.format = SpriteFormat::Bitmap;
                    e.tiles = bitmap;
                    e.alpha = uint8_t(std::clamp(opacity - 1, 1, 15));
                    e.translucent = false;
                    stats_.bitmapSprites[s]++;
                    continue;
                }
                stats_.alphaMismatches[s]++;
            }
        }
        e.palette = uint8_t(spritePalette(screen, *item.texture, item.modulate));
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
// neither a rebuild nor a copy into VRAM. A scrolling one sits in a ring (F8a,
// display_state.h): crossing into another cell (each 8 pixels) writes the column or row
// entering the window and blanks the one leaving, about 130 us in melonDS against 2.6 ms
// for the whole window. A turned or scaled one is rebuilt when the cells around the turned
// screen change. A map whose cells change (TileMapLayer::setCell) has those cells written again.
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
        out = {ox >> 3, oy >> 3, IMAGE_COLS, IMAGE_ROWS, 256, 0, 0, 256, (ox & 7) << 8, (oy & 7) << 8, true};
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

bool Renderer::repeatWindow(const Transform2D &global, int shiftX, int shiftY, ImageWindow &out)
{
    const int x = global.origin.x.roundToInt() - shiftX, y = global.origin.y.roundToInt() - shiftY;
    constexpr int32_t PERIOD = IMAGE_MAP_CELLS * 8 * 256; // the map's width, in 1/256 pixel
    auto wrap = [](int32_t v) { return ((v % PERIOD) + PERIOD) % PERIOD; };
    out = ImageWindow{};
    out.cols = out.rows = IMAGE_MAP_CELLS;
    if (global.isTranslation())
    {
        out.refX = wrap(-x * 256);
        out.refY = wrap(-y * 256);
        return true;
    }
    Transform2D basis = global;
    basis.origin = {};
    if (basis.determinant() == 0)
        return false;
    const Transform2D inv = basis.inverse();
    const fx8 m[4] = {fx8(inv.a), fx8(inv.b), fx8(inv.c), fx8(inv.d)};
    for (fx8 e : m)
        if (e.raw() < INT16_MIN || e.raw() > INT16_MAX)
            return false;
    const Vector2 corner = inv.applyBasis(Vector2{-x, -y}); // the picture's point at screen (0, 0)
    out.pa = int16_t(m[0].raw());
    out.pb = int16_t(m[1].raw());
    out.pc = int16_t(m[2].raw());
    out.pd = int16_t(m[3].raw());
    out.refX = wrap(corner.x.raw() >> 4);
    out.refY = wrap(corner.y.raw() >> 4);
    return true;
}

void Renderer::buildImages(Engine screen, const ScreenLayout &layout, ScreenState &out)
{
    const int s = int(screen);
    // A new screen plan emptied the screen's VRAM: the bitmap layers show their pictures afresh.
    if (planGeneration_[s] != screen_plan::generation(screen))
    {
        planGeneration_[s] = screen_plan::generation(screen);
        for (const Texture *&t : shownBitmap_[s])
            t = nullptr;
    }
    // Backgrounds and tile maps whose `layer` the screen's plan doesn't have: not shown, counted.
    for (int i = 0; i < backgroundCount_; i++)
        if (includes(backgrounds_[i]->screens(), screen) && imageLayerOf(screen, backgrounds_[i]->layer) < 0)
            stats_.layerMissing[s]++;
    for (int i = 0; i < tileLayerCount_; i++)
        if (includes(tileLayers_[i]->screens(), screen) && imageLayerOf(screen, tileLayers_[i]->layer) < 0)
            stats_.layerMissing[s]++;
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
    {
        const LayerRole role = screen_plan::current(screen).roles[2 + layer];
        if (role == LayerRole::Bitmap || role == LayerRole::Camera)
        {
            buildBitmap(screen, layout, layer, out.images[layer]);
            continue;
        }
        out.images[layer].bitmap = nullptr;
        out.images[layer].directBitmap = nullptr;
        ImageMap &map = imageMaps_[s][layer];
        out.images[layer].map = &map;

        // The last one in the tree on this layer that overlaps the screen.
        const Background2D *shown = nullptr;
        ImageWindow window;
        int shownZ = 0, shownOrder = -1;
        for (int i = 0; i < backgroundCount_; i++)
        {
            const Background2D &b = *backgrounds_[i];
            if (imageLayerOf(screen, b.layer) != layer || !includes(b.screens(), screen) ||
                !b.texture()->tiles(screen).valid())
                continue;
            int shiftX, shiftY;
            shiftFor(s, backgroundFactor_[i], layout, shiftX, shiftY);
            ImageWindow w;
            if (b.repeat ? !repeatWindow(b.globalTransform(), shiftX, shiftY, w)
                         : !imageWindow(b.globalTransform(), shiftX, shiftY, b.texture()->width(),
                                        b.texture()->height(), layout, w))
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
            if (imageLayerOf(screen, t.layer) != layer || !includes(t.screens(), screen) ||
                !set.image().tiles(screen).valid() ||
                tileLayerOrder_[i] < shownOrder)
                continue;
            int shiftX, shiftY;
            shiftFor(s, tileLayerFactor_[i], layout, shiftX, shiftY);
            ImageWindow w;
            if (t.repeat ? !repeatWindow(t.globalTransform(), shiftX, shiftY, w)
                         : !imageWindow(t.globalTransform(), shiftX, shiftY, t.map()->width() * set.tileSize(),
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
            if (imageLayerOf(screen, k.layer) != layer || k.engine() != screen)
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
        // A LayerEffect that places this layer itself (PerspectiveEffect) gets the image whole, from
        // its top-left cell at the identity placement; repeated to fill the map if it tiles it.
        const Node *showing = keyboard ? nullptr : shown ? static_cast<const Node *>(shown) : tiles;
        layerNode_[s][layer] = showing;
        int whole = 0;
        if (showing)
            for (int i = 0; i < layerEffectCount_; i++)
                if (layerEffects_[i]->parent() == showing && layerEffects_[i]->placesLayer())
                    whole = std::max(whole, layerEffects_[i]->parentRepeats() ? 2 : 1);
        // A repeating picture no effect places: repeated across the map, placed by repeatWindow.
        const bool repeats = showing && (shown ? shown->repeat : tiles->repeat);
        const bool placedByEffect = whole != 0;
        if (repeats && !placedByEffect)
            whole = 2;
        if (placedByEffect)
        {
            const int w = shown ? shown->texture()->width() : tiles->map()->width() * tiles->map()->tileSet().tileSize();
            const int h = shown ? shown->texture()->height() : tiles->map()->height() * tiles->map()->tileSet().tileSize();
            window = ImageWindow{};
            window.cols = whole == 2 ? IMAGE_MAP_CELLS : std::min(IMAGE_MAP_CELLS, (w + 7) / 8);
            window.rows = whole == 2 ? IMAGE_MAP_CELLS : std::min(IMAGE_MAP_CELLS, (h + 7) / 8);
        }
        const Texture *t = keyboard ? nullptr : shown ? shown->texture() : tiles ? &tiles->map()->tileSet().image() : nullptr;
        layerUsed_[s][layer] = t || keyboard;
        const Color modulate = keyboard ? Color::white() : shown ? shown->drawnModulate()
                                         : tiles ? tiles->drawnModulate() : Color::white();
        layerOpacity_[s][layer] = modulate.opacity16();
        layerMosaic_[s][layer] = keyboard ? 1 : shown ? shown->drawnMosaic() : tiles ? tiles->drawnMosaic() : 1;
        // Its palette: the image's, or a tinted copy of it (a new slot changes the window's key).
        const int palette = t ? tints_.slotFor(screen, PaletteKind::Background, t->data()->palette,
                                               t->data()->colourCount, t->paletteSlot(screen), modulate,
                                               t->data()->cycles, t->data()->cycleCount)
                              : -1;
        layerZ_[s][layer] = shownZ;
        if (!t && !keyboard)
            window = ImageWindow{};
        // Unturned, the part the screen sees goes through a ring: a scroll writes only the cells
        // entering the window and blanks those leaving it (display_state.h, ImageMap).
        const bool ring = whole == 0 && window.unturned && (t || keyboard);
        out.images[layer].wrap = whole == 2 || ring;
        const CellRect rect{window.col0, window.row0, window.cols, window.rows, ring ? 0 : window.col0,
                            ring ? 0 : window.row0};
        ImageWindowSource key{t,           0,      ring ? 0 : rect.col0, ring ? 0 : rect.row0, t ? t->tiles(screen).value : -1,
                              palette,     rect.cols, rect.rows,           whole,                ring};
        if (tiles) // the map, not just its image, decides the cells
            key.source = tiles->map();
        // A streamed map (F8b): its chunks under the window load now, those within MAP_PREFETCH_CELLS
        // around it ahead of the camera, a few a frame, so a scroll finds them loaded.
        if (tiles && tiles->map()->streamed() && rect.cols > 0)
        {
            const TileMapData &m = *tiles->map();
            const int k = m.tileSet().cellsPerTile(), shift = k == 4 ? 2 : k - 1;
            const int c0 = rect.col0 >> shift, r0 = rect.row0 >> shift;
            const int c1 = (rect.col0 + rect.cols + k - 1) >> shift, r1 = (rect.row0 + rect.rows + k - 1) >> shift;
            const int margin = MAP_PREFETCH_CELLS >> shift;
            MapChunkCache::instance().prefetch(m, c0 - margin, r0 - margin, c1 + margin, r1 + margin, c0, r0, c1, r1);
        }
        if (keyboard)
            key = ImageWindowSource{keyboard, keyboard->version(), key.col0, key.row0, -1, -1, rect.cols, rect.rows, 0,
                                    ring};
        // The image's cells in a rectangle; repeated (whole == 2), once per block of the image's size.
        const int imageCols = keyboard ? 1 : tiles ? tiles->map()->width() * tiles->map()->tileSet().cellsPerTile()
                                           : t ? (t->width() + 7) / 8 : 1;
        const int imageRows = keyboard ? 1 : tiles ? tiles->map()->height() * tiles->map()->tileSet().cellsPerTile()
                                           : t ? (t->height() + 7) / 8 : 1;
        auto fill = [&](const CellRect &r) {
            const int stepX = whole == 2 ? imageCols : IMAGE_MAP_CELLS, stepY = whole == 2 ? imageRows : IMAGE_MAP_CELLS;
            for (int by = 0; by < (whole == 2 ? IMAGE_MAP_CELLS : 1); by += stepY)
                for (int bx = 0; bx < (whole == 2 ? IMAGE_MAP_CELLS : 1); bx += stepX)
                {
                    const CellRect part = r.shifted(bx, by);
                    if (keyboard) // its cells are hardware entries already
                        fillCells(keyboard->cells(), keyboard->cellCols(), keyboard->cellRows(), 0, part, map);
                    else if (tiles)
                        fillTiles(*tiles->map(), uint16_t((t->tiles(screen).value - 1) | (palette << 12)), part,
                                  animationClock_, map);
                    else if (t)
                    {
                        // A map entry plus `add` is the hardware entry: the tile number moves to the
                        // texture's run in the pool (map tile numbers are 1-based; the sum stays below
                        // 1024), the flip bits stay, and the palette goes into bits 12-15.
                        const uint16_t add = uint16_t((t->tiles(screen).value - 1) | (palette << 12));
                        fillCells(t->data()->map, (t->width() + 7) / 8, (t->height() + 7) / 8, add, part, map);
                    }
                }
        };
        CellRect &last = imageRects_[s][layer];
        uint64_t rowsChanged = 0, colsChanged = 0;
        const int dc = rect.col0 - last.col0, dr = rect.row0 - last.row0;
        // Cells the game changed since this window was last drawn. Too many to list, or a picture
        // repeated across the map: the whole window.
        const CellChanges *changes = tiles ? tiles->map()->changes() : nullptr;
        const uint32_t changesDrawn = imageChanges_[s][layer];
        const bool cellsChanged = changes && changes->latest() != changesDrawn;
        // Its animated tiles show another frame. A map has few of them: they alone are drawn again.
        const uint32_t animationStep = tiles ? tiles->map()->tileSet().lastAnimationChange(animationClock_) : 0;
        const bool animationStepped = animationStep != imageAnimationSteps_[s][layer];
        const bool redraw = (cellsChanged && (whole == 2 || !changes->knownSince(changesDrawn))) ||
                            (animationStepped && whole == 2);
        imageChanges_[s][layer] = changes ? changes->latest() : 0;
        imageAnimationSteps_[s][layer] = animationStep;
        if (redraw || key != imageKeys_[s][layer] || (ring && (std::abs(dc) > RING_STEP_MAX || std::abs(dr) > RING_STEP_MAX)))
        {
            // Another picture, or a jump: blank the last window, fill the new one.
            imageKeys_[s][layer] = key;
            blankCells(last, map);
            rowsChanged = mapRows(last) | mapRows(rect);
            fill(rect);
        }
        else
        {
            if (ring && (dc || dr))
            {
                // A scroll: blank the columns and rows leaving the window, then fill those entering it.
                const CellRect leavingCols{dc > 0 ? last.col0 : last.col0 + last.cols + dc, last.row0, std::abs(dc), last.rows};
                const CellRect leavingRows{last.col0, dr > 0 ? last.row0 : last.row0 + last.rows + dr, last.cols, std::abs(dr)};
                const CellRect enteringCols{dc > 0 ? rect.col0 + rect.cols - dc : rect.col0, rect.row0, std::abs(dc), rect.rows};
                const CellRect enteringRows{rect.col0, dr > 0 ? rect.row0 + rect.rows - dr : rect.row0, rect.cols, std::abs(dr)};
                blankCells(leavingCols, map);
                blankCells(leavingRows, map);
                fill(enteringCols);
                fill(enteringRows);
                colsChanged = mapCols(leavingCols) | mapCols(enteringCols);
                rowsChanged = mapRows(leavingRows) | mapRows(enteringRows);
            }
            // Draws again the part of the window that shows these cells of the map.
            auto refill = [&](const MapCellRect &c) {
                const int k = tiles->map()->tileSet().cellsPerTile();
                const int c0 = std::max(c.col * k, rect.col0), c1 = std::min((c.col + c.cols) * k, rect.col0 + rect.cols);
                const int r0 = std::max(c.row * k, rect.row0), r1 = std::min((c.row + c.rows) * k, rect.row0 + rect.rows);
                if (c0 >= c1 || r0 >= r1)
                    return;
                const CellRect part{c0, r0, c1 - c0, r1 - r0, rect.baseCol, rect.baseRow};
                blankCells(part, map);
                fill(part);
                rowsChanged |= mapRows(part);
            };
            if (cellsChanged)
                changes->forEachSince(changesDrawn, refill);
            if (animationStepped && tiles)
                forEachAnimatedTile(*tiles->map(), rect, refill);
        }
        ImageLayerState &state = out.images[layer];
        if (rowsChanged || colsChanged)
        {
            last = rect;
            map.cols = uint8_t(rect.cols);
            map.rows = uint8_t(rect.rows);
            state.changedSince = imageVersions_[s][layer]++;
            state.changedRows = rowsChanged;
            state.changedCols = colsChanged;
        }
        state.version = imageVersions_[s][layer];
        // A ring's reference point: the window's screen pixel (0, 0) in the map, which wraps.
        state.placement = {window.pa, window.pb, window.pc, window.pd,
                           ring ? int32_t(uint32_t(window.col0 * 8 * 256 + window.refX) & 0x1FFFFu) : window.refX,
                           ring ? int32_t(uint32_t(window.row0 * 8 * 256 + window.refY) & 0x1FFFFu) : window.refY};
    }
}

uint64_t Renderer::mapRows(const CellRect &r)
{
    uint64_t bits = 0;
    for (int i = 0; i < std::min(r.rows, IMAGE_MAP_CELLS); i++)
        bits |= uint64_t(1) << ((r.row0 + i - r.baseRow) & (IMAGE_MAP_CELLS - 1));
    return bits;
}

uint64_t Renderer::mapCols(const CellRect &r)
{
    uint64_t bits = 0;
    for (int i = 0; i < std::min(r.cols, IMAGE_MAP_CELLS); i++)
        bits |= uint64_t(1) << ((r.col0 + i - r.baseCol) & (IMAGE_MAP_CELLS - 1));
    return bits;
}

void Renderer::blankCells(const CellRect &r, ImageMap &map)
{
    constexpr int M = IMAGE_MAP_CELLS - 1;
    for (int i = 0; i < r.rows; i++)
    {
        uint16_t *dst = map.cells[(r.row0 + i - r.baseRow) & M];
        for (int c = 0; c < r.cols; c++)
            dst[(r.col0 + c - r.baseCol) & M] = 0;
    }
}

void Renderer::fillCells(const uint16_t *cells, int cellsWide, int cellsHigh, uint16_t add, const CellRect &r,
                         ImageMap &map)
{
    constexpr int M = IMAGE_MAP_CELLS - 1;
    const int c0 = std::max(r.col0, 0), c1 = std::min(r.col0 + r.cols, cellsWide); // image columns
    for (int row = std::max(r.row0, 0); row < std::min(r.row0 + r.rows, cellsHigh); row++)
    {
        const uint16_t *src = cells + row * cellsWide;
        uint16_t *dst = map.cells[(row - r.baseRow) & M];
        for (int col = c0; col < c1; col++)
        {
            const uint16_t e = src[col];
            dst[(col - r.baseCol) & M] = e ? uint16_t(e + add) : 0; // 0: a blank cell (entries are never just flips)
        }
    }
}

template <class F>
void Renderer::forEachAnimatedTile(const TileMapData &data, const CellRect &r, F f)
{
    const TileSet &set = data.tileSet();
    const int k = set.cellsPerTile(), shift = k == 4 ? 2 : k - 1;
    const int x0 = std::max(r.col0, 0) >> shift, x1 = std::min((r.col0 + r.cols + k - 1) >> shift, data.width());
    const int y0 = std::max(r.row0, 0) >> shift, y1 = std::min((r.row0 + r.rows + k - 1) >> shift, data.height());
    int last = -1; // neighbours mostly hold the same tile: its answer is kept
    bool animated = false;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
        {
            const int tile = tile_cell::tile(data.cell(x, y));
            if (tile < 0)
                continue;
            if (tile != last)
            {
                last = tile;
                animated = set.isAnimated(tile);
            }
            if (animated)
                f(MapCellRect{x, y, 1, 1});
        }
}

void Renderer::fillTiles(const TileMapData &data, uint16_t add, const CellRect &r, uint32_t clock, ImageMap &map)
{
    constexpr int M = IMAGE_MAP_CELLS - 1;
    const TileSet &set = data.tileSet();
    const int k = set.cellsPerTile();       // 1, 2 or 4 (tiles of 8, 16 or 32 pixels)
    const int shift = k == 4 ? 2 : k - 1; // cells to tiles without a division
    const int cellsWide = data.width() * k, cellsHigh = data.height() * k;
    constexpr uint16_t FX = 1u << 10, FY = 1u << 11; // the map entry's flips (texture.h)
    const int c0 = std::max(r.col0, 0), c1 = std::min(r.col0 + r.cols, cellsWide); // image columns
    for (int cy = std::max(r.row0, 0); cy < std::min(r.row0 + r.rows, cellsHigh); cy++)
    {
        const int ty = cy >> shift, sy = cy & (k - 1);
        uint16_t *dst = map.cells[(cy - r.baseRow) & M];
        for (int cx = c0; cx < c1;)
        {
            const int tx = cx >> shift, end = std::min((tx + 1) << shift, c1);
            const uint16_t cell = data.cell(tx, ty);
            if (!cell)
            {
                cx = end;
                continue;
            }
            // A flipped tile: its cells in mirrored order, each one flipped too.
            const bool fx = cell & tile_cell::FLIP_X, fy = cell & tile_cell::FLIP_Y;
            const uint16_t flips = uint16_t((fx ? FX : 0) | (fy ? FY : 0));
            const int tile = set.animated() ? set.shownTile(tile_cell::tile(cell), clock) : tile_cell::tile(cell);
            for (; cx < end; cx++) // the tile's cells in this row
            {
                const int sx = cx & (k - 1);
                if (const uint16_t e = set.cell(tile, fx ? k - 1 - sx : sx, fy ? k - 1 - sy : sy))
                    dst[(cx - r.baseCol) & M] = uint16_t((e ^ flips) + add);
            }
        }
    }
}

namespace render {

// The shared palette is extended palette 0 (render/textures/sprite_palettes.h): with
// extended palettes on, 8bpp sprites take their colours from there. A copy stays
// (sprite_palettes::shared): tinted procedural sprites are drawn with tinted copies of it.
void setPalette(int first, const uint16_t *colors, int count) { sprite_palettes::setShared(first, colors, count); }

uint16_t defaultBackdrop = 0;

void setBackdrop(uint16_t color)
{
    defaultBackdrop = color; // the renderer shows it each frame, through the screen's tint
    platform::setBackdrop(Engine::Main, color);
    platform::setBackdrop(Engine::Sub, color);
}

} // namespace render
