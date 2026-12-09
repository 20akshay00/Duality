# Makes the clock tower's moving parts (3D-20, act 1): models/gear16.glb (a spoked brass wheel of 16
# teeth), models/gear8.glb (a solid steel pinion of 8) and models/hand.glb (a clock hand). The two gears
# have the same tooth size (module 0.2 m), so they mesh with their centres 2.4 m apart (1.6 + 0.8, the
# two pitch radii) and the pinion turns twice as fast. Each turns about its own axis through the
# origin; its face looks along Blender's -y (the game's +z), its axle reaches 0.4 m back (to the wall).
# Faces that would only be seen from behind are left out. Run with Blender 4.x from this folder:
#
#     blender --background --factory-startup --python gears_blender.py -- .

import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

out_dir = sys.argv[sys.argv.index("--") + 1]

MODULE = 0.2        # pitch diameter per tooth, in metres
THICK = 0.25        # the wheel's thickness
AXLE = 0.4          # how far the axle reaches back
FRONT = Vector((0, -1, 0))


def material(name, rgb):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = 1
    return m


def at(r, a, y):
    """A point at radius r and angle a (0: the +x side, counter-clockwise seen from the front)."""
    return Vector((r * math.cos(a), y, r * math.sin(a)))


class Mesh:
    def __init__(self):
        self.bm = bmesh.new()

    def face(self, points, facing):
        points = list(points)
        normal = (points[1] - points[0]).cross(points[2] - points[0])
        if normal.dot(facing) < 0:
            points.reverse()
        self.bm.faces.new([self.bm.verts.new(p) for p in points])

    def side(self, a, b, y0, y1):
        """The strip between two front-face points a and b, from y0 to y1, facing away from the axis."""
        mid = (a + b) / 2
        out = Vector((mid.x, 0, mid.z))
        self.face([Vector((a.x, y0, a.z)), Vector((b.x, y0, b.z)), Vector((b.x, y1, b.z)),
                   Vector((a.x, y1, a.z))], out)

    def save(self, name, mat, path):
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=0.0001)
        mesh = bpy.data.meshes.new(name)
        mesh.materials.append(mat)
        self.bm.to_mesh(mesh)
        self.bm.free()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True,
                                  export_materials="EXPORT")
        bpy.data.objects.remove(obj)


def gear(teeth, spokes, mat_name, rgb, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mat = material(mat_name, rgb)
    m = Mesh()
    pitch = MODULE * teeth / 2
    tip, root = pitch + MODULE, pitch - 1.25 * MODULE
    rim = root - 0.3 if spokes else 0            # the rim's inner edge (0: a solid disc)
    half = math.pi / teeth                       # half a tooth's pitch angle
    root_w, tip_w = half * 0.55, half * 0.3      # half-widths of a tooth at its root and tip
    y = -THICK
    for i in range(teeth):
        c = 2 * half * i
        r1, t1, t2, r2 = at(root, c - root_w, y), at(tip, c - tip_w, y), at(tip, c + tip_w, y), at(root, c + root_w, y)
        n1 = at(root, c + 2 * half - root_w, y)  # the next tooth's first root point
        m.face([r1, t1, t2, r2], FRONT)
        for a, b in ((r1, t1), (t1, t2), (t2, r2), (r2, n1)):
            m.side(a, b, y, 0)
        # The rim (or the solid disc) behind the tooth and the gap after it.
        for a0, a1 in ((c - root_w, c + root_w), (c + root_w, c + 2 * half - root_w)):
            if rim:
                m.face([at(rim, a0, y), at(root, a0, y), at(root, a1, y), at(rim, a1, y)], FRONT)
            else:
                m.face([Vector((0, y, 0)), at(root, a0, y), at(root, a1, y)], FRONT)
    hub = 0.3
    for s in range(spokes):
        a = 2 * math.pi * s / spokes
        w = 0.07 / hub, 0.07 / rim               # the same width in metres at both ends
        m.face([at(hub, a - w[0], y), at(rim, a - w[1], y), at(rim, a + w[1], y), at(hub, a + w[0], y)], FRONT)
    # The hub: an octagonal boss standing out in front, running back as the axle.
    boss = y - 0.08
    for k in range(8):
        a0, a1 = 2 * math.pi * k / 8, 2 * math.pi * (k + 1) / 8
        m.face([Vector((0, boss, 0)), at(hub, a0, boss), at(hub, a1, boss)], FRONT)
        m.side(at(hub, a0, boss), at(hub, a1, boss), boss, AXLE)
    m.save("Gear", mat, path)


def hand(path):
    """A clock hand pointing up (+z) from its pivot, 1.5 m long, a little in front of the dial."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    m = Mesh()
    y = -0.03
    m.face([Vector((-0.07, y, -0.3)), Vector((0.07, y, -0.3)), Vector((0.07, y, 1.1)), Vector((-0.07, y, 1.1))], FRONT)
    m.face([Vector((-0.16, y, 1.1)), Vector((0.16, y, 1.1)), Vector((0, y, 1.5))], FRONT)
    m.save("Hand", material("Ink", (0.08, 0.06, 0.05)), path)


gear(16, 6, "Brass", (0.72, 0.52, 0.20), os.path.join(out_dir, "gear16.glb"))
gear(8, 0, "Steel", (0.45, 0.47, 0.50), os.path.join(out_dir, "gear8.glb"))
hand(os.path.join(out_dir, "hand.glb"))
