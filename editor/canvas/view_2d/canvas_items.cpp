#include "editor/canvas/view_2d/canvas_items.h"

#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/text/world_label2d.h"
#include "duality/nodes/2d/canvas/marker2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/gui/nine_patch_rect.h"
#include "duality/nodes/gui/texture_button.h"
#include "duality/nodes/gui/texture_progress_bar.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/text/font.h"
#include "duality/render/text/markup_codes.h"
#include "duality/render/text/text_lines.h"

#include <algorithm>
#include <climits>

namespace {

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

CanvasTransform fromEngine(const Transform2D &t)
{
    return {toFloat(t.a), toFloat(t.b), toFloat(t.c), toFloat(t.d), toFloat(t.origin.x), toFloat(t.origin.y)};
}

void axisBox(CanvasItem &item, float x, float y, float w, float h)
{
    item.corners[0] = {x, y};
    item.corners[1] = {x + w, y};
    item.corners[2] = {x + w, y + h};
    item.corners[3] = {x, y + h};
}

bool isAncestorOrSelf(const Node &ancestor, const Node *node)
{
    for (; node; node = node->parent())
        if (node == &ancestor)
            return true;
    return false;
}

// The characters of a text's bytes [from, to) that are drawn: no markup codes, no line break.
std::string shownText(const char *text, int from, int to)
{
    std::string shown;
    for (int i = from; i < to; i++)
        if (const int n = markup::codeLength(text + i))
            i += n - 1;
        else if (text[i] != '\n')
            shown += text[i];
    return shown;
}

} // namespace

CanvasTransform CanvasTransform::of(const Node2D &node) { return fromEngine(node.globalTransform()); }
CanvasTransform CanvasTransform::parentOf(const Node2D &node) { return fromEngine(node.parentTransform()); }

CanvasPoint CanvasTransform::applyInverse(CanvasPoint p) const
{
    const float det = a * d - b * c;
    if (det == 0)
        return p;
    const float px = p.x - x, py = p.y - y;
    return {(d * px - b * py) / det, (-c * px + a * py) / det};
}

void CanvasItems::collect(Node *root, int (*textWidth)(const Font &, const char *))
{
    items_.clear();
    if (!root)
        return;
    int order = 0;
    walk(*root, 0, order, textWidth);
    std::stable_sort(items_.begin(), items_.end(), [](const CanvasItem &l, const CanvasItem &r) {
        // Labels (BG1) in front of everything; then by z, ties in tree order.
        if (l.textLayer != r.textLayer)
            return r.textLayer;
        return l.z != r.z ? l.z < r.z : l.order < r.order;
    });
}

void CanvasItems::walk(Node &node, int parentZ, int &order, int (*textWidth)(const Font &, const char *))
{
    int z = parentZ;
    if (const Node2D *n2 = node.as<Node2D>())
    {
        z = n2->zAsRelative ? parentZ + n2->zIndex : n2->zIndex;
        if (n2->isVisibleInTree())
        {
            CanvasItem item{};
            item.node = &node;
            item.z = z;
            item.order = order++;
            const CanvasTransform t = CanvasTransform::of(*n2);
            bool have = false;
            // A sprite: a Sprite2D, or the frame a TextureButton (its state) or a
            // TextureProgressBar (its value) shows.
            const Sprite2D *s = node.as<Sprite2D>();
            const TextureButton *tb = s ? nullptr : node.as<TextureButton>();
            const TextureProgressBar *bar = s || tb ? nullptr : node.as<TextureProgressBar>();
            if (s || tb || bar)
            {
                if (const Texture *tex = s ? s->texture() : tb ? tb->texture() : bar->texture())
                {
                    item.kind = CanvasItemKind::Sprite;
                    item.texture = tex;
                    item.frame = tb    ? tb->shownFrame()
                                 : bar ? bar->shownFrame()
                                       : (s->frame >= 0 && s->frame < tex->frameCount() ? s->frame : 0);
                    const float hw = float(tex->width()) / 2, hh = float(tex->height()) / 2;
                    item.corners[0] = t.apply({-hw, -hh});
                    item.corners[1] = t.apply({hw, -hh});
                    item.corners[2] = t.apply({hw, hh});
                    item.corners[3] = t.apply({-hw, hh});
                    have = true;
                }
            }
            else if (const NinePatchRect *panel = node.as<NinePatchRect>())
            {
                // One item per piece, as the renderer draws it: unturned and unscaled.
                const Texture *tex = panel->texture();
                if (const NinePatchData *patch = tex ? tex->ninePatch() : nullptr)
                {
                    const int w = panel->drawnWidth(), h = panel->drawnHeight();
                    nine_patch::forEachPiece(*patch, w, h, [&](int piece, int x, int y) {
                        CanvasItem part = item;
                        part.kind = CanvasItemKind::Sprite;
                        part.texture = tex;
                        part.frame = piece;
                        axisBox(part, t.x - float(w / 2) + float(x), t.y - float(h / 2) + float(y),
                                float(patch->pieces[piece].width), float(patch->pieces[piece].height));
                        items_.push_back(part);
                    });
                }
            }
            else if (const Background2D *b = node.as<Background2D>())
            {
                if (const Texture *tex = b->texture())
                {
                    item.kind = CanvasItemKind::Background;
                    item.texture = tex;
                    axisBox(item, t.x, t.y, float(tex->width()), float(tex->height())); // rotation and scale ignored
                    have = true;
                }
            }
            else if (const TileMapLayer *l = node.as<TileMapLayer>())
            {
                if (const TileMapData *map = l->map())
                {
                    item.kind = CanvasItemKind::TileLayer;
                    item.map = map;
                    const int size = map->tileSet().tileSize();
                    axisBox(item, t.x, t.y, float(map->width() * size), float(map->height() * size));
                    have = true;
                }
            }
            else if (const Label *label = node.as<Label>())
            {
                const label_text::TextBox box = label->textBox();
                const Font *font = box.font ? box.font : Font::find(Font::DEFAULT_NAME);
                if (font && box.text && box.text[0])
                {
                    // One item per line, broken where the engine breaks them (markup left out, so a
                    // RichTextLabel's lines show in its own colour).
                    text_lines::TextLines lines;
                    text_lines::layOut(box.text, *font, box.wrapWidth, box.align, box.lineSpacing,
                                       text_lines::IGNORE_INKS, lines, box.name);
                    const WorldLabel2D *inWorld = node.as<WorldLabel2D>();
                    // A WorldLabel2D: about its position, turned and scaled with the node.
                    const int height = (lines.count - 1) * lines.lineHeight + font->lineHeight();
                    const int left = !inWorld || box.align == Align::Left ? 0
                                     : box.align == Align::Right          ? -box.wrapWidth
                                                                          : -box.wrapWidth / 2;
                    for (int l = 0; l < lines.count; l++)
                    {
                        CanvasItem line = item;
                        line.kind = CanvasItemKind::Label;
                        line.textLayer = !inWorld;
                        line.font = font;
                        line.text = shownText(box.text, lines.start[l], l + 1 < lines.count ? lines.start[l + 1] : lines.end);
                        line.ink = box.ink.value;
                        line.edge = box.edge.value;
                        if (line.text.empty())
                            continue;
                        const float x = float(left + lines.penX[l]), y = float(l * lines.lineHeight);
                        const float w = float(textWidth(*font, line.text.c_str())), h = float(font->lineHeight());
                        if (inWorld)
                        {
                            const float top = y - float(height / 2);
                            line.corners[0] = t.apply({x, top});
                            line.corners[1] = t.apply({x + w, top});
                            line.corners[2] = t.apply({x + w, top + h});
                            line.corners[3] = t.apply({x, top + h});
                        }
                        else
                            axisBox(line, float(box.x) + x, float(box.y) + y, w, h);
                        items_.push_back(line);
                    }
                }
            }
            else if (const Marker2D *m = node.as<Marker2D>())
            {
                item.kind = CanvasItemKind::Marker;
                item.extents = std::max(m->gizmoExtents, 2);
                const float e = float(item.extents);
                axisBox(item, t.x - e, t.y - e, 2 * e, 2 * e);
                have = true;
            }
            if (have)
                items_.push_back(item);
        }
    }
    for (Node &child : node.children())
        walk(child, z, order, textWidth);
}

bool quadContains(const CanvasPoint (&q)[4], CanvasPoint p)
{
    // Inside a convex quad: on the same side of all four edges.
    int sign = 0;
    for (int i = 0; i < 4; i++)
    {
        const CanvasPoint a = q[i], b = q[(i + 1) % 4];
        const float cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        const int s = cross > 0 ? 1 : cross < 0 ? -1 : 0;
        if (s == 0)
            continue;
        if (sign == 0)
            sign = s;
        else if (s != sign)
            return false;
    }
    return true;
}

Node *CanvasItems::pick(CanvasPoint world) const
{
    for (auto it = items_.rbegin(); it != items_.rend(); ++it)
        if (it->pickable() && quadContains(it->corners, world))
            return it->node;
    return nullptr;
}

std::vector<Node *> CanvasItems::pickAll(CanvasPoint world) const
{
    std::vector<Node *> out;
    for (auto it = items_.rbegin(); it != items_.rend(); ++it)
        if (it->pickable() && quadContains(it->corners, world))
            out.push_back(it->node);
    return out;
}

bool CanvasItems::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    bool any = false;
    for (const CanvasItem &item : items_)
    {
        if (!isAncestorOrSelf(node, item.node))
            continue;
        for (const CanvasPoint &c : item.corners)
        {
            if (!any)
            {
                min = max = c;
                any = true;
            }
            min = {std::min(min.x, c.x), std::min(min.y, c.y)};
            max = {std::max(max.x, c.x), std::max(max.y, c.y)};
        }
    }
    return any;
}
