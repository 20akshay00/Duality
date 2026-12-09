# Makes models/ruin.glb (3D-20, the look test): a small stone ruin on a grass ledge, about 8 x 8 m, its
# light, shadow and surface detail baked by Cycles into one texture, which the DS shows unlit.
#
# The parts: a grass ground, a raised stone ledge with a higher block behind, three steps up to it, an
# arch on the ledge with two of its stones fallen, a broken pillar, two floating stepping stones and
# rubble. Every block is bevelled and its corners pushed about by noise, so that edges catch the light
# and nothing is a perfect box. The parts are joined into one object with one texture: the test is about
# the look, not about culling.
#
# The bake: Blender's smart UV projection gives every face its place in one 512 x 512 image; Cycles
# then works out, for each texel, the light arriving there (a low sun and the sky, bounced between the
# surfaces) times the surface's colour, with the stone's cracks and the grass's bumps in its normals.
# Glossy light is left out: it depends on where the eye is, and a baked texture can't. The model's
# material is then replaced by an unlit one showing that image, and exported.
#
# Also written, for comparing by eye: ruin_baked.png (the texture) and ruin_cycles.png (Cycles' own
# render from the game's starting view, 256 x 192).
#
# Run with Blender 4.x from this folder (a few minutes on the CPU):
#
#     blender --background --factory-startup --python ruin_blender.py -- ruin.glb
#
# Blender's z is up; the export turns it to the game's y (Blender's +y becomes the game's -z).

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
here = os.path.dirname(out)
bpy.ops.wm.read_factory_settings(use_empty=True)

TEXTURE_SIZE = 512
SAMPLES = 256


# --- Materials for the bake ------------------------------------------------------------------------

def stone_material():
    """Weathered sandstone: two tones mixed by noise, darker in Voronoi cracks, bumped by both."""
    m = bpy.data.materials.new("Stone")
    m.use_nodes = True
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = 1.0
    p.inputs["Specular IOR Level"].default_value = 0.0
    coord = t.nodes.new("ShaderNodeTexCoord")
    tone = t.nodes.new("ShaderNodeTexNoise")
    tone.inputs["Scale"].default_value = 2.5
    tone.inputs["Detail"].default_value = 6.0
    t.links.new(coord.outputs["Object"], tone.inputs["Vector"])
    ramp = t.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.35
    ramp.color_ramp.elements[0].color = (0.30, 0.24, 0.17, 1)
    ramp.color_ramp.elements[1].position = 0.7
    ramp.color_ramp.elements[1].color = (0.52, 0.44, 0.33, 1)
    t.links.new(tone.outputs["Fac"], ramp.inputs["Fac"])
    cracks = t.nodes.new("ShaderNodeTexVoronoi")
    cracks.feature = "DISTANCE_TO_EDGE"
    cracks.inputs["Scale"].default_value = 1.4
    t.links.new(coord.outputs["Object"], cracks.inputs["Vector"])
    crack_mask = t.nodes.new("ShaderNodeMapRange")
    crack_mask.inputs["From Min"].default_value = 0.0
    crack_mask.inputs["From Max"].default_value = 0.025
    t.links.new(cracks.outputs["Distance"], crack_mask.inputs["Value"])
    # The mask is 0 in a crack and 1 away from one: dark there, white elsewhere, then multiplied in.
    crack_colour = t.nodes.new("ShaderNodeMix")
    crack_colour.data_type = "RGBA"
    t.links.new(crack_mask.outputs["Result"], crack_colour.inputs["Factor"])
    crack_colour.inputs[6].default_value = (0.55, 0.5, 0.45, 1)
    crack_colour.inputs[7].default_value = (1, 1, 1, 1)
    shade = t.nodes.new("ShaderNodeMix")
    shade.data_type = "RGBA"
    shade.blend_type = "MULTIPLY"
    shade.inputs["Factor"].default_value = 1.0
    t.links.new(ramp.outputs["Color"], shade.inputs[6])
    t.links.new(crack_colour.outputs[2], shade.inputs[7])
    t.links.new(shade.outputs[2], p.inputs["Base Color"])
    grain = t.nodes.new("ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 18.0
    grain.inputs["Detail"].default_value = 8.0
    t.links.new(coord.outputs["Object"], grain.inputs["Vector"])
    height = t.nodes.new("ShaderNodeMath")
    height.operation = "ADD"
    t.links.new(grain.outputs["Fac"], height.inputs[0])
    t.links.new(crack_mask.outputs["Result"], height.inputs[1])
    bump = t.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.6
    bump.inputs["Distance"].default_value = 0.02
    t.links.new(height.outputs["Value"], bump.inputs["Height"])
    t.links.new(bump.outputs["Normal"], p.inputs["Normal"])
    return m


def grass_material():
    """Short grass over earth: green tones by noise, earth showing through in patches, bumped."""
    m = bpy.data.materials.new("Grass")
    m.use_nodes = True
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = 1.0
    p.inputs["Specular IOR Level"].default_value = 0.0
    coord = t.nodes.new("ShaderNodeTexCoord")
    patches = t.nodes.new("ShaderNodeTexNoise")
    patches.inputs["Scale"].default_value = 0.8
    patches.inputs["Detail"].default_value = 4.0
    t.links.new(coord.outputs["Object"], patches.inputs["Vector"])
    ramp = t.nodes.new("ShaderNodeValToRGB")
    r = ramp.color_ramp
    r.elements[0].position = 0.38
    r.elements[0].color = (0.30, 0.22, 0.12, 1)               # earth
    r.elements[1].position = 0.5
    r.elements[1].color = (0.20, 0.36, 0.10, 1)               # grass
    e = r.elements.new(0.75)
    e.color = (0.38, 0.50, 0.16, 1)                           # sunlit, dry grass
    t.links.new(patches.outputs["Fac"], ramp.inputs["Fac"])
    t.links.new(ramp.outputs["Color"], p.inputs["Base Color"])
    blades = t.nodes.new("ShaderNodeTexNoise")
    blades.inputs["Scale"].default_value = 40.0
    blades.inputs["Detail"].default_value = 2.0
    t.links.new(coord.outputs["Object"], blades.inputs["Vector"])
    bump = t.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.8
    bump.inputs["Distance"].default_value = 0.03
    t.links.new(blades.outputs["Fac"], bump.inputs["Height"])
    t.links.new(bump.outputs["Normal"], p.inputs["Normal"])
    return m


STONE = stone_material()
GRASS = grass_material()


# --- Building the parts ----------------------------------------------------------------------------

parts = []


def add_object(name, bm, material):
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    parts.append(obj)
    return obj


def roughen(bm, amount, seed):
    """Push every vertex by smooth noise, so blocks aren't perfect (the same spot moves the same way)."""
    for v in bm.verts:
        p = v.co * 1.7 + Vector((seed * 13.1, seed * 7.3, seed * 3.7))
        v.co += noise.noise_vector(p) * amount


def drop_hidden_bottom(bm, z):
    """Delete faces lying on the ground and facing down: nobody sees them."""
    bm.normal_update()
    hidden = [f for f in bm.faces if f.normal.z < -0.99 and all(abs(v.co.z - z) < 0.01 for v in f.verts)]
    bmesh.ops.delete(bm, geom=hidden, context="FACES")


def block(name, lo, hi, bevel=0.06, segments=1, rough=0.025, seed=0, turn=0.0, tilt=0.0, grounded=True):
    """A bevelled stone box from corner lo to corner hi (x, y, z), turned about z by `turn` degrees."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    size = Vector(hi) - Vector(lo)
    centre = (Vector(hi) + Vector(lo)) / 2
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:] + bm.verts[:], offset=bevel, segments=segments, profile=0.5,
                    affect="EDGES")
    roughen(bm, rough, seed)
    rot = Matrix.Rotation(math.radians(turn), 4, "Z") @ Matrix.Rotation(math.radians(tilt), 4, "X")
    bmesh.ops.transform(bm, matrix=Matrix.Translation(centre) @ rot, verts=bm.verts)
    if grounded:
        drop_hidden_bottom(bm, lo[2])
    return add_object(name, bm, STONE)


def column(name, x, y, z, height, radius=0.24, seed=0, broken=False):
    """A round shaft (10 sides) on a square base, with a capital unless broken (then a jagged top)."""
    block(name + "Base", (x - 0.36, y - 0.36, z), (x + 0.36, y + 0.36, z + 0.22), seed=seed)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=10, radius1=radius, radius2=radius * 0.92,
                          depth=height, matrix=Matrix.Translation((x, y, z + 0.22 + height / 2)))
    top = z + 0.22 + height
    if broken:
        for v in bm.verts:
            if v.co.z > top - 0.01:
                v.co.z -= 0.05 + 0.25 * (0.5 + 0.5 * noise.noise(v.co * 4.0 + Vector((seed, 0, 0))))
    roughen(bm, 0.012, seed + 1)
    add_object(name + "Shaft", bm, STONE)
    if not broken:
        block(name + "Capital", (x - 0.34, y - 0.34, top), (x + 0.34, y + 0.34, top + 0.2), seed=seed + 2,
              grounded=False)
    return top + (0 if broken else 0.2)


def arch_stone(name, cx, y, cz, inner, outer, a0, a1, depth=0.5, seed=0):
    """One wedge stone of an arch (voussoir) between angles a0 and a1 (degrees, 0 = +x), bevelled."""
    bm = bmesh.new()
    corners = []
    for a in (a0, a1):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        corners += [(cx + inner * c, cz + inner * s), (cx + outer * c, cz + outer * s)]
    ring = [corners[0], corners[1], corners[3], corners[2]]
    front = [bm.verts.new((px, y - depth / 2, pz)) for px, pz in ring]
    back = [bm.verts.new((px, y + depth / 2, pz)) for px, pz in ring]
    bm.faces.new(front[::-1])
    bm.faces.new(back)
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((front[i], front[j], back[j], back[i]))
    bm.normal_update()
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.bevel(bm, geom=bm.edges[:] + bm.verts[:], offset=0.035, segments=1, profile=0.5, affect="EDGES")
    roughen(bm, 0.015, seed)
    return add_object(name, bm, STONE)


def ground():
    """The grass: 8 x 8 m in 1 m squares, gently uneven, its rim sloping down out of sight."""
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=8, y_segments=8, size=4.0)
    for v in bm.verts:
        v.co.z = 0.06 * noise.noise(v.co * 0.6)
        rim = max(abs(v.co.x), abs(v.co.y))
        if rim > 3.99:
            v.co.z -= 0.25
    add_object("Ground", bm, GRASS)


ground()

# The ledge across the back, the higher block on its left, and three steps up to its front.
LEDGE_TOP = 1.2
block("Ledge", (-3.6, 1.5, 0.0), (1.6, 3.8, LEDGE_TOP), bevel=0.1, segments=2, rough=0.04, seed=1)
block("Upper", (-3.6, 2.6, LEDGE_TOP - 0.02), (-1.7, 3.8, 2.2), bevel=0.08, segments=2, rough=0.04, seed=2)
for i in range(3):
    y0 = 0.0 + 0.5 * i
    block("Step%d" % i, (-0.6, y0, 0.0), (0.7, y0 + 0.62, 0.4 * (i + 1)), seed=3 + i)

# The arch on the ledge: two columns and a half circle of nine stones, two of them fallen.
ARCH_Y = 2.75
top = column("ArchLeft", -1.0, ARCH_Y, LEDGE_TOP, 1.5, seed=10)
column("ArchRight", 1.0, ARCH_Y, LEDGE_TOP, 1.5, seed=20)
for i in range(9):
    if i in (6, 7):
        continue                                    # fallen (one lies on the ledge below)
    a0, a1 = 180 - 20 * i, 180 - 20 * (i + 1)
    arch_stone("ArchStone%d" % i, 0.0, ARCH_Y, top, 1.0, 1.45, a0 + 0.8, a1 - 0.8, seed=30 + i)
block("Fallen", (-0.5, 1.75, LEDGE_TOP - 0.03), (0.05, 2.25, LEDGE_TOP + 0.32), turn=28, tilt=8, seed=40,
      grounded=False)

# A broken column on the grass, two floating stepping stones, and rubble.
column("Broken", 2.7, -1.4, 0.0, 0.9, seed=50, broken=True)
block("Float1", (-3.0, -1.6, 0.8), (-2.0, -0.6, 1.15), bevel=0.08, segments=2, seed=60, turn=12, grounded=False)
block("Float2", (-1.6, -3.4, 1.5), (-0.6, -2.4, 1.85), bevel=0.08, segments=2, seed=61, turn=-20, grounded=False)
RUBBLE = [(2.0, -0.4, 0.35, 20), (3.2, -2.3, 0.28, 50), (2.2, 1.0, 0.3, 75), (-2.6, 1.0, 0.4, 10),
          (1.0, -2.8, 0.25, 35)]
for i, (x, y, s, turn) in enumerate(RUBBLE):
    block("Rubble%d" % i, (x - s, y - s * 0.8, 0.0), (x + s, y + s * 0.8, s * 0.9), bevel=0.04, seed=70 + i,
          turn=turn)


# --- One object, one UV layout ---------------------------------------------------------------------

bpy.ops.object.select_all(action="DESELECT")
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
ruin = bpy.context.view_layer.objects.active
ruin.name = "Ruin"
ruin.data.name = "Ruin"
bpy.ops.object.shade_flat()

bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
# Islands at least 8 texels apart at 512: a Compressed4x4 block (4 x 4 texels) never spans two of them.
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.02, area_weight=0.0)
bpy.ops.object.mode_set(mode="OBJECT")
triangles = sum(len(p.vertices) - 2 for p in ruin.data.polygons)
print("ruin: %d triangles" % triangles)


# --- Light and the bake ----------------------------------------------------------------------------

scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.view_settings.view_transform = "Standard"       # the bake's colours are written as they are

world = bpy.data.worlds.new("Sky")
scene.world = world
world.use_nodes = True
sky = world.node_tree.nodes.new("ShaderNodeTexSky")
sky.sky_type = "NISHITA"
sky.sun_elevation = math.radians(30)
sky.sun_rotation = math.radians(-18)
sky.sun_disc = False
background = world.node_tree.nodes["Background"]
background.inputs["Strength"].default_value = 0.35
world.node_tree.links.new(sky.outputs["Color"], background.inputs["Color"])

sun_data = bpy.data.lights.new("Sun", "SUN")
sun_data.energy = 2.6
sun_data.color = (1.0, 0.88, 0.72)
sun_data.angle = math.radians(2.5)                    # soft-edged shadows
sun = bpy.data.objects.new("Sun", sun_data)
# Light travelling towards (0.95, -0.32): from the back left as the starting view sees it, so shadows
# fall towards the viewer.
sun.rotation_euler = (math.radians(90 - 30), 0, math.radians(-108))
scene.collection.objects.link(sun)

baked = bpy.data.images.new("ruin_baked", TEXTURE_SIZE, TEXTURE_SIZE, alpha=False)
for m in (STONE, GRASS):
    node = m.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = baked
    for n in m.node_tree.nodes:
        n.select = False
    node.select = True
    m.node_tree.nodes.active = node

bake = scene.render.bake
bake.use_pass_direct = True
bake.use_pass_indirect = True
bake.use_pass_diffuse = True
bake.use_pass_glossy = False
bake.use_pass_transmission = False
bake.use_pass_emit = False
bake.margin = 8
bpy.ops.object.select_all(action="DESELECT")
ruin.select_set(True)
bpy.context.view_layer.objects.active = ruin
bpy.ops.object.bake(type="COMBINED")
baked.filepath_raw = os.path.join(here, "ruin_baked.png")
baked.file_format = "PNG"
baked.save()

# Cycles' own picture from the game's starting view (scenes/look.scene.json's rig: turned 30 degrees,
# tilted 25 degrees down, 7.5 m from a point 0.8 m up; 50 degrees from bottom to top).
cam_data = bpy.data.cameras.new("View")
cam_data.sensor_fit = "VERTICAL"
cam_data.angle = math.radians(50)
cam = bpy.data.objects.new("View", cam_data)
scene.collection.objects.link(cam)
yaw, pitch, dist, h = math.radians(30), math.radians(25), 7.5, 0.8
cam.location = (dist * math.cos(pitch) * math.sin(yaw), -dist * math.cos(pitch) * math.cos(yaw),
                h + dist * math.sin(pitch))
cam.rotation_euler = (Vector((0, 0, h)) - cam.location).to_track_quat("-Z", "Y").to_euler()
scene.camera = cam
scene.render.resolution_x, scene.render.resolution_y = 256, 192
scene.render.filepath = os.path.join(here, "ruin_cycles.png")
scene.cycles.samples = 128
bpy.ops.render.render(write_still=True)


# --- The model the game gets -----------------------------------------------------------------------

lit = bpy.data.materials.new("Ruin")
lit.use_nodes = True
lit.use_backface_culling = True                       # glTF: not double-sided, so the DS culls back faces
nodes = lit.node_tree.nodes
nodes.clear()
tex = nodes.new("ShaderNodeTexImage")
tex.image = baked
tex.interpolation = "Closest"
output = nodes.new("ShaderNodeOutputMaterial")
lit.node_tree.links.new(tex.outputs["Color"], output.inputs["Surface"])
ruin.data.materials.clear()
ruin.data.materials.append(lit)
for p in ruin.data.polygons:
    p.material_index = 0

bpy.ops.object.select_all(action="DESELECT")
ruin.select_set(True)
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, use_selection=True,
                          export_materials="EXPORT", export_image_format="AUTO")
print("ruin: wrote %s (%d triangles)" % (out, triangles))
