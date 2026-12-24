// Tests for the editor's free 3D view (editor/canvas/view_3d/view_3d_renderer.h): the DS's 3D engines at
// another size (GeometryEngine::setScreenSize, RenderingEngine::setSize), pixels traced back to the
// meshes that drew them, outlines, and drawing again only when something changed.

#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/3d/mesh.h"
#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cmath>
#include <vector>

namespace {

const std::vector<uint8_t> TEXTURES(512 * 1024);
const std::vector<uint16_t> PALETTES(96 * 1024 / 2);

// A box at the origin and one to its right, seen from the front.
struct Boxes
{
    Node root;
    MeshInstance3D left, right;
    SceneTree tree;
    OrbitCamera camera;

    Boxes()
    {
        left.mesh = right.mesh = Mesh::find("BoxMesh");
        left.position = {-1, 0, 0};
        right.position = {1, 0, 0};
        root.addChild(left);
        root.addChild(right);
        tree.setRoot(root);
        tree.propagate();
        camera.setView(OrbitView::Front);
        camera.distance = 5;
    }
    bool render(View3DRenderer &view, int width, int height, const std::vector<const Node *> &outlined = {},
                const std::vector<ViewLine> &lines = {})
    {
        return view.render(root, camera.viewPoint(width, height), width, height, TEXTURES.data(), PALETTES.data(),
                           outlined, 0xFFFF8000u, lines);
    }
    // Where a world point lands in a view of that size.
    void at(Vec3f p, int width, int height, int &x, int &y) const
    {
        float fx, fy;
        camera.project(p, float(width), float(height), fx, fy);
        x = int(fx);
        y = int(fy);
    }
};

int drawnPixels(const View3DRenderer &v)
{
    int n = 0;
    for (int i = 0; i < v.width() * v.height(); i++)
        n += (v.pixels()[i] >> 24) != 0;
    return n;
}

} // namespace

TEST(view_3d_renderer_traces_pixels_to_their_meshes)
{
    Boxes boxes;
    View3DRenderer view;
    CHECK(boxes.render(view, 400, 300));
    int x, y;
    boxes.at({-1, 0, 0}, 400, 300, x, y);
    CHECK(view.ownerAt(x, y) == &boxes.left);
    CHECK((view.pixels()[y * 400 + x] >> 24) == 0xFF);
    boxes.at({1, 0, 0}, 400, 300, x, y);
    CHECK(view.ownerAt(x, y) == &boxes.right);
    // Between and around them: nothing, and see-through (the editor's background shows).
    boxes.at({0, 0, 0}, 400, 300, x, y);
    CHECK(view.ownerAt(x, y) == nullptr);
    CHECK(view.ownerAt(2, 2) == nullptr && (view.pixels()[2 * 400 + 2] >> 24) == 0);
    CHECK(view.ownerAt(-1, 0) == nullptr && view.ownerAt(400, 0) == nullptr);
}

TEST(view_3d_renderer_draws_the_same_picture_larger)
{
    // At twice the size each way, the boxes cover four times the pixels (the DS's rules, finer).
    Boxes boxes;
    View3DRenderer small, large;
    boxes.render(small, 256, 192);
    boxes.render(large, 512, 384);
    const int s = drawnPixels(small), l = drawnPixels(large);
    CHECK(s > 1000);
    CHECK(l > s * 4 * 95 / 100 && l < s * 4 * 105 / 100);
}

TEST(view_3d_renderer_draws_again_only_after_a_change)
{
    Boxes boxes;
    View3DRenderer view;
    CHECK(boxes.render(view, 320, 240));
    CHECK(!boxes.render(view, 320, 240)); // nothing changed
    CHECK(boxes.render(view, 330, 240));  // the size
    boxes.camera.orbit(10, 0);
    CHECK(boxes.render(view, 330, 240)); // the view
    boxes.left.position = {-1, 1, 0};
    boxes.tree.propagate();
    CHECK(boxes.render(view, 330, 240)); // a node
    CHECK(boxes.render(view, 330, 240, {&boxes.left})); // the outline
    CHECK(!boxes.render(view, 330, 240, {&boxes.left}));
}

TEST(view_3d_renderer_outlines_the_selection)
{
    Boxes boxes;
    View3DRenderer view;
    boxes.render(view, 400, 300, {&boxes.right});
    int x, y;
    boxes.at({1, 0, 0}, 400, 300, x, y);
    CHECK(view.pixels()[y * 400 + x] != 0xFFFF8000u); // inside: as drawn
    // Walking right from the centre, the last pixel of the box is the outline.
    int last = x;
    while (last + 1 < 400 && view.ownerAt(last + 1, y) == &boxes.right)
        last++;
    CHECK(view.pixels()[y * 400 + last] == 0xFFFF8000u);
    // The other box has none.
    boxes.at({-1, 0, 0}, 400, 300, x, y);
    int first = x;
    while (first > 0 && view.ownerAt(first - 1, y) == &boxes.left)
        first--;
    CHECK(view.pixels()[y * 400 + first] != 0xFFFF8000u);
}

TEST(view_3d_renderer_draws_lines_behind_what_is_nearer)
{
    // A line across the view through the left box's centre: hidden where it passes behind the box,
    // drawn in front of it and over empty space.
    Boxes boxes;
    View3DRenderer view;
    auto across = [&](float z) {
        ViewLine l;
        boxes.camera.projectLine({-3, 0, z}, {3, 0, z}, 400, 300, l.x0, l.y0, l.x1, l.y1, &l.depth0, &l.depth1);
        l.rgb = 0x00FF00;
        return l;
    };
    int x, y;
    boxes.at({-1, 0, 0}, 400, 300, x, y);
    const float boxDepth = view.depthAt(x, y); // nothing drawn yet
    CHECK(std::isinf(boxDepth));
    boxes.render(view, 400, 300, {}, {across(-2)}); // behind the boxes
    CHECK(view.depthAt(x, y) > 4 && view.depthAt(x, y) < 5); // the box's front face, 5 - 0.5 m away
    CHECK((view.pixels()[y * 400 + x] & 0xFFFFFF) != 0x00FF00);
    int ex, ey;
    boxes.at({0, 0, -2}, 400, 300, ex, ey); // between the boxes: the line shows
    CHECK(((view.pixels()[ey * 400 + ex] >> 8) & 0xFF) > 0x80 || ((view.pixels()[(ey + 1) * 400 + ex] >> 8) & 0xFF) > 0x80);
    boxes.render(view, 400, 300, {}, {across(1)}); // in front of them
    boxes.at({-1, 0, 1}, 400, 300, x, y);
    CHECK(((view.pixels()[y * 400 + x] >> 8) & 0xFF) > 0x80 || ((view.pixels()[(y + 1) * 400 + x] >> 8) & 0xFF) > 0x80);
}

TEST(view_3d_renderer_draws_lines_on_surfaces_and_faint_behind_them)
{
    // A line on the left box's front face (z = 0.5) is hidden like the grid on a floor, unless it is
    // `onSurfaces`; a line behind the box shows at its `behindAlpha`.
    Boxes boxes;
    View3DRenderer view;
    auto across = [&](float z) {
        ViewLine l;
        boxes.camera.projectLine({-2, 0, z}, {0, 0, z}, 400, 300, l.x0, l.y0, l.x1, l.y1, &l.depth0, &l.depth1);
        l.rgb = 0x00FF00;
        return l;
    };
    int x, y;
    boxes.at({-1, 0, 0.5f}, 400, 300, x, y);
    auto green = [&] { // how much greener than red the rows around the line are (it may straddle two)
        int most = -255;
        for (int row = y - 1; row <= y + 1; row++)
        {
            const uint32_t p = view.pixels()[row * 400 + x];
            most = std::max(most, int((p >> 8) & 0xFF) - int((p >> 16) & 0xFF));
        }
        return most;
    };
    boxes.render(view, 400, 300);
    const int none = green();
    boxes.render(view, 400, 300, {}, {across(0.5f)});
    CHECK(green() == none);
    ViewLine on = across(0.5f);
    on.onSurfaces = true;
    boxes.render(view, 400, 300, {}, {on});
    const int onSurface = green();
    CHECK(onSurface > none + 0x60);
    ViewLine behind = across(-1);
    behind.behindAlpha = 0.25f;
    boxes.render(view, 400, 300, {}, {behind});
    CHECK(green() > none + 0x08 && green() < onSurface / 2);
}

TEST(view_3d_renderer_draws_the_same_picture_on_any_number_of_threads)
{
    // Bands of rows on several threads: every pixel exactly as one thread draws it, with the passes
    // that look at neighbouring rows (edge marking, antialiasing) and fog on.
    Boxes boxes;
    ScreenEnvironment environment;
    environment.edgeMarking = true;
    environment.antialiasing = true;
    environment.fogEnabled = true;
    environment.fogDepthBegin = 3;
    environment.fogDepthEnd = 8;
    boxes.root.addChild(environment);
    boxes.tree.propagate();
    boxes.camera.orbit(30, 10);
    View3DRenderer one, many;
    one.setThreads(1);
    many.setThreads(7); // 12 bands of uneven heights, taken by the threads in turn
    boxes.render(one, 301, 203, {&boxes.left});
    boxes.render(many, 301, 203, {&boxes.left});
    int different = 0, drawn = 0;
    for (int i = 0; i < 301 * 203; i++)
    {
        different += one.pixels()[i] != many.pixels()[i];
        drawn += (one.pixels()[i] >> 24) != 0;
    }
    CHECK(drawn > 2000);
    CHECK(different == 0);
}
