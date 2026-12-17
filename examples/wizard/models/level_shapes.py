# The wizard game's level pieces: chunky, faceted shapes in the cartoony look, each a few dozen
# triangles, each adding itself to a Level (its drawn parts and its collision mesh). Built in place in
# Blender's coordinates (z up); the export turns z to the game's y. Seeds make every piece repeatable.
#
# Pieces that stand on the ground (leaf_clump, crystal_cluster) find its height by casting a ray into
# the scene: add them after the ground.

import math
import random

import bmesh
import bpy
from mathutils import Matrix, Vector, noise


class Level:
    """What a level script has built so far: the drawn parts (joined and baked into one texture at the
    end, level_bake.py) and the collision mesh, kept apart from the drawn one: plain shapes, few
    triangles (the engine takes 48 near one body), exported as "NAME-colonly" (collision only, never drawn).
    `materials` is style_materials.level_materials()'s dict."""

    def __init__(self, materials):
        self.materials = materials
        self.parts = []
        self.collision = bmesh.new()

    def add_object(self, name, bm, *materials):
        """A drawn part from a BMesh (freed here). With several materials, faces pick them by
        material_index (split_materials)."""
        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()
        for m in materials:
            mesh.materials.append(m)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        self.parts.append(obj)
        return obj

    def collide_faces(self, points, faces):
        verts = [self.collision.verts.new(p) for p in points]
        for f in faces:
            self.collision.faces.new([verts[i] for i in f])

    def collide_box(self, lo, hi, bottom=False):
        """A plain axis-aligned box: top and sides, and its bottom only if asked (nothing stands under one)."""
        points = [(hi[0] if i & 1 else lo[0], hi[1] if i & 2 else lo[1], hi[2] if i & 4 else lo[2]) for i in range(8)]
        faces = [(4, 5, 7, 6), (0, 1, 5, 4), (1, 3, 7, 5), (3, 2, 6, 7), (2, 0, 4, 6)]
        if bottom:
            faces.append((0, 2, 3, 1))
        self.collide_faces(points, faces)

    def collide_ramp(self, x0, x1, y0, y1, height):
        """A slope rising from the ground at y0 to `height` at y1: its top and two sides. Steps collide as
        one ramp (a body climbs up to 45 degrees)."""
        points = [(x0, y0, 0), (x1, y0, 0), (x0, y1, 0), (x1, y1, 0), (x0, y1, height), (x1, y1, height)]
        self.collide_faces(points, [(0, 1, 5, 4), (0, 4, 2), (1, 3, 5)])


# --- Geometry helpers ------------------------------------------------------------------------------

def face_towards(bm, verts, want):
    """A face from verts, wound so its normal points along `want` (the meshes here aren't closed, so
    Blender can't work the outside out by itself)."""
    f = bm.faces.new(verts)
    f.normal_update()
    if f.normal.dot(want) < 0:
        f.normal_flip()
    return f


def roughen(bm, amount, seed):
    """Push every vertex by smooth noise, so nothing is a perfect box (the same spot moves the same way)."""
    for v in bm.verts:
        v.co += noise.noise_vector(v.co * 1.7 + Vector((seed * 13.1, seed * 7.3, seed * 3.7))) * amount


def split_materials(bm, groups):
    """Gives the faces of each group its material slot (groups: (slot, faces))."""
    for slot, faces in groups:
        for f in faces:
            f.material_index = slot


def inside(polygon, x, y):
    """Is (x, y) inside the polygon (a list of (x, y))? Even-odd rule."""
    result = False
    for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            result = not result
    return result


def outline_normals(points):
    """Outward directions at the corners of a counter-clockwise outline: the average of the two edges'."""
    n = len(points)
    result = []
    for i in range(n):
        a, b, c = Vector(points[i - 1]), Vector(points[i]), Vector(points[(i + 1) % n])
        e0, e1 = (b - a).normalized(), (c - b).normalized()
        out = Vector((e0.y + e1.y, -(e0.x + e1.x)))
        result.append(out.normalized())
    return result


def ground_height_at(x, y):
    """The height of whatever is below (x, y) in the scene so far, or None."""
    depsgraph = bpy.context.evaluated_depsgraph_get()
    hit, location, *_ = bpy.context.scene.ray_cast(depsgraph, Vector((x, y, 10.0)), Vector((0, 0, -1)))
    return location.z if hit else None


def jagged_edge(bm, top, outward, drop_lip=0.10, reach=0.18, cliff_to=-1.4, teeth=True, skip_teeth=(),
                seed=0):
    """The grass lip and the cliff below a closed outline of ground vertices `top` (in order round it),
    each with its outward direction (2D, unit). The lip leans out `reach` m and down `drop_lip`, then hangs
    two teeth of grass per edge; the cliff starts tucked under it and falls to `cliff_to`, its middle
    pushed in and out by noise so the faces catch the light differently. Returns the grass faces, the
    cliff faces and the cliff's bottom ring. The edges listed in skip_teeth (by index) get no teeth (where
    steps meet the edge). About 4 triangles per edge, plus 4 for the cliff."""
    rng = random.Random(seed)
    n = len(top)
    lip = []
    for v, d in zip(top, outward):
        lip.append(bm.verts.new(v.co + Vector((d.x * reach, d.y * reach, -drop_lip))))
    grass, cliff = [], []
    for i in range(n):
        j = (i + 1) % n
        out = Vector((outward[i].x + outward[j].x, outward[i].y + outward[j].y, 0)).normalized()
        grass.append(face_towards(bm, (top[i], top[j], lip[j], lip[i]), out + Vector((0, 0, 1))))
        if teeth and i not in skip_teeth:
            a, b = lip[i].co, lip[j].co
            mid = bm.verts.new((a + b) / 2)
            for f0, f1 in ((0.0, 0.5), (0.5, 1.0)):
                tip = a.lerp(b, (f0 + f1) / 2) + out * 0.05 - Vector((0, 0, rng.uniform(0.22, 0.38)))
                ends = (lip[i] if f0 == 0.0 else mid, mid if f1 == 0.5 else lip[j])
                grass.append(face_towards(bm, (ends[0], ends[1], bm.verts.new(tip)), out))
    # The cliff: three rings, tucked 8 cm in under the lip at the top.
    rings = []
    span = top[0].co.z - cliff_to
    for k, (depth, push) in enumerate(((0.08, -0.08), (0.5, 0.0), (1.0, -0.12))):
        ring = []
        for i, (v, d) in enumerate(zip(top, outward)):
            wobble = 0.16 * noise.noise(Vector((v.co.x, v.co.y, k * 3.1 + seed))) if k == 1 else 0.0
            z = v.co.z - depth * span + (0.12 * noise.noise(v.co * 1.3) if k == 1 else 0.0)
            ring.append(bm.verts.new((v.co.x + d.x * (push + wobble), v.co.y + d.y * (push + wobble), z)))
        rings.append(ring)
    for upper, lower in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            out = Vector((outward[i].x + outward[j].x, outward[i].y + outward[j].y, 0))
            cliff.append(face_towards(bm, (upper[i], upper[j], lower[j], lower[i]), out))
    return grass, cliff, rings[-1]


# --- Pieces ----------------------------------------------------------------------------------------

def column(level, x, y, z0, height, radius, seed, tilt=4.0):
    """A faceted rock column: six uneven sides, a bevelled top (a chamfer ring), a low point in the middle
    of its top. 30 triangles. One box in the collision mesh."""
    rng = random.Random(seed)
    bm = bmesh.new()
    turn = rng.uniform(0, 60)
    radii = [radius * rng.uniform(0.85, 1.12) for _ in range(6)]
    rings = []
    for z, scale in ((z0 - 0.15, 1.0), (z0 + height - 0.16, 1.0), (z0 + height, 0.7)):
        rings.append([bm.verts.new((x + radii[k] * scale * math.cos(math.radians(turn + 60 * k)),
                                    y + radii[k] * scale * math.sin(math.radians(turn + 60 * k)), z))
                      for k in range(6)])
    centre = bm.verts.new((x, y, z0 + height + 0.04))
    for lower, upper in zip(rings, rings[1:]):
        for k in range(6):
            j = (k + 1) % 6
            mid = (lower[k].co + upper[j].co) / 2
            face_towards(bm, (lower[k], lower[j], upper[j], upper[k]), mid - Vector((x, y, mid.z - 0.3)))
    for k in range(6):
        face_towards(bm, (rings[2][k], rings[2][(k + 1) % 6], centre), Vector((0, 0, 1)))
    lean = Matrix.Rotation(math.radians(rng.uniform(-tilt, tilt)), 4, "X") @ \
        Matrix.Rotation(math.radians(rng.uniform(-tilt, tilt)), 4, "Y")
    bmesh.ops.transform(bm, matrix=Matrix.Translation((x, y, z0)) @ lean @ Matrix.Translation((-x, -y, -z0)),
                        verts=bm.verts)
    roughen(bm, 0.03, seed)
    r = max(radii) * 0.9
    level.collide_box((x - r, y - r, z0), (x + r, y + r, z0 + height + 0.02))
    return level.add_object("Column%d" % seed, bm, level.materials["rock"])


def stone_step(level, name, x0, x1, y0, y1, height, turn, seed):
    """A bevelled sandstone block from the ground up to `height`, turned `turn` degrees about z, its
    hidden bottom removed. No collision: give a run of steps one collide_ramp."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(x1 - x0, y1 - y0, height + 0.1), verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:] + bm.verts[:], offset=0.06, segments=1, profile=0.5, affect="EDGES")
    roughen(bm, 0.035, seed)
    rotation = Matrix.Rotation(math.radians(turn), 4, "Z")
    bmesh.ops.transform(bm, matrix=Matrix.Translation(((x0 + x1) / 2, (y0 + y1) / 2, (height - 0.1) / 2)) @ rotation,
                        verts=bm.verts)
    bm.normal_update()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.z < -0.9], context="FACES")   # under the ground
    return level.add_object(name, bm, level.materials["stone"])


def boulder(level, x, y, size, seed):
    """A faceted boulder: an icosahedron (20 triangles) squashed and pushed about. One box in the
    collision mesh."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1.0)
    rng = random.Random(seed)
    bmesh.ops.transform(bm, matrix=Matrix.Translation((x, y, size * 0.25)) @
                        Matrix.Rotation(rng.uniform(0, 6.3), 4, "Z") @ Matrix.Diagonal((size, size * 0.8, size * 0.6, 1)),
                        verts=bm.verts)
    roughen(bm, size * 0.12, seed)
    level.collide_box((x - size * 0.8, y - size * 0.7, 0), (x + size * 0.8, y + size * 0.7, size * 0.8))
    return level.add_object("Boulder%d" % seed, bm, level.materials["stone"])


def leaf_clump(level, x, y, seed, leaves=6):
    """Big leaves round a point, arching out and drooping at the tips, each a diamond folded along its
    middle (2 triangles), with its back faces too (2 more): seen from above or below. No collision."""
    rng = random.Random(seed)
    base_z = (ground_height_at(x, y) or 0.0) - 0.02
    bm = bmesh.new()
    for k in range(leaves):
        a = 2 * math.pi * k / leaves + rng.uniform(-0.3, 0.3)
        rise = math.radians(rng.uniform(25, 55))
        length = rng.uniform(0.5, 0.8)
        d = Vector((math.cos(a) * math.cos(rise), math.sin(a) * math.cos(rise), math.sin(rise)))
        side = Vector((-math.sin(a), math.cos(a), 0)) * rng.uniform(0.13, 0.17)
        base = Vector((x, y, base_z)) + d * 0.04
        tip = base + d * length - Vector((0, 0, 0.18 * length))
        mid = base + d * length * 0.45 + Vector((0, 0, 0.06))
        up = Vector((-d.x * d.z, -d.y * d.z, d.x * d.x + d.y * d.y))     # the leaf's upper side
        # The back is a second copy of the leaf (BMesh allows one face per set of vertices).
        for facing in (up, -up):
            b, t = bm.verts.new(base), bm.verts.new(tip)
            left, right = bm.verts.new(mid + side), bm.verts.new(mid - side)
            for half in ((b, left, t), (b, t, right)):
                face_towards(bm, half, facing)
    return level.add_object("Leaves%d" % seed, bm, level.materials["leaf"])


def crystal_cluster(level, x, y, seed):
    """Three pointed four-sided crystals leaning out of the ground (12 triangles each), glowing (a mood
    whose palette glows). One box in the collision mesh."""
    rng = random.Random(seed)
    base_z = (ground_height_at(x, y) or 0.0) - 0.05
    bm = bmesh.new()
    for k in range(3):
        height = rng.uniform(0.35, 0.75) * (1.3 if k == 0 else 1.0)
        width = rng.uniform(0.07, 0.11)
        a = 2 * math.pi * k / 3 + rng.uniform(-0.4, 0.4)
        lean = 0.0 if k == 0 else rng.uniform(0.25, 0.5)
        foot = Vector((x + 0.12 * math.cos(a) * (k > 0), y + 0.12 * math.sin(a) * (k > 0), base_z))
        axis = Vector((math.cos(a) * lean, math.sin(a) * lean, 1.0)).normalized()
        side = axis.cross(Vector((0, 0, 1)) if lean else Vector((1, 0, 0))).normalized()
        other = axis.cross(side)
        ring = lambda along: [bm.verts.new(foot + axis * along + (side * math.cos(j * math.pi / 2 + 0.8) +
                                                                   other * math.sin(j * math.pi / 2 + 0.8)) * width)
                              for j in range(4)]
        low, high = ring(0.0), ring(height * 0.75)
        tip = bm.verts.new(foot + axis * height)
        for j in range(4):
            jj = (j + 1) % 4
            out = (low[j].co + low[jj].co) / 2 - foot
            face_towards(bm, (low[j], low[jj], high[jj], high[j]), out - axis * out.dot(axis))
            face_towards(bm, (high[j], high[jj], tip), out)
    level.collide_box((x - 0.3, y - 0.3, base_z), (x + 0.3, y + 0.3, base_z + 0.6))
    return level.add_object("Crystals%d" % seed, bm, level.materials["crystal"])


def floating_rock(level, x, y, z, radius, seed):
    """A chunk of grass-topped rock hanging in the air, a faceted cone to a point below (24 triangles).
    Out of reach: no collision."""
    rng = random.Random(seed)
    bm = bmesh.new()
    turn = rng.uniform(0, 60)
    radii = [radius * rng.uniform(0.8, 1.15) for _ in range(6)]
    top = [bm.verts.new((x + radii[k] * math.cos(math.radians(turn + 60 * k)),
                         y + radii[k] * math.sin(math.radians(turn + 60 * k)), z + rng.uniform(-0.05, 0.05)))
           for k in range(6)]
    mid = [bm.verts.new((x + 0.7 * radii[k] * math.cos(math.radians(turn + 60 * k + 20)),
                         y + 0.7 * radii[k] * math.sin(math.radians(turn + 60 * k + 20)), z - radius * 0.6))
           for k in range(6)]
    centre = bm.verts.new((x, y, z + 0.05))
    point = bm.verts.new((x + rng.uniform(-0.2, 0.2), y + rng.uniform(-0.2, 0.2), z - radius * 1.8))
    for k in range(6):
        j = (k + 1) % 6
        out = Vector((top[k].co.x - x, top[k].co.y - y, 0))
        face_towards(bm, (top[k], top[j], centre), Vector((0, 0, 1)))
        face_towards(bm, (top[k], top[j], mid[j], mid[k]), out)
        face_towards(bm, (mid[k], mid[j], point), out - Vector((0, 0, 1)))
    return level.add_object("Floating%d" % seed, bm, level.materials["rock"])
