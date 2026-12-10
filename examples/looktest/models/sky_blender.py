# Makes models/sky.glb (3D-20, the look test): a sky dome, 20 m across from its middle, showing a 360-degree
# panorama that Cycles renders here: the sky and sun of lighting.py, clouds, and the land around the ruin's
# hilltop (a valley falling away, rolling hills, a few far-off ruined towers), hazy with distance.
#
# Why a dome, not a 2D layer: a full turn of the game's camera spans about 1440 pixels, more than an image
# layer's 1023 distinct tiles or a bitmap layer's 256 x 256 hold. A dome is about 110 polygons, follows the
# camera's position (source/sky_follow.h) but not its turn, so every direction shows what lies that way.
#
# The panorama covers elevations -40 to +90 degrees (the camera can look down 50 degrees past the ruin's
# edge); everything in it is far away, so it doesn't matter that the dome moves with the camera. It's
# rendered at 1024 x 256, the texture's size (Compressed4x4, sky.import.json: 96 KB): about 2.8 texels a
# degree across and 2 up, against the screen's 4 pixels a degree. Also written: sky_panorama.png.
#
# Run with Blender 4.x from this folder (a minute or two on the CPU):
#
#     blender --background --factory-startup --python sky_blender.py -- sky.glb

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
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

LOWEST, HIGHEST = -40.0, 90.0          # the panorama's elevations, degrees
EYE = Vector((0, 0, 3.0))              # where the panorama is seen from: above the ruin's middle
DOME_RADIUS = 20.0


# --- The land --------------------------------------------------------------------------------------

def land_height(x, y):
    """The hilltop the ruin stands on (flat to 7 m out), a slope down to the valley floor 35 m below by
    45 m out, and rolling hills rising again further away."""
    r = math.hypot(x, y)
    if r < 7.0:
        return -0.3
    slope = min(1.0, (r - 7.0) / 38.0)
    h = -0.3 - 35.0 * (3 * slope * slope - 2 * slope ** 3)          # smoothstep down
    hills = noise.noise(Vector((x, y, 0)) * 0.006) * 45.0 + noise.noise(Vector((x, y, 7)) * 0.02) * 10.0
    far = min(1.0, max(0.0, (r - 60.0) / 200.0))
    return h + hills * far + noise.noise(Vector((x, y, 3)) * 0.08) * 2.0 * slope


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
    r.elements[0].color = (0.05, 0.12, 0.04, 1)                       # woods
    r.elements[1].position = 0.55
    r.elements[1].color = (0.22, 0.34, 0.10, 1)                       # meadow
    e = r.elements.new(0.75)
    e.color = (0.40, 0.44, 0.18, 1)                                   # dry grass
    t.links.new(woods.outputs["Fac"], ramp.inputs["Fac"])
    t.links.new(ramp.outputs["Color"], p.inputs["Base Color"])
    obj.data.materials.append(m)


def stone():
    m = bpy.data.materials.new("FarStone")
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (0.45, 0.38, 0.29, 1)
    p.inputs["Roughness"].default_value = 1.0
    return m


def tower(x, y, radius, height, seed):
    """A far-off ruined tower: a round shaft with a jagged top, standing on the land."""
    base = land_height(x, y) - 2.0
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=16, radius1=radius, radius2=radius * 0.85,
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
    fade.inputs["From Min"].default_value = 30.0
    fade.inputs["From Max"].default_value = 1400.0
    fade.inputs["To Max"].default_value = 0.85
    t.links.new(distance.outputs["View Distance"], fade.inputs["Value"])
    air = t.nodes.new("ShaderNodeEmission")
    air.inputs["Color"].default_value = (0.62, 0.72, 0.86, 1)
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
    cover.inputs["From Min"].default_value = 0.52
    cover.inputs["From Max"].default_value = 0.68
    t.links.new(shape.outputs["Fac"], cover.inputs["Value"])
    lit = t.nodes.new("ShaderNodeBsdfTranslucent")
    lit.inputs["Color"].default_value = (1.0, 0.97, 0.92, 1)
    glow = t.nodes.new("ShaderNodeEmission")
    glow.inputs["Color"].default_value = (0.75, 0.82, 0.95, 1)
    glow.inputs["Strength"].default_value = 0.35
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
for x, y, radius, height, seed in [(-120, 160, 4, 30, 1), (210, 60, 6, 42, 2), (40, -260, 5, 34, 3),
                                   (-300, -90, 7, 50, 4)]:
    tower(x, y, radius, height, seed)
clouds()
lighting.add_sun_and_sky(scene, sky_strength=0.35, sun_energy=2.6)  # no disc: it would light the land a second time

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
scene.render.filepath = os.path.join(here, "sky_panorama.png")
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
# showing the panorama's lowest row, the land just below the hilltop.
for k in range(SEGMENTS):
    bottom_pos = Vector((0, 0, -DOME_RADIUS))
    face([point(LOWEST, k + 1), point(LOWEST, k), (bottom_pos, ((k + 0.5) / SEGMENTS, texture_v(LOWEST)))])
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)

mesh = bpy.data.meshes.new("Sky")
bm.to_mesh(mesh)
bm.free()
dome = bpy.data.objects.new("Sky", mesh)
scene.collection.objects.link(dome)

panorama = bpy.data.images.load(os.path.join(here, "sky_panorama.png"))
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
