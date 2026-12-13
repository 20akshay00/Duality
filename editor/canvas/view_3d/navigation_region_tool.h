// NavigationRegionTool: the 3D view's tools for a selected NavigationRegion3D (G12b).
//
//   cells        each cell an inset square on its floor, coloured by its flags: green walk and fly,
//                yellow walk only, blue fly only, red neither (lines in the picture, so the level
//                hides them); a cell with no floor at the region's lowest one
//   bar          under the view menu: Bake (again, from the preview's bodies: after a model changed),
//                Paint (on: a drag paints, a click selects nothing) with the brush's value and size,
//                Walk or Fly for the path preview, its expansions
//   brush        with Paint on, a drag paints the brush's value on the cells under the mouse; on release
//                the region's `overrides` change in one undoable step (rectangles: navigation_overrides.h)
//   path         Ctrl+click places the preview's start, Ctrl+click again its goal (then they alternate);
//                the engine's own search and string pulling over the region's grid, drawn as a line
//
// The preview's region bakes itself when first asked (NavigationRegion3D::bakeMissing, set by the
// editor), and again whenever the preview reloads the scene. Nothing here is written to the scene but
// the brush's overrides.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h" // OrderedJson
#include "duality/core/navigation/navigation_height_grid.h"
#include "duality/core/navigation/search_memory.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "editor/canvas/view_2d/canvas_view.h" // CanvasPoint
#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class NavigationRegionTool
{
public:
    // The region's cells, the stroke being painted and the preview path, as lines for the renderer.
    void addLines(NavigationRegion3D &region, const OrbitCamera &camera, float width, float height,
                  std::vector<ViewLine> &out);
    // The brush (only when `editable`) and the preview's clicks (`hovered`: the mouse is over the canvas). `pointAt` gives the
    // world point drawn under a canvas point. True while the mouse is the tool's (the view doesn't
    // pick). A finished stroke fills `changes` and `label`.
    bool handleMouse(NavigationRegion3D &region, bool hovered, bool editable, const std::function<Vec3f(CanvasPoint)> &pointAt,
                     OrderedJson &changes, std::string &label);
    // The bar at `at`, drawn after the canvas's other items (it sits over the picture).
    void drawBar(NavigationRegion3D &region, CanvasPoint at);

    // The preview path's nodes from start to goal (empty: none placed, or no path), for the tests.
    const std::vector<int> &path() const { return path_; }
    // Finds the preview path between two cells (the tests call it; handleMouse() after each click).
    void findPath(NavigationRegion3D &region, int start, int goal);

private:
    void forget(const NavigationRegion3D &region); // another region: its points and stroke go
    void paint(NavigationRegion3D &region, Vec3f at);

    const NavigationRegion3D *for_ = nullptr;
    NavigationMode3D mode_ = NavigationMode3D::Walk;
    bool paintOn_ = false; // the bar's Paint toggle
    int brush_ = 3;     // the value painted: 0 none, 1 walk, 2 fly, 3 both, NOT_FORCED erase
    int brushSize_ = 1; // cells across
    bool painting_ = false;
    std::vector<int> stroke_; // during a stroke: every cell's forced value (overridesToCells)
    std::vector<bool> touched_;
    int ends_[2] = {-1, -1};
    int endsPlaced_ = 0;
    std::vector<int> path_;
    int expansions_ = 0;
    bool noPath_ = false;
    std::vector<SearchNode> nodes_;
    std::vector<OpenEntry> open_;
    std::unique_ptr<SearchMemory> memory_;
};
