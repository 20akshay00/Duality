# Makes models/sky.glb (3D-20 R1, examples/hedge_wizard; the look test's sky_blender.py, recoloured): a sky dome,
# 20 m across from its middle, showing a 360-degree panorama that Cycles renders here: the sky and sun of
# lighting.py, clouds, and the land far below the floating clearing (a green valley 30 m down, rolling
# hills, a few faceted rock spires rising out of it), hazy blue with distance.
#
# Why a dome, not a 2D layer: a full turn of the game's camera spans about 1440 pixels, more than an image
# layer's 1023 distinct tiles or a bitmap layer's 256 x 256 hold. A dome is about 110 polygons, follows the
# camera's position (a Sky3D node) but not its turn, so every direction shows what lies that way.
#
# The panorama covers elevations -40 to +90 degrees (the camera can look down 50 degrees past the ruin's
# edge); everything in it is far away, so it doesn't matter that the dome moves with the camera. It's
# rendered at 1024 x 256, the texture's size (Compressed4x4, sky.import.json: 96 KB): about 2.8 texels a
# degree across and 2 up, against the screen's 4 pixels a degree. Also written: sky_panorama.png.
#
# Run with Blender 4.x from this folder (a minute or two on the CPU):
#
#     blender --background --factory-startup --python sky_blender.py -- sky.glb
#     blender --background --factory-startup --python sky_blender.py -- sky_mystic.glb mystic
#
# The "mystic" mood (the night set, clearing_blender.py's): a violet night with stars, an aurora, a large
# planet lit by the moon, teal land and violet haze.

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lighting  # noqa: E402  (beside this script)

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
here = os.path.dirname(out)
args = sys.argv[sys.argv.index("--") + 1:]
MYSTIC = len(args) > 1 and args[1] == "mystic"
STEM = os.path.splitext(os.path.basename(out))[0]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

LOWEST, HIGHEST = -40.0, 90.0          # the panorama's elevations, degrees
EYE = Vector((0, 0, 3.0))              # where the panorama is seen from: above the ruin's middle
DOME_RADIUS = 20.0


# --- The land --------------------------------------------------------------------------------------

def land_height(x, y):
    """The valley floor 30 m below the clearing (which floats over it), rolling hills rising further away."""
    r = math.hypot(x, y)
    hills = noise.noise(Vector((x, y, 0)) * 0.006) * 45.0 + noise.noise(Vector((x, y, 7)) * 0.02) * 10.0
    far = min(1.0, max(0.0, (r - 40.0) / 200.0))
    return -30.0 + hills * far + noise.noise(Vector((x, y, 3)) * 0.05) * 3.0


def land():
    bm = bmesh.new()
    # Rings out from the middle, closer near it: detail where it's near, few faces far away.
    radii = [1.0, 3.0, 5.0] + [7.0 * (1.12 ** i) for i in range(48)]  # 1 m .. about 1440 m
    segments = 96
    rings = []
    for r in radii:
        ring = []
        for k in range(segments):
            a = 2 * math.pi * k / segments
            x, y = r * math.cos(a), r * math.sin(a)
            ring.append(bm.verts.new((x, y, land_height(x, y))))
        rings.append(ring)
    bm.faces.new(rings[0])                                          # the middle
    for i in range(len(rings) - 1):
        for k in range(segments):
            j = (k + 1) % segments
            bm.faces.new((rings[i][k], rings[i][j], rings[i + 1][j], rings[i + 1][k]))
    mesh = bpy.data.meshes.new("Land")
    bm.to_mesh(mesh)
    bm.free()
    for p in mesh.polygons:
        p.use_smooth = True
    obj = bpy.data.objects.new("Land", mesh)
    scene.collection.objects.link(obj)

    m = bpy.data.materials.new("Land")
    m.use_nodes = True
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = 1.0
    p.inputs["Specular IOR Level"].default_value = 0.0
    coord = t.nodes.new("ShaderNodeTexCoord")
    woods = t.nodes.new("ShaderNodeTexNoise")
    woods.inputs["Scale"].default_value = 0.025
    woods.inputs["Detail"].default_value = 6.0
    t.links.new(coord.outputs["Object"], woods.inputs["Vector"])
    ramp = t.nodes.new("ShaderNodeValToRGB")
    r = ramp.color_ramp
    r.elements[0].position = 0.45
    r.elements[0].color = (0.02, 0.10, 0.16, 1) if MYSTIC else (0.05, 0.26, 0.06, 1)    # woods
    r.elements[1].position = 0.55
    r.elements[1].color = (0.05, 0.22, 0.28, 1) if MYSTIC else (0.22, 0.48, 0.07, 1)    # meadow
    e = r.elements.new(0.75)
    e.color = (0.12, 0.34, 0.36, 1) if MYSTIC else (0.42, 0.52, 0.10, 1)                # sunlit grass
    t.links.new(woods.outputs["Fac"], ramp.inputs["Fac"])
    t.links.new(ramp.outputs["Color"], p.inputs["Base Color"])
    obj.data.materials.append(m)


def stone():
    m = bpy.data.materials.new("FarStone")
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (0.18, 0.14, 0.32, 1) if MYSTIC else (0.40, 0.36, 0.52, 1)
    p.inputs["Roughness"].default_value = 1.0
    return m


def tower(x, y, radius, height, seed):
    """A far-off rock spire: six facets, a jagged top, standing on the land."""
    base = land_height(x, y) - 2.0
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=6, radius1=radius, radius2=radius * 0.6,
                          depth=height, matrix=Matrix.Translation((x, y, base + height / 2)))
    for v in bm.verts:
        if v.co.z > base + height - 0.01:
            v.co.z -= height * 0.25 * (0.5 + 0.5 * noise.noise(v.co * 0.3 + Vector((seed, 0, 0))))
    mesh = bpy.data.meshes.new("Tower")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(STONE)
    obj = bpy.data.objects.new("Tower", mesh)
    scene.collection.objects.link(obj)


def add_haze(m):
    """Fade the material towards the sky's colour with distance (aerial perspective). A scattering volume
    would do it properly, but a world volume is endless and swallows the sunlight."""
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    output = t.nodes["Material Output"]
    distance = t.nodes.new("ShaderNodeCameraData")
    fade = t.nodes.new("ShaderNodeMapRange")
    fade.inputs["From Min"].default_value = 20.0
    fade.inputs["From Max"].default_value = 1400.0
    fade.inputs["To Max"].default_value = 0.85
    t.links.new(distance.outputs["View Distance"], fade.inputs["Value"])
    air = t.nodes.new("ShaderNodeEmission")
    air.inputs["Color"].default_value = (0.30, 0.20, 0.52, 1) if MYSTIC else (0.55, 0.76, 0.92, 1)
    air.inputs["Strength"].default_value = 1.0
    mix = t.nodes.new("ShaderNodeMixShader")
    t.links.new(fade.outputs["Result"], mix.inputs["Fac"])
    t.links.new(p.outputs["BSDF"], mix.inputs[1])
    t.links.new(air.outputs[0], mix.inputs[2])
    t.links.new(mix.outputs[0], output.inputs["Surface"])


def clouds():
    """A wide sheet of clouds 250 m up: noise decides where there is cloud; light passes through it."""
    bpy.ops.mesh.primitive_plane_add(size=5000, location=(0, 0, 250))
    obj = bpy.context.active_object
    m = bpy.data.materials.new("Clouds")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    coord = t.nodes.new("ShaderNodeTexCoord")
    shape = t.nodes.new("ShaderNodeTexNoise")
    shape.inputs["Scale"].default_value = 0.0025
    shape.inputs["Detail"].default_value = 8.0
    shape.inputs["Roughness"].default_value = 0.6
    t.links.new(coord.outputs["Object"], shape.inputs["Vector"])
    cover = t.nodes.new("ShaderNodeMapRange")
    cover.inputs["From Min"].default_value = 0.6 if MYSTIC else 0.52        # the night: fewer clouds
    cover.inputs["From Max"].default_value = 0.74 if MYSTIC else 0.68
    t.links.new(shape.outputs["Fac"], cover.inputs["Value"])
    lit = t.nodes.new("ShaderNodeBsdfTranslucent")
    lit.inputs["Color"].default_value = (0.70, 0.60, 1.0, 1) if MYSTIC else (1.0, 0.97, 0.92, 1)
    glow = t.nodes.new("ShaderNodeEmission")
    glow.inputs["Color"].default_value = (0.45, 0.25, 0.75, 1) if MYSTIC else (0.75, 0.82, 0.95, 1)
    glow.inputs["Strength"].default_value = 0.25 if MYSTIC else 0.35
    body = t.nodes.new("ShaderNodeAddShader")
    t.links.new(lit.outputs[0], body.inputs[0])
    t.links.new(glow.outputs[0], body.inputs[1])
    clear = t.nodes.new("ShaderNodeBsdfTransparent")
    mix = t.nodes.new("ShaderNodeMixShader")
    t.links.new(cover.outputs["Result"], mix.inputs["Fac"])
    t.links.new(clear.outputs[0], mix.inputs[1])
    t.links.new(body.outputs[0], mix.inputs[2])
    output = t.nodes.new("ShaderNodeOutputMaterial")
    t.links.new(mix.outputs[0], output.inputs["Surface"])
    obj.data.materials.append(m)


STONE = stone()
land()
# Spires rising from the valley to above the horizon, so the land has landmarks to turn by.
for x, y, radius, height, seed in [(-90, 130, 10, 70, 1), (160, 50, 14, 85, 2), (30, -190, 12, 75, 3),
                                   (-210, -70, 16, 95, 4), (120, 170, 8, 55, 5)]:
    tower(x, y, radius, height, seed)
clouds()


def night_sky():
    """The mystic mood's world: violet at the horizon to near black overhead, stars, and an aurora's bands
    (all emission, seen directly in the panorama), with the moon lamp lighting the land and the planet."""
    world = bpy.data.worlds.new("Night")
    scene.world = world
    world.use_nodes = True
    t = world.node_tree
    direction = t.nodes.new("ShaderNodeTexCoord").outputs["Generated"]
    up = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(direction, up.inputs[0])
    height = t.nodes.new("ShaderNodeMapRange")
    height.inputs["From Min"].default_value = -0.1
    height.inputs["From Max"].default_value = 0.8
    t.links.new(up.outputs["Z"], height.inputs["Value"])
    gradient = t.nodes.new("ShaderNodeValToRGB")
    g = gradient.color_ramp
    g.elements[0].color = (0.42, 0.20, 0.58, 1)                  # the horizon's glow
    g.elements.new(0.35).color = (0.14, 0.07, 0.34, 1)
    g.elements[-1].color = (0.03, 0.02, 0.10, 1)                 # overhead
    t.links.new(height.outputs["Result"], gradient.inputs["Fac"])
    stars = t.nodes.new("ShaderNodeTexVoronoi")
    stars.inputs["Scale"].default_value = 40.0        # a star about a texel across at 1024 for 360 degrees
    t.links.new(direction, stars.inputs["Vector"])
    star = t.nodes.new("ShaderNodeMapRange")
    star.inputs["From Min"].default_value = 0.16
    star.inputs["From Max"].default_value = 0.08
    t.links.new(stars.outputs["Distance"], star.inputs["Value"])
    # The aurora: wavy bands from noise stretched along the azimuth, between 15 and 60 degrees up.
    stretched = t.nodes.new("ShaderNodeMapping")
    stretched.inputs["Scale"].default_value = (1.0, 1.0, 6.0)
    t.links.new(direction, stretched.inputs["Vector"])
    curtain = t.nodes.new("ShaderNodeTexNoise")
    curtain.inputs["Scale"].default_value = 1.6
    curtain.inputs["Detail"].default_value = 3.0
    t.links.new(stretched.outputs[0], curtain.inputs["Vector"])
    band = t.nodes.new("ShaderNodeMapRange")
    band.inputs["From Min"].default_value = 0.55
    band.inputs["From Max"].default_value = 0.7
    t.links.new(curtain.outputs["Fac"], band.inputs["Value"])
    span = t.nodes.new("ShaderNodeMapRange")                       # fades in above 15 degrees, out by 60
    span.interpolation_type = "SMOOTHSTEP"
    span.inputs["From Min"].default_value = 0.25
    span.inputs["From Max"].default_value = 0.5
    t.links.new(up.outputs["Z"], span.inputs["Value"])
    fade = t.nodes.new("ShaderNodeMapRange")
    fade.interpolation_type = "SMOOTHSTEP"
    fade.inputs["From Min"].default_value = 0.9
    fade.inputs["From Max"].default_value = 0.6
    t.links.new(up.outputs["Z"], fade.inputs["Value"])
    aurora = t.nodes.new("ShaderNodeMath")
    aurora.operation = "MULTIPLY"
    t.links.new(band.outputs["Result"], aurora.inputs[0])
    t.links.new(span.outputs["Result"], aurora.inputs[1])
    aurora2 = t.nodes.new("ShaderNodeMath")
    aurora2.operation = "MULTIPLY"
    t.links.new(aurora.outputs[0], aurora2.inputs[0])
    t.links.new(fade.outputs["Result"], aurora2.inputs[1])
    with_aurora = t.nodes.new("ShaderNodeMix")
    with_aurora.data_type = "RGBA"
    with_aurora.blend_type = "ADD"
    t.links.new(aurora2.outputs[0], with_aurora.inputs["Factor"])
    t.links.new(gradient.outputs["Color"], with_aurora.inputs[6])
    with_aurora.inputs[7].default_value = (0.15, 0.85, 0.60, 1)
    with_stars = t.nodes.new("ShaderNodeMix")
    with_stars.data_type = "RGBA"
    # One cell in three has a star (by the cell's random colour), or the sky is crowded.
    some = t.nodes.new("ShaderNodeMath")
    some.operation = "GREATER_THAN"
    some.inputs[1].default_value = 0.67
    t.links.new(stars.outputs["Color"], some.inputs[0])
    lit_star = t.nodes.new("ShaderNodeMath")
    lit_star.operation = "MULTIPLY"
    t.links.new(star.outputs["Result"], lit_star.inputs[0])
    t.links.new(some.outputs[0], lit_star.inputs[1])
    t.links.new(lit_star.outputs[0], with_stars.inputs["Factor"])
    t.links.new(with_aurora.outputs[2], with_stars.inputs[6])
    with_stars.inputs[7].default_value = (1.0, 0.95, 1.0, 1)
    t.links.new(with_stars.outputs[2], t.nodes["Background"].inputs["Color"])
    sun = lighting.add_sun(scene, 1.4)
    sun.data.color = lighting.MOON_COLOUR

    # The planet: far beyond the clouds, lit by the moon from the side (a crescent), its dark side faint.
    az, el, dist = math.radians(70.0), math.radians(22.0), 900.0
    centre = EYE + Vector((math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el))) * dist
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=260.0, location=centre)
    planet = bpy.context.active_object
    bpy.ops.object.shade_smooth()
    m = bpy.data.materials.new("Planet")
    m.use_nodes = True
    pt = m.node_tree
    p = pt.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = 1.0
    bands = pt.nodes.new("ShaderNodeTexWave")
    bands.wave_type = "BANDS"
    bands.bands_direction = "Z"
    bands.inputs["Scale"].default_value = 1.2
    bands.inputs["Distortion"].default_value = 4.0
    ramp = pt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.55, 0.40, 0.85, 1)
    ramp.color_ramp.elements[1].color = (0.95, 0.70, 0.85, 1)
    pt.links.new(bands.outputs["Fac"], ramp.inputs["Fac"])
    pt.links.new(ramp.outputs["Color"], p.inputs["Base Color"])
    p.inputs["Emission Color"].default_value = (0.25, 0.15, 0.45, 1)
    p.inputs["Emission Strength"].default_value = 0.4
    planet.data.materials.append(m)


if MYSTIC:
    night_sky()
else:
    lighting.add_sun_and_sky(scene)

for m in bpy.data.materials:
    if m.name in ("Land", "FarStone"):
        add_haze(m)


# --- The panorama ----------------------------------------------------------------------------------

scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 64
scene.cycles.use_denoising = True
scene.view_settings.view_transform = "Standard"
cam_data = bpy.data.cameras.new("Panorama")
cam_data.type = "PANO"
cam_data.panorama_type = "EQUIRECTANGULAR"
cam_data.latitude_min = math.radians(LOWEST)
cam_data.latitude_max = math.radians(HIGHEST)
cam = bpy.data.objects.new("Panorama", cam_data)
scene.collection.objects.link(cam)
cam.location = EYE
# Looking along +y with the horizon level: the image's middle column is +y and x grows towards +x
# (measured with lighting.py's probe, 2026-12-10).
cam.rotation_euler = (math.radians(90), 0, 0)
scene.camera = cam
# Rendered at the texture's own size, squeezed vertically (the dome's coordinates are 0..1 either way):
# the converter rounds sizes to powers of two, and 2048 x 740 would become 1024 x 512, 192 KB.
scene.render.resolution_x = 1024
scene.render.resolution_y = 256
scene.render.filepath = os.path.join(here, STEM + "_panorama.png")
bpy.ops.render.render(write_still=True)


# --- The dome the game gets ------------------------------------------------------------------------

for o in list(scene.objects):
    bpy.data.objects.remove(o)

ELEVATIONS = [LOWEST, -10.0, 20.0, 55.0]  # rings; the top is one point
SEGMENTS = 16
bm = bmesh.new()
uv = bm.loops.layers.uv.new("UVMap")


def point(elevation, k):
    """The dome's point at `elevation` and column k (0 .. SEGMENTS): its position and texture coordinates.
    Column k looks towards azimuth 270 - 360 k / SEGMENTS (from +x towards +y), so u = k / SEGMENTS runs
    left to right across the panorama (whose middle, u = 0.5, is +y, azimuth 90)."""
    az = math.radians(270.0 - 360.0 * k / SEGMENTS)
    el = math.radians(elevation)
    pos = Vector((math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el))) * DOME_RADIUS
    return pos, (k / SEGMENTS, texture_v(elevation))


def texture_v(elevation):
    """The panorama's row for an elevation, kept half a texel inside the image: exactly 0 or 1 would, on
    a texture that repeats, read the opposite edge (the DS showed sky below the land)."""
    half = 0.5 / 256
    return half + (1 - 2 * half) * (elevation - LOWEST) / (HIGHEST - LOWEST)


def face(corners):
    """One face, wound so it faces the middle (the camera is inside)."""
    verts = [bm.verts.new(p) for p, _ in corners]
    f = bm.faces.new(verts)
    f.normal_update()
    centre = sum((v.co for v in verts), Vector()) / len(verts)
    if f.normal.dot(centre) > 0:
        f.normal_flip()                               # the coordinates follow by position below
    for loop in f.loops:
        for p, t in corners:
            if (loop.vert.co - p).length < 1e-6:
                loop[uv].uv = t
                break


for i in range(len(ELEVATIONS) - 1):
    for k in range(SEGMENTS):
        face([point(ELEVATIONS[i], k), point(ELEVATIONS[i], k + 1), point(ELEVATIONS[i + 1], k + 1),
              point(ELEVATIONS[i + 1], k)])
for k in range(SEGMENTS):
    top_pos, _ = point(HIGHEST, k)
    face([point(ELEVATIONS[-1], k), point(ELEVATIONS[-1], k + 1), (top_pos, ((k + 0.5) / SEGMENTS, texture_v(HIGHEST)))])
# Closed underneath (a view tilted far down reaches below LOWEST): a cone to the point straight down,
# showing the panorama's lowest row, the valley floor.
for k in range(SEGMENTS):
    bottom_pos = Vector((0, 0, -DOME_RADIUS))
    face([point(LOWEST, k + 1), point(LOWEST, k), (bottom_pos, ((k + 0.5) / SEGMENTS, texture_v(LOWEST)))])
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)

mesh = bpy.data.meshes.new("Sky")
bm.to_mesh(mesh)
bm.free()
dome = bpy.data.objects.new("Sky", mesh)
scene.collection.objects.link(dome)

panorama = bpy.data.images.load(os.path.join(here, STEM + "_panorama.png"))
m = bpy.data.materials.new("Sky")
m.use_nodes = True
m.use_backface_culling = True
nodes = m.node_tree.nodes
nodes.clear()
tex = nodes.new("ShaderNodeTexImage")
tex.image = panorama
tex.interpolation = "Closest"
output = nodes.new("ShaderNodeOutputMaterial")
m.node_tree.links.new(tex.outputs["Color"], output.inputs["Surface"])
mesh.materials.append(m)

bpy.ops.object.select_all(action="DESELECT")
dome.select_set(True)
bpy.context.view_layer.objects.active = dome
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, use_selection=True,
                          export_materials="EXPORT", export_image_format="AUTO")
print("sky: wrote %s (%d faces)" % (out, len(mesh.polygons)))
