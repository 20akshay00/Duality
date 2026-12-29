# Makes models/brambles.glb (3D-20, the first playable slice): a thicket of thorny brambles that blocks a
# way until fire burns it (source/bramble.h). Three crossed cut-out cards, 1.4 m wide and 1 m tall, showing
# a 64 x 64 picture of tangled stems, thorns and a few berries drawn here (bramble.png). Like the grass
# tufts (ruin_blender.py) its light is in its vertex colours; here a fixed fall-off from the top (sunlit)
# to the roots (in shade), not a bake, so the model can stand anywhere.
#
#     blender --background --factory-startup --python brambles_blender.py -- brambles.glb

import math
import os
import random
import sys

import bmesh
import bpy

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
here = os.path.dirname(out)
bpy.ops.wm.read_factory_settings(use_empty=True)

SIZE = 64


def bramble_image():
    """Stems as wandering thick lines from the bottom, thorns as single darker texels beside them, berries
    as red dots. Transparent everywhere else."""
    px = [0.0] * (SIZE * SIZE * 4)
    rng = random.Random(11)

    def put(x, y, colour):
        if 0 <= x < SIZE and 0 <= y < SIZE:
            i = (y * SIZE + x) * 4
            px[i:i + 4] = [*colour, 1.0]

    for stem in range(9):
        x, y = rng.uniform(4, 60), 0.0
        angle = math.radians(rng.uniform(60, 120))
        length = rng.uniform(40, 80)
        for step in range(int(length)):
            angle += math.radians(rng.uniform(-14, 14))
            x += math.cos(angle)
            y += abs(math.sin(angle)) * 0.9
            f = step / length
            colour = (0.20 + 0.15 * f, 0.16 + 0.22 * f, 0.08)
            for dx in (-1, 0, 1) if f < 0.6 else (0, 1):
                put(int(x) + dx, int(y), colour)
            if step % 5 == 2:                                  # a thorn
                put(int(x) + (2 if step % 10 == 2 else -2), int(y) + 1, (0.12, 0.08, 0.05))
            if f > 0.5 and rng.random() < 0.04:                # a berry
                for bx, by in ((0, 0), (1, 0), (0, 1), (1, 1)):
                    put(int(x) + bx + 2, int(y) + by, (0.55, 0.06, 0.10))
    img = bpy.data.images.new("bramble", SIZE, SIZE, alpha=True)
    img.pixels = px
    img.filepath_raw = os.path.join(here, "bramble.png")
    img.file_format = "PNG"
    img.save()
    return img


image = bramble_image()
bm = bmesh.new()
uv = bm.loops.layers.uv.new("UVMap")
light = bm.loops.layers.float_color.new("Col")
W, H = 1.4, 1.0
for i in range(3):
    a = math.pi * i / 3
    dx, dy = math.cos(a) * W / 2, math.sin(a) * W / 2
    corners = [(-dx, -dy, 0.0), (dx, dy, 0.0), (dx, dy, H), (-dx, -dy, H)]
    f = bm.faces.new([bm.verts.new(c) for c in corners])
    for loop, t in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
        loop[uv].uv = t
        shade = 0.45 + 0.4 * t[1]                              # shade at the roots, light at the top
        loop[light] = (shade, shade, shade, 1.0)
mesh = bpy.data.meshes.new("Brambles")
bm.to_mesh(mesh)
bm.free()

m = bpy.data.materials.new("Brambles")
m.use_nodes = True                                     # double-sided: cards are seen from both sides
nodes = m.node_tree.nodes
nodes.clear()
tex = nodes.new("ShaderNodeTexImage")
tex.image = image
tex.interpolation = "Closest"
colour = nodes.new("ShaderNodeVertexColor")
colour.layer_name = "Col"
times = nodes.new("ShaderNodeMix")
times.data_type = "RGBA"
times.blend_type = "MULTIPLY"
times.inputs["Factor"].default_value = 1.0
m.node_tree.links.new(tex.outputs["Color"], times.inputs[6])
m.node_tree.links.new(colour.outputs["Color"], times.inputs[7])
output = nodes.new("ShaderNodeOutputMaterial")
m.node_tree.links.new(times.outputs[2], output.inputs["Surface"])
mesh.materials.append(m)

obj = bpy.data.objects.new("Brambles", mesh)
bpy.context.scene.collection.objects.link(obj)
obj.select_set(True)
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, use_selection=True,
                          export_materials="EXPORT", export_image_format="AUTO", export_vertex_color="MATERIAL")
print("brambles: wrote %s" % out)
