#include "duality/asset_pipeline/navigation/navigation_baker.h"

#include "duality/asset_pipeline/navigation/navigation_overrides.h"
#include "duality/core/debug.h"
#include "duality/core/hash.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/core/navigation/navigation_height_grid.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/physics_server3d.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <list>

namespace {

constexpr fx12 RAY_ABOVE = 30;      // metres above the region a floor ray starts
constexpr fx12 RAY_LENGTH = 60;     // and how far down it looks (rays must be under 64 m)
constexpr fx12 PAST_SURFACE = 0.01; // how far below a passed-through surface the next ray starts
constexpr int MAX_SURFACES = 16;    // surfaces one floor ray passes through before giving up

bool counts(const CollisionObject3D &o, int mask) { return (o.layer & mask) && o.as<StaticBody3D>(); }

// Whether `shape` (a Sphere or Capsule) touches any static body on `mask`.
bool touchesBody(const PhysicsServer3D &physics, const CollisionObject3D::WorldShape &shape, CollisionShape3D kind,
                 int mask)
{
    for (const CollisionObject3D *o = physics.first(); o; o = o->nextInWorld())
        if (counts(*o, mask) && CollisionObject3D::test(shape, kind, o->worldShape(), o->shape))
            return true;
    return false;
}

CollisionObject3D::WorldShape sphereAt(Vector3 centre, fx12 radius)
{
    CollisionObject3D::WorldShape w{};
    w.centre = w.corners[0] = centre;
    w.radius = radius;
    w.cornerCount = 1;
    w.topology = &POINT_TOPOLOGY;
    return w;
}

// An upright capsule of `radius` from height `low` to `high` (its round ends included) at x, z.
CollisionObject3D::WorldShape capsuleBetween(fx12 x, fx12 z, fx12 low, fx12 high, fx12 radius)
{
    const fx12 bottom = low + radius, top = high - radius;
    if (top <= bottom) // too short for a capsule: a ball between the two
        return sphereAt({x, (low + high) / 2, z}, radius);
    CollisionObject3D::WorldShape w{};
    w.centre = {x, (bottom + top) / 2, z};
    w.radius = radius;
    w.halfAxis = {0, (top - bottom) / 2, 0};
    w.corners[0] = w.centre - w.halfAxis;
    w.corners[1] = w.centre + w.halfAxis;
    w.cornerCount = 2;
    w.topology = &SEGMENT_TOPOLOGY;
    return w;
}

// The first surface no steeper than the slope limit straight down through x, z from `top`, if any.
bool findFloor(const PhysicsServer3D &physics, fx12 x, fx12 z, fx12 top, fx12 minNormalY, int mask, fx12 &floor)
{
    RayQuery3D ray;
    ray.from = {x, top, z};
    ray.to = {x, top - RAY_LENGTH, z};
    ray.mask = mask;
    for (int i = 0; i < MAX_SURFACES; ++i)
    {
        const PhysicsHit3D hit = physics.raycast(ray);
        if (!hit)
            return false;
        if (counts(*hit.collider, mask) && hit.normal.y >= minNormalY)
        {
            floor = hit.point.y;
            return true;
        }
        ray.from.y = hit.point.y - PAST_SURFACE; // a roof's pitch, a wall's top edge, a character: go on
        if (ray.from.y <= ray.to.y)
            return false;
    }
    return false;
}

void collectRegions(Node &node, std::vector<NavigationRegion3D *> &out)
{
    if (NavigationRegion3D *r = node.as<NavigationRegion3D>())
        out.push_back(r);
    for (Node &child : node.children())
        collectRegions(child, out);
}

} // namespace

NavigationBake BakedNavigation::view() const
{
    return NavigationBake{name.c_str(), core::hashName(name.c_str()), width, height, floorY, heightStep,
                          heights.data(), flags.data()};
}

bool bakeNavigation(const NavigationRegion3D &region, const PhysicsServer3D &physics, BakedNavigation &out,
                    std::string &error)
{
    const auto started = std::chrono::steady_clock::now();
    std::vector<NavigationOverride> overrides;
    if (!parseOverrides(region.overrides, overrides, error))
    {
        error = "overrides, " + error;
        return false;
    }
    const int w = region.columns, h = region.rows;
    const int shift = NavigationGrid::strideShift(w);
    out.width = w, out.height = h;
    out.heights.assign(size_t(h << shift), 0);
    out.flags.assign(size_t(h << shift), 0);
    out.walkable = out.flyable = 0;

    const Vector3 o = region.globalPosition();
    const fx12 cell = region.cellSize, half = region.cellSize / 2;
    const fx12 minNormalY = cosFx(region.maxSlope);
    const int mask = region.collisionMask;
    std::vector<fx12> floors(size_t(h << shift));
    std::vector<bool> hasFloor(size_t(h << shift), false);
    for (int z = 0; z < h; ++z)
        for (int x = 0; x < w; ++x)
        {
            const int n = (z << shift) | x;
            const fx12 cx = o.x + cell * x + half, cz = o.z + cell * z + half;
            uint8_t flags = 0;
            fx12 floor;
            if (findFloor(physics, cx, cz, o.y + RAY_ABOVE, minNormalY, mask, floor))
            {
                hasFloor[size_t(n)] = true;
                floors[size_t(n)] = floor - o.y;
                const auto standing = capsuleBetween(cx, cz, floor + region.maxStep, floor + region.agentHeight,
                                                     region.agentRadius);
                if (!touchesBody(physics, standing, CollisionShape3D::Capsule, mask))
                    flags |= nav_cell::WALKABLE;
            }
            if (!touchesBody(physics, sphereAt({cx, o.y + region.flyHeight, cz}, region.agentRadius),
                             CollisionShape3D::Sphere, mask))
                flags |= nav_cell::FLYABLE;
            out.flags[size_t(n)] = flags;
        }

    // Heights: 255 steps from the lowest floor to the highest, each at least one fx12 unit.
    fx12 low = 0, high = 0;
    bool any = false;
    for (size_t i = 0; i < floors.size(); ++i)
        if (hasFloor[i])
        {
            low = any ? std::min(low, floors[i]) : floors[i];
            high = any ? std::max(high, floors[i]) : floors[i];
            any = true;
        }
    out.floorY = low;
    out.heightStep = fx12::fromRaw(std::max<int32_t>(1, (high.raw() - low.raw() + 254) / 255));
    for (size_t i = 0; i < floors.size(); ++i)
        if (hasFloor[i])
            out.heights[i] = uint8_t(std::min<int32_t>(
                255, (floors[i].raw() - low.raw() + out.heightStep.raw() / 2) / out.heightStep.raw()));

    for (const NavigationOverride &ov : overrides)
        for (int z = ov.row; z < ov.row + ov.rows && z < h; ++z)
            for (int x = ov.column; x < ov.column + ov.columns && x < w; ++x)
            {
                uint8_t &f = out.flags[size_t((z << shift) | x)];
                f = uint8_t((f & ~nav_cell::BAKED) | (ov.flags & nav_cell::BAKED));
            }
    for (int z = 0; z < h; ++z)
        for (int x = 0; x < w; ++x)
        {
            const uint8_t f = out.flags[size_t((z << shift) | x)];
            out.walkable += (f & nav_cell::WALKABLE) != 0;
            out.flyable += (f & nav_cell::FLYABLE) != 0;
        }
    out.millis = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return true;
}

std::vector<BakedNavigation> bakeSceneNavigation(const std::string &sceneName, const std::vector<uint8_t> &bytes,
                                                 std::vector<std::string> &errors)
{
    std::vector<BakedNavigation> baked;
    const SceneData data{sceneName.c_str(), bytes.data(), uint32_t(bytes.size())};
    SceneTree tree;
    tree.setEditorMode(true); // no game code runs
    tree.loadScene(data);
    tree.propagate();
    tree.physics3d().update();
    std::vector<NavigationRegion3D *> regions;
    if (tree.root())
        collectRegions(*tree.root(), regions);
    for (NavigationRegion3D *r : regions)
    {
        BakedNavigation b;
        char name[160];
        NavigationRegion3D::bakeName(*r, name, sizeof name);
        b.name = name;
        std::string error;
        if (bakeNavigation(*r, tree.physics3d(), b, error))
            baked.push_back(std::move(b));
        else
            errors.push_back(b.name + ": " + error);
    }
    tree.unload();
    return baked;
}

const NavigationBake *bakeLive(NavigationRegion3D &region)
{
    struct Kept
    {
        BakedNavigation baked;
        NavigationBake view;
    };
    static std::list<Kept> kept; // never freed: regions point into it
    if (!region.tree())
        return nullptr;
    Kept &k = kept.emplace_back();
    char name[160];
    NavigationRegion3D::bakeName(region, name, sizeof name);
    k.baked.name = name[0] ? name : region.name();
    std::string error;
    if (!bakeNavigation(region, region.tree()->physics3d(), k.baked, error))
    {
        debug::log("navigation '%s': %s", k.baked.name.c_str(), error.c_str());
        kept.pop_back();
        return nullptr;
    }
    k.view = k.baked.view();
    return &k.view;
}

std::string navigationBakeToCpp(const BakedNavigation &b, const std::string &id)
{
    auto bytesOf = [](const std::vector<uint8_t> &v) {
        std::string s;
        for (size_t i = 0; i < v.size(); ++i)
            s += std::to_string(v[i]) + ((i + 1) % 32 == 0 ? ",\n    " : ",");
        return s;
    };
    char numbers[160];
    std::snprintf(numbers, sizeof numbers, "%d, %d, fx12::fromRaw(%ld), fx12::fromRaw(%ld)", b.width, b.height,
                  long(b.floorY.raw()), long(b.heightStep.raw()));
    std::string cpp;
    cpp += "// Navigation bake \"" + b.name + "\": " + std::to_string(b.width) + "x" + std::to_string(b.height) +
           " cells, " + std::to_string(b.walkable) + " walkable, " + std::to_string(b.flyable) + " flyable\n";
    cpp += "const uint8_t navHeights" + id + "[] = {\n    " + bytesOf(b.heights) + "};\n";
    cpp += "const uint8_t navFlags" + id + "[] = {\n    " + bytesOf(b.flags) + "};\n";
    cpp += "const NavigationBake navBake" + id + "{\"" + b.name + "\", " + std::to_string(core::hashName(b.name.c_str())) +
           "u, " + numbers + ", navHeights" + id + ", navFlags" + id + "};\n";
    cpp += "NavigationBakeEntry navBakeEntry" + id + "(navBake" + id + ");\n";
    return cpp;
}
