#include "duality/pc_tools/collision_shape_overlay.h"

#include "duality/app.h"
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/platform/platform.h"

#include <algorithm>
#include <cstdlib>

namespace {

constexpr int SCREEN_W = DisplayEmulator::WIDTH, SCREEN_H = DisplayEmulator::HEIGHT;

void drawShapesOf(const SceneTree &tree, uint32_t *screens[2])
{
    constexpr uint32_t CLEAR_COLOUR = 0xFF40E070u, OVERLAP_COLOUR = 0xFFFFE040u, TILE_COLOUR = 0xFF40C0FFu,
                       AREA_TILE_COLOUR = 0xFFFF60C0u;
    const PhysicsServer &world = tree.physics();
    const ScreenLayout layout = tree.layoutFor(platform::screenLayout()); // a Single scene's world is its own
    for (int s = 0; s < 2; s++)
    {
        if (!includes(tree.drawnScreens(), Engine(s)))
            continue;
        // The screen's view: its camera's, or the fixed layout's.
        const Camera2D *camera = tree.cameraFor(Engine(s));
        const Vector2 origin = camera ? camera->viewOrigin(Engine(s), layout) : Vector2{0, layout.worldTop[s]};
        const int left = origin.x.roundToInt(), top = origin.y.roundToInt();
        uint32_t colour = CLEAR_COLOUR;
        auto plot = [&](int x, int y) {
            x -= left;
            y -= top;
            if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H)
                screens[s][y * SCREEN_W + x] = colour;
        };
        auto circle = [&](int cx, int cy, int r) {
            // Midpoint circle: one octant computed, mirrored eight ways.
            int x = r, y = 0, err = 1 - r;
            while (x >= y)
            {
                for (int sx : {-1, 1})
                    for (int sy : {-1, 1})
                    {
                        plot(cx + sx * x, cy + sy * y);
                        plot(cx + sx * y, cy + sy * x);
                    }
                y++;
                err += err < 0 ? 2 * y + 1 : 2 * (y - --x) + 1;
            }
        };
        auto line = [&](Vector2 a, Vector2 b) {
            const int x0 = a.x.roundToInt(), y0 = a.y.roundToInt(), x1 = b.x.roundToInt(), y1 = b.y.roundToInt();
            const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
            for (int k = 0; k <= steps; k++)
                plot(x0 + (steps ? (x1 - x0) * k / steps : 0), y0 + (steps ? (y1 - y0) * k / steps : 0));
        };
        // A convex outline grown by a radius: its edges (pushed out by the radius
        // for capsules: drawn as the edges and a circle at each point).
        auto outline = [&](const Vector2 *points, int count, fx12 radius) {
            if (count == 1)
                return circle(points[0].x.roundToInt(), points[0].y.roundToInt(), radius.roundToInt());
            for (int i = 0; i < count; i++)
                line(points[i], points[(i + 1) % count]);
            if (radius > 0)
                for (int i = 0; i < count; i++)
                    circle(points[i].x.roundToInt(), points[i].y.roundToInt(), radius.roundToInt());
        };

        for (const CollisionObject2D *o = world.first(); o; o = o->nextInWorld())
        {
            const CollisionObject2D::WorldShape &w = o->worldShape();
            colour = world.isOverlapping(*o) ? OVERLAP_COLOUR : CLEAR_COLOUR;
            const int cx = w.centre.x.raw() >> 12, cy = w.centre.y.raw() >> 12;
            if (o->shape == CollisionShape::WorldBoundary)
            {
                // The line across the screens, and a short tick along its normal.
                const fx12 nx = w.up.x, ny = w.up.y;
                for (int k = -600; k <= 600; k++)
                    plot(cx + (fx12(k) * -ny).roundToInt(), cy + (fx12(k) * nx).roundToInt());
                for (int k = 1; k <= 8; k++)
                    plot(cx + (fx12(k) * nx).roundToInt(), cy + (fx12(k) * ny).roundToInt());
                continue;
            }
            Vector2 points[MAX_POLYGON_POINTS];
            fx12 radius;
            const int n = CollisionObject2D::outline(w, o->shape, points, radius);
            if (o->shape == CollisionShape::Rect && !w.pointCount)
                for (Vector2 &p : points) // edges on the last pixel inside, as before
                    p = {p.x > w.centre.x ? p.x - 1 : p.x, p.y > w.centre.y ? p.y - 1 : p.y};
            outline(points, n, radius);
        }

        // Tile collision shapes in view; those marked `area` in their own colour.
        for (int i = 0; i < world.tileLayerCount(); i++)
            world.forEachTileShape(*world.tileLayer(i), origin, Vector2{SCREEN_W, SCREEN_H},
                                   [&](const Vector2 *points, int count, fx12 radius, bool area) {
                                       colour = area ? AREA_TILE_COLOUR : TILE_COLOUR;
                                       outline(points, count, radius);
                                   });
    }
}

} // namespace

void drawCollisionShapes(uint32_t *screens[2])
{
    for (int i = 0; i < ENGINE_COUNT; i++) // each tree its own world
        drawShapesOf(app::stage().tree(Engine(i)), screens);
}
