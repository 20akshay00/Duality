// Tests for E4: PhysicsServer's bodiesInCircle, bodiesInBox, bodiesAtPoint and their area forms.

#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

// Around (100, 100): a circle, a rectangle, a turned rectangle, a capsule, a floor, and an area on layer 2.
struct World
{
    Node2D root;
    StaticBody2D circle, rect, turned, capsule, floor;
    Area2D area;
    SceneTree tree;
    PhysicsBody2D *bodies[8] = {};
    Area2D *areas[8] = {};
    World()
    {
        circle.position = {100, 100};
        circle.radius = 10;
        rect.position = {150, 100};
        rect.shape = CollisionShape::Rect;
        rect.halfSize = {10, 5};
        turned.position = {100, 150};
        turned.shape = CollisionShape::Rect;
        turned.halfSize = {20, 2};
        turned.rotation = 8192;
        capsule.position = {50, 100};
        capsule.shape = CollisionShape::Capsule;
        capsule.radius = 4;
        capsule.height = 40;
        floor.position = {0, 300};
        floor.shape = CollisionShape::WorldBoundary;
        area.position = {104, 100};
        area.radius = 10;
        area.layer = 2;
        for (Node2D *n : {static_cast<Node2D *>(&circle), static_cast<Node2D *>(&rect), static_cast<Node2D *>(&turned),
                          static_cast<Node2D *>(&capsule), static_cast<Node2D *>(&floor), static_cast<Node2D *>(&area)})
            root.addChild(*n);
        tree.setRoot(root);
        tree.propagate();
        tree.physics().update();
    }
    ~World() { tree.unload(); }
    int at(Vector2 p, int mask = 1) { return tree.physics().bodiesAtPoint(p, mask, bodies, 8); }
};

} // namespace

TEST(bodies_in_a_circle)
{
    World w;
    const PhysicsServer &p = w.tree.physics();
    CHECK(p.bodiesInCircle({100, 100}, 5, 1, w.bodies, 8) == 1 && w.bodies[0] == &w.circle);
    // The rectangle's edge is at x = 140: touching it doesn't count, a pixel more does.
    CHECK(p.bodiesInCircle({100, 100}, 40, 1, w.bodies, 8) == 2); // the circle and the turned rectangle (y 130)
    CHECK(p.bodiesInCircle({100, 100}, 41, 1, w.bodies, 8) == 3);
    // In the order they entered the scene, whatever their distance.
    CHECK(p.bodiesInCircle({100, 100}, 60, 1, w.bodies, 8) == 4);
    CHECK(w.bodies[0] == &w.circle && w.bodies[1] == &w.rect && w.bodies[2] == &w.turned && w.bodies[3] == &w.capsule);
    // More than fit: all counted, the rest left alone.
    w.bodies[1] = nullptr;
    CHECK(p.bodiesInCircle({100, 100}, 60, 1, w.bodies, 1) == 4 && w.bodies[0] == &w.circle && !w.bodies[1]);
    CHECK(p.bodiesInCircle({100, 100}, 60, 1, nullptr, 0) == 4);
    CHECK(p.bodiesInCircle({100, 100}, 0, 1, w.bodies, 8) == 0);
    CHECK(p.bodiesInCircle({500, 295}, 6, 1, w.bodies, 8) == 1 && w.bodies[0] == &w.floor);
    // Areas and layers.
    CHECK(p.bodiesInCircle({100, 100}, 60, 2, w.bodies, 8) == 0);
    CHECK(p.areasInCircle({100, 100}, 60, 1, w.areas, 8) == 0);
    CHECK(p.areasInCircle({100, 100}, 60, 2, w.areas, 8) == 1 && w.areas[0] == &w.area);
}

TEST(bodies_in_a_box)
{
    World w;
    const PhysicsServer &p = w.tree.physics();
    CHECK(p.bodiesInBox({120, 100}, {20, 2}, 1, w.bodies, 8) == 1);
    CHECK(p.bodiesInBox({120, 100}, {21, 2}, 1, w.bodies, 8) == 2);
    // A circle's corner: the box reaches its bounds but not the circle.
    CHECK(p.bodiesInBox({109, 109}, {1, 1}, 1, w.bodies, 8) == 0);
    CHECK(p.bodiesInBox({100, 120}, {4, 11}, 1, w.bodies, 8) == 2);
    CHECK(p.bodiesInBox({100, 100}, {0, 50}, 1, w.bodies, 8) == 0);
    CHECK(p.areasInBox({110, 100}, {1, 1}, 2, w.areas, 8) == 1);
}

TEST(bodies_at_a_point)
{
    World w;
    CHECK(w.at({109, 100}) == 1 && w.bodies[0] == &w.circle);
    CHECK(w.at({108, 108}) == 0); // in its bounds, outside the circle
    CHECK(w.at({159, 104}) == 1 && w.bodies[0] == &w.rect);
    CHECK(w.at({160, 100}) == 0); // on its edge
    CHECK(w.at({100, 169}) == 1 && w.bodies[0] == &w.turned);
    CHECK(w.at({110, 150}) == 0);
    CHECK(w.at({50, 119}) == 1 && w.bodies[0] == &w.capsule);
    CHECK(w.at({53, 119}) == 0); // beside its round end
    CHECK(w.at({7, 301}) == 1 && w.bodies[0] == &w.floor);
    CHECK(w.tree.physics().areasAtPoint({112, 100}, 2, w.areas, 8) == 1);
}

TEST(queries_see_positions_as_of_the_last_pass)
{
    World w;
    w.circle.position = {300, 100};
    CHECK(w.at({100, 100}) == 1 && w.at({300, 100}) == 0);
    w.tree.propagate();
    w.tree.physics().update();
    CHECK(w.at({100, 100}) == 0 && w.at({300, 100}) == 1);
    // A character moved by moveAndCollide is found where it is now.
    CharacterBody2D character;
    character.position = {400, 100};
    w.tree.root()->addChild(character);
    character.moveAndCollide({0, -60});
    CHECK(w.at({400, 40}) == 1 && w.at({400, 100}) == 0);
    // A static body only after the pass: those standing on it are carried from where it was.
    w.circle.moveAndCollide({0, -60});
    CHECK(w.at({300, 40}) == 0 && w.at({300, 100}) == 1);
    w.tree.propagate();
    w.tree.physics().update();
    CHECK(w.at({300, 40}) == 1 && w.at({300, 100}) == 0);
    character.removeFromParent();
}
