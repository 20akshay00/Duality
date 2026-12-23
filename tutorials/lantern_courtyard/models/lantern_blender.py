# Makes models/lantern.glb (the docs site's second tutorial): the lantern the lamplighter collects, about
# 0.37 m tall, standing on the ground. Four glowing panes between an iron base and a pyramid roof with a
# finial. Two materials and no texture: "Iron" (a plain dark colour the scene's light shades) and "Glow"
# (the panes, an emission colour the light can't dim). Few triangles: five of them stand in the courtyard
# at once.
#
#     blender --background --factory-startup --python lantern_blender.py -- lantern.glb

import math
import os
import sys

import bmesh
import bpy

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
bpy.ops.wm.read_factory_settings(use_empty=True)

bm = bmesh.new()
IRON, GLOW = 0, 1


def frustum(slot, z0, z1, r0, r1, sides=4, caps=(True, True)):
    """A ring of `sides` faces from half-width r0 at z0 to r1 at z1 (square for 4 sides)."""
    rings = []
    for z, r in ((z0, r0), (z1, r1)):
        rings.append([bm.verts.new((r * math.sqrt(2) * math.cos(2 * math.pi * k / sides + math.pi / sides),
                                    r * math.sqrt(2) * math.sin(2 * math.pi * k / sides + math.pi / sides), z))
                      if r > 0 else bm.verts.new((0, 0, z)) for k in range(sides)])
    faces = []
    for k in range(sides):
        j = (k + 1) % sides
        faces.append(bm.faces.new((rings[0][k], rings[0][j], rings[1][j], rings[1][k])) if r1 > 0 or r0 > 0 else None)
    if caps[0] and r0 > 0:
        faces.append(bm.faces.new(rings[0][::-1]))
    if caps[1] and r1 > 0:
        faces.append(bm.faces.new(rings[1]))
    for f in faces:
        if f:
            f.material_index = slot
    return faces


frustum(IRON, 0.0, 0.05, 0.10, 0.09)                                 # the base
frustum(GLOW, 0.05, 0.25, 0.075, 0.075, caps=(False, False))         # the panes
frustum(IRON, 0.25, 0.34, 0.11, 0.0, caps=(True, False))             # the roof
frustum(IRON, 0.34, 0.37, 0.018, 0.0, caps=(False, False))           # the finial
bm.normal_update()
mesh = bpy.data.meshes.new("Lantern")
bm.to_mesh(mesh)
bm.free()

iron = bpy.data.materials.new("Iron")
iron.use_nodes = True
iron.use_backface_culling = True
ip = iron.node_tree.nodes["Principled BSDF"]
ip.inputs["Base Color"].default_value = (0.20, 0.17, 0.22, 1)
ip.inputs["Roughness"].default_value = 1.0
glow = bpy.data.materials.new("Glow")
glow.use_nodes = True
glow.use_backface_culling = True
gp = glow.node_tree.nodes["Principled BSDF"]
gp.inputs["Base Color"].default_value = (1.0, 0.82, 0.35, 1)
gp.inputs["Emission Color"].default_value = (1.0, 0.82, 0.35, 1)
gp.inputs["Emission Strength"].default_value = 1.0
mesh.materials.append(iron)
mesh.materials.append(glow)

obj = bpy.data.objects.new("Lantern", mesh)
bpy.context.scene.collection.objects.link(obj)
triangles = sum(len(p.vertices) - 2 for p in mesh.polygons)
obj.select_set(True)
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, use_selection=True,
                          export_materials="EXPORT")
print("lantern: wrote %s (%d triangles)" % (out, triangles))
