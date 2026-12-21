// View3DRenderer: the editor's free 3D view drawn by the PC's models of the DS 3D engines (3D-12,
// docs/learning/3d.html section 5k), at the view's size instead of 256 x 192. The scene's 3D nodes go into a
// list of the editor's own (renderer_3d::build from a ViewPoint, not the scene's camera); the
// geometry engine and the rendering engine run it with GeometryEngine::setScreenSize /
// RenderingEngine::setSize, so what shows is the DS's look (its lighting, texture formats,
// translucency, fog, toon, edge marking), only sharper.
//
// What differs from the DS picture, on purpose:
//   - the clear colour is transparent and the rear plane bitmap is off: the editor's grid and
//     background show behind the scene;
//   - sprites drawn as quads (3D-8) are left out: they belong to the screen, not the world.
//
// Each pixel knows the node whose mesh drew it (ThreeDPixel::source, a call of the list, and the
// call's owner from renderer_3d::CallOwners): clicks pick what is seen, and the selection's meshes
// get an outline. The picture is drawn again only when the list, the size or the outlined nodes
// changed. Plain C++ (no SDL, no ImGui): tested in tests/editor/canvas/.

#pragma once

#include "duality/nodes/servers/renderer_3d.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/pc/ds_display/rendering_engine.h"

#include <cstdint>
#include <memory>
#include <vector>

class Node;

// A line of the editor's own (the grid, the axes) drawn into the picture behind what is nearer:
// its ends in view pixels, their distances in front of the eye (metres), a colour (0xRRGGBB) and
// an opacity at each end (0..1). Where something nearer hides it, it is drawn at `behindAlpha` of
// that (0: not at all); `onSurfaces` counts a line lying on a surface as in front of it (a
// collision mesh's edges on the floor it was made from), where the grid's is hidden.
struct ViewLine
{
    float x0 = 0, y0 = 0, depth0 = 0, x1 = 0, y1 = 0, depth1 = 0;
    uint32_t rgb = 0;
    float alpha0 = 1, alpha1 = 1;
    float behindAlpha = 0;
    bool onSurfaces = false;
    bool operator==(const ViewLine &) const = default;
};

class View3DRenderer
{
public:
    View3DRenderer();

    // Draws `root`'s 3D from `view` at `width` x `height` pixels, with the given 3D texture memory
    // (512 KB) and texture palettes (96 KB), then `lines` where nothing nearer was drawn (tested
    // against the depth buffer, antialiased). Meshes of `outlined` nodes get a `outlineColour`
    // (0xAARRGGBB) outline. True if the picture changed.
    bool render(const Node &root, const renderer_3d::ViewPoint &view, int width, int height,
                const uint8_t *textureMemory, const uint16_t *texturePalettes,
                const std::vector<const Node *> &outlined, uint32_t outlineColour,
                const std::vector<ViewLine> &lines = {});

    int width() const { return width_; }
    int height() const { return height_; }
    // 0xAARRGGBB, row by row; alpha 0 where nothing was drawn.
    const uint32_t *pixels() const { return pixels_.data(); }
    // The node whose mesh drew pixel (x, y), nullptr for none.
    const Node *ownerAt(int x, int y) const;
    // The polygons drawn last time (the view's counts, not the DS frame's).
    int polygons() const { return polygons_; }

    // The distance in front of the eye of what was drawn at (x, y), metres; infinite where nothing was.
    float depthAt(int x, int y) const;
    // Threads drawing the picture (bands of rows; the picture is the same with any number). Default:
    // the processor's.
    void setThreads(int threads);

private:
    // Rows [rowFirst, rowEnd) only: each thread draws every line into its own band.
    void drawLine(const ViewLine &line, int rowFirst, int rowEnd);
    void plotLine(int x, int y, int64_t depth, int64_t tolerance, const ViewLine &line, int alpha, int rowFirst,
                  int rowEnd);
    float bufferDepth(float distance) const;

    renderer_3d::ViewPoint view_;
    bool wBuffer_ = false;
    std::vector<uint32_t> words_;
    std::vector<GeometryCall> calls_;
    std::unique_ptr<GeometryList> list_;
    std::vector<const Node *> owners_;
    int threads_ = 1;
    GeometryEngine geometry_;
    RenderingEngine rendering_;

    int width_ = 0, height_ = 0;
    std::vector<uint32_t> pixels_;
    int polygons_ = 0;
    // What the last picture was drawn from: redrawn when any differs.
    std::vector<uint32_t> lastWords_;
    std::vector<const uint32_t *> lastCalls_;
    std::vector<const Node *> lastOutlined_;
    std::vector<ViewLine> lastLines_;
    ThreeDState lastState_;
    bool drawn_ = false;
};
