// Tests for the canvas's view maths and snapping (editor/canvas/view_2d/canvas_view.h).

#include "editor/canvas/view_2d/canvas_view.h"
#include "tests/check.h"

#include <cmath>

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

} // namespace

TEST(canvas_view_maps_world_to_screen_and_back)
{
    CanvasView v;
    const CanvasPoint origin{100, 50};
    const CanvasPoint s = v.toScreen({10, 20}, origin);
    CHECK(near(s.x, 100 + 10 * v.zoom()) && near(s.y, 50 + 20 * v.zoom()));
    const CanvasPoint w = v.toWorld(s, origin);
    CHECK(near(w.x, 10) && near(w.y, 20));
    v.pan(20, 0); // dragging the view right shows what was to the left
    CHECK(near(v.toWorld(origin, origin).x, -20 / v.zoom()));
}

TEST(canvas_view_zooms_toward_the_cursor)
{
    CanvasView v;
    const CanvasPoint origin{0, 0}, cursor{300, 200};
    const CanvasPoint before = v.toWorld(cursor, origin);
    v.zoomAt(cursor, origin, 1.25f);
    const CanvasPoint after = v.toWorld(cursor, origin);
    CHECK(near(before.x, after.x) && near(before.y, after.y)); // the point under the cursor stays
    for (int i = 0; i < 100; i++)
        v.zoomAt(cursor, origin, 2.0f);
    CHECK(v.zoom() == CanvasView::MAX_ZOOM);
}

TEST(canvas_view_frames_at_a_power_of_two)
{
    CanvasView v;
    v.frame(0, 0, 256, 448, 1000, 1000); // fits at 2.23: framed at 2
    CHECK(v.zoom() == 2.0f && v.framed);
    const CanvasPoint centre = v.toWorld({500, 500}, {0, 0});
    CHECK(near(centre.x, 128) && near(centre.y, 224));
}

TEST(canvas_snapping)
{
    CHECK(canvas_snap::toPixel(3.5f) == 4 && canvas_snap::toPixel(-3.4f) == -3);
    CHECK(canvas_snap::toGrid(13, 8) == 16 && canvas_snap::toGrid(11, 8) == 8 && canvas_snap::toGrid(-5, 8) == -8);
    CHECK(canvas_snap::toGrid(13.4f, 1) == 13);
    CHECK(canvas_snap::angleStep(22, 15) == 15 && canvas_snap::angleStep(23, 15) == 30);
    CHECK(canvas_snap::normaliseDegrees(270) == -90 && canvas_snap::normaliseDegrees(-180) == 180);
    CHECK(canvas_snap::scaleValue(1.2497559f) == 1.25 && canvas_snap::scaleValue(-0.5f) == -0.5);
}
