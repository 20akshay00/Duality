# Makes models/level.glb (3D-19): a small walled yard to walk round, one mesh named "Ground-col" so the
# model converter also makes it a collision mesh (a MeshInstance3D "Ground" with a StaticBody3D under
# it). A 16 m floor in 4 m tiles, a ramp up to a 1 m platform, a slope too steep to climb (a wall), a
# low wall, two pillars and a 1 m wall round the edge. Faces that look up are grass, the rest stone;
# faces that look down are left out (nothing sees them). Run with Blender 4.x from this folder:
#
#     blender --background --factory-startup --python level_blender.py -- level.glb

import sys

import bmesh
import bpy

out = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, rgb):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = 1
    return m


grass = material("Grass", (0.30, 0.55, 0.22))
stone = material("Stone", (0.55, 0.52, 0.48))

bm = bmesh.new()


def quad(a, b, c, d):
    bm.faces.new([bm.verts.new(p) for p in (a, b, c, d)])


def box(x0, y0, z0, x1, y1, z1):
    """An axis-aligned box (Blender's z up), without its bottom."""
    quad((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))  # top
    quad((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1))  # -y
    quad((x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1))  # +y
    quad((x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1))  # -x
    quad((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1))  # +x


def wedge(x0, x1, y0, y1, height):
    """A slope rising along +y from 0 at y0 to `height` at y1, x0..x1 wide, without its bottom."""
    quad((x0, y0, 0), (x1, y0, 0), (x1, y1, height), (x0, y1, height))  # the slope
    quad((x1, y1, 0), (x0, y1, 0), (x0, y1, height), (x1, y1, height))  # the back
    bm.faces.new([bm.verts.new(p) for p in ((x0, y1, 0), (x0, y0, 0), (x0, y1, height))])
    bm.faces.new([bm.verts.new(p) for p in ((x1, y0, 0), (x1, y1, 0), (x1, y1, height))])


# The floor: 4 x 4 tiles of 4 m, from -8 to 8 each way.
for i in range(4):
    for j in range(4):
        x, y = -8 + 4 * i, -8 + 4 * j
        quad((x, y, 0), (x + 4, y, 0), (x + 4, y + 4, 0), (x, y + 4, 0))

box(3, 3, 0, 7, 7, 1)       # the platform (Blender's +y is the game's -z: behind the start, right)
wedge(3, 7, -1, 3, 1)       # the ramp up to it, 14 degrees
wedge(-6, -4, 2, 3.2, 1.6)  # too steep to climb: 53 degrees
box(-6, -3, 0, -5.5, 1, 0.8)  # a low wall
box(1, -4, 0, 1.8, -3.2, 2)   # pillars
box(-2.8, 4, 0, -2, 4.8, 2)
# The wall round the edge, 1 m high, 0.5 m thick, inside the floor.
box(-8, -8, 0, 8, -7.5, 1)
box(-8, 7.5, 0, 8, 8, 1)
box(-8, -7.5, 0, -7.5, 7.5, 1)
box(7.5, -7.5, 0, 8, 7.5, 1)

bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0001)
bm.normal_update()
mesh = bpy.data.meshes.new("Ground")
mesh.materials.append(grass)
mesh.materials.append(stone)
for f in bm.faces:
    f.material_index = 0 if f.normal.z > 0.99 else 1
bm.to_mesh(mesh)
bm.free()
obj = bpy.data.objects.new("Ground-col", mesh)
bpy.context.scene.collection.objects.link(obj)

bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, export_materials="EXPORT")
