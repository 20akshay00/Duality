#include "editor/canvas/view_3d/navigation_region_tool.h"

#include "duality/asset_pipeline/navigation/navigation_overrides.h"
#include "duality/core/navigation/navigation_queue.h"
#include "editor/widgets/editor_metrics.h"

#include "imgui.h"

#include <cstdio>

namespace {

constexpr uint32_t BOTH_RGB = 0x40e070, WALK_RGB = 0xe0c040, FLY_RGB = 0x4080f0, NEITHER_RGB = 0xe04040;
constexpr uint32_t PATH_RGB = 0xffffff, STROKE_RGB = 0xff60ff;
constexpr float LIFT = 0.02f;  // metres above the floor, so the squares aren't lost in it
constexpr float INSET = 0.15f; // of a cell, on each side of its square

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
Vec3f toVec(Vector3 v) { return {toFloat(v.x), toFloat(v.y), toFloat(v.z)}; }
Vector3 toVector(Vec3f v) { return {fx12::fromRaw(int32_t(v.x * 4096)), fx12::fromRaw(int32_t(v.y * 4096)), fx12::fromRaw(int32_t(v.z * 4096))}; }

uint32_t colourOf(uint8_t flags)
{
    const bool walk = flags & nav_cell::WALKABLE, fly = flags & nav_cell::FLYABLE;
    return walk && fly ? BOTH_RGB : walk ? WALK_RGB : fly ? FLY_RGB : NEITHER_RGB;
}

struct LineOut
{
    const OrbitCamera &camera;
    float width, height;
    std::vector<ViewLine> &out;

    void add(Vec3f a, Vec3f b, uint32_t rgb, float alpha) const
    {
        ViewLine l;
        if (!camera.projectLine(a, b, width, height, l.x0, l.y0, l.x1, l.y1, &l.depth0, &l.depth1))
            return;
        l.rgb = rgb;
        l.alpha0 = l.alpha1 = alpha;
        l.behindAlpha = 0.15f;
        l.onSurfaces = true;
        out.push_back(l);
    }
};

const char *const BRUSH_NAMES[] = {"none", "walk", "fly", "both"};

} // namespace

void NavigationRegionTool::forget(const NavigationRegion3D &region)
{
    if (for_ == &region)
        return;
    for_ = &region;
    ends_[0] = ends_[1] = -1;
    endsPlaced_ = 0;
    path_.clear();
    noPath_ = false;
    painting_ = false;
}

void NavigationRegionTool::addLines(NavigationRegion3D &region, const OrbitCamera &camera, float width, float height,
                                    std::vector<ViewLine> &out)
{
    forget(region);
    if (!region.hasGrid())
        return;
    const LineOut lines{camera, width, height, out};
    const NavigationHeightGrid &g = region.grid(NavigationMode3D::Walk);
    const Vec3f o = toVec(region.origin());
    const float cell = toFloat(region.cellSize), in = cell * INSET;
    for (int z = 0; z < g.height(); ++z)
        for (int x = 0; x < g.width(); ++x)
        {
            const int n = g.node(x, z);
            const uint8_t f = g.flags(n);
            const float y = toFloat(region.floorY(n)) + LIFT;
            const float x0 = o.x + cell * float(x) + in, x1 = o.x + cell * float(x + 1) - in;
            const float z0 = o.z + cell * float(z) + in, z1 = o.z + cell * float(z + 1) - in;
            const uint32_t rgb = colourOf(f);
            const float alpha = (f & nav_cell::BAKED) ? 0.8f : 0.35f;
            lines.add({x0, y, z0}, {x1, y, z0}, rgb, alpha);
            lines.add({x1, y, z0}, {x1, y, z1}, rgb, alpha);
            lines.add({x1, y, z1}, {x0, y, z1}, rgb, alpha);
            lines.add({x0, y, z1}, {x0, y, z0}, rgb, alpha);
            if (painting_ && touched_[size_t(z * g.width() + x)]) // painted in this stroke: a cross
            {
                lines.add({x0, y, z0}, {x1, y, z1}, STROKE_RGB, 1);
                lines.add({x1, y, z0}, {x0, y, z1}, STROKE_RGB, 1);
            }
        }
    // The preview path, a little above the cells, through the start and the pulled points.
    if (!path_.empty())
    {
        auto at = [&](int node) {
            Vec3f p = toVec(region.cellCentre(node, mode_));
            p.y += 0.1f;
            return p;
        };
        for (size_t i = 1; i < path_.size(); ++i)
            lines.add(at(path_[i - 1]), at(path_[i]), PATH_RGB, 1);
    }
    for (int e = 0; e < 2; ++e)
        if (ends_[e] >= 0)
        {
            Vec3f p = toVec(region.cellCentre(ends_[e], mode_));
            lines.add(p, {p.x, p.y + 1.0f, p.z}, e == 0 ? BOTH_RGB : NEITHER_RGB, 1); // a post: start green, goal red
        }
}

void NavigationRegionTool::findPath(NavigationRegion3D &region, int start, int goal)
{
    path_.clear();
    noPath_ = false;
    if (!region.hasGrid())
        return;
    const NavigationHeightGrid &g = region.grid(mode_);
    if (int(nodes_.size()) < g.nodeCount())
    {
        nodes_.resize(size_t(g.nodeCount()));
        open_.resize(size_t(g.nodeCount()));
        memory_ = std::make_unique<SearchMemory>(nodes_.data(), open_.data(), g.nodeCount());
    }
    NavigationQueue<NavigationHeightGrid> queue(g, *memory_);
    NavigationRequest r;
    queue.submit(r, start, goal);
    while (!queue.idle())
        queue.process(1 << 20);
    expansions_ = r.expansions;
    if (r.state != RequestState::Found)
    {
        noPath_ = true;
        return;
    }
    path_.push_back(start);
    for (int i = 0; i < r.points.count; ++i)
        path_.push_back(r.points.nodes[i]);
}

void NavigationRegionTool::paint(NavigationRegion3D &region, Vec3f at)
{
    const NavigationHeightGrid &g = region.grid(NavigationMode3D::Walk);
    const int centre = region.cellAt(toVector(at));
    const int cx = g.nodeX(centre), cz = g.nodeY(centre), r = brushSize_ / 2;
    for (int z = cz - r; z <= cz + r; ++z)
        for (int x = cx - r; x <= cx + r; ++x)
            if (g.inside(x, z))
            {
                const size_t i = size_t(z * g.width() + x);
                stroke_[i] = brush_;
                touched_[i] = true;
            }
}

bool NavigationRegionTool::handleMouse(NavigationRegion3D &region, bool hovered, bool editable,
                                       const std::function<Vec3f(CanvasPoint)> &pointAt, OrderedJson &changes,
                                       std::string &label)
{
    forget(region);
    if (!region.hasGrid())
        return false;
    const ImGuiIO &io = ImGui::GetIO();
    const CanvasPoint mouse{io.MousePos.x, io.MousePos.y};
    const NavigationHeightGrid &g = region.grid(NavigationMode3D::Walk);

    if (painting_)
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            paint(region, pointAt(mouse));
            return true;
        }
        painting_ = false; // released: the stroke becomes the region's overrides, one step
        const std::string text = formatOverrides(cellsToOverrides(stroke_, g.width(), g.height()));
        if (text != (region.overrides ? region.overrides : ""))
        {
            changes = OrderedJson::object();
            changes["overrides"] = text;
            label = "Paint navigation cells";
        }
        return true;
    }
    const bool paints = paintOn_ && editable;
    if (!hovered || !ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        return paints && hovered; // painting: the view doesn't pick under the mouse either
    if (paints && !io.KeyCtrl)
    {
        std::vector<NavigationOverride> overrides;
        std::string error;
        if (!parseOverrides(region.overrides, overrides, error))
            overrides.clear(); // unreadable text: the bake reported it; painting starts afresh
        stroke_ = overridesToCells(overrides, g.width(), g.height());
        touched_.assign(stroke_.size(), false);
        painting_ = true;
        paint(region, pointAt(mouse));
        return true;
    }
    if (io.KeyCtrl)
    {
        ends_[endsPlaced_ % 2] = region.cellAt(toVector(pointAt(mouse)));
        ++endsPlaced_;
        if (ends_[0] >= 0 && ends_[1] >= 0)
            findPath(region, ends_[0], ends_[1]);
        return true;
    }
    return false;
}

void NavigationRegionTool::drawBar(NavigationRegion3D &region, CanvasPoint at)
{
    forget(region);
    ImGui::SetCursorScreenPos({at.x, at.y});
    if (ImGui::Button("Bake##navBake"))
        region.useBake(nullptr); // looked up again: the editor's bakeMissing bakes the preview's bodies
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Bake the grid again from the scene's static bodies (after a model changed)");
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    const bool wasOn = paintOn_;
    if (wasOn)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button("Paint##navPaint"))
        paintOn_ = !paintOn_;
    if (wasOn)
        ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("On: drag over the cells to paint them with the brush (a click selects nothing); off: clicks select");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::SetNextItemWidth(editor_metrics::scaled(72));
    const char *shown = brush_ == NOT_FORCED ? "erase" : BRUSH_NAMES[brush_];
    if (ImGui::BeginCombo("##navBrush", shown))
    {
        for (int v = 3; v >= 0; --v)
            if (ImGui::Selectable(BRUSH_NAMES[v], brush_ == v))
                brush_ = v;
        if (ImGui::Selectable("erase", brush_ == NOT_FORCED))
            brush_ = NOT_FORCED;
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("What Paint forces the cells to: walk, fly, both or none; erase gives them back to the bake");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::SetNextItemWidth(editor_metrics::scaled(48));
    static const char *const SIZES[] = {"1", "3", "5"};
    const int sizeIndex = brushSize_ / 2;
    if (ImGui::BeginCombo("##navBrushSize", SIZES[sizeIndex]))
    {
        for (int i = 0; i < 3; ++i)
            if (ImGui::Selectable(SIZES[i], i == sizeIndex))
                brushSize_ = 2 * i + 1;
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The brush's size, in cells across");
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    if (ImGui::Button(mode_ == NavigationMode3D::Walk ? "Walk##navMode" : "Fly##navMode"))
    {
        mode_ = mode_ == NavigationMode3D::Walk ? NavigationMode3D::Fly : NavigationMode3D::Walk;
        if (ends_[0] >= 0 && ends_[1] >= 0)
            findPath(region, ends_[0], ends_[1]);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Ctrl+click places the path preview's start, then its goal: found as a walker or a flier");
    if (ends_[0] >= 0 && ends_[1] >= 0)
    {
        ImGui::SameLine(0, editor_metrics::inGroup());
        char text[64];
        if (noPath_)
            std::snprintf(text, sizeof text, "no path, %d expansions", expansions_);
        else
            std::snprintf(text, sizeof text, "%d points, %d expansions", int(path_.size()) - 1, expansions_);
        ImGui::TextUnformatted(text);
    }
}
