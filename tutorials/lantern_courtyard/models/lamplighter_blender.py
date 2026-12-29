# Makes models/lamplighter.glb (the docs site's second tutorial): the player, a small big-headed lamplighter
# about 0.95 m tall to the hood's tip, in examples/hedge_wizard's cartoony look (built as its wizard_blender.py
# is). A rust-orange hooded cloak with a pale hem, a mustard scarf, dark boots, and a pole as tall as the
# lamplighter with a lantern hanging from its top. The lantern's panes glow (their own material, "Glow":
# an emission colour the scene's light can't dim).
#
# Every part follows one bone, weight 1, as the DS draws it: twelve bones, the lantern on its own bone
# so it swings from the pole. Three actions: Idle (two seconds of breathing, the lantern swaying), Walk (a
# one-second cycle: stride, bounce, the hood's tip and the lantern swinging a moment behind) and Flare
# (half a second, played once: the pole thrust up overhead, held, lowered). Also written:
# lamplighter_poses.png, a side view of every action's key poses, to check them by eye.
#
# The look: the parts' colours and detail come from materials baked by Cycles into one 128 x 128 texture,
# lit only by an even white sky, so the bake holds the colour and the shade in folds, no sun. The game
# lights the model with the scene's DirectionalLight3D.
#
#     blender --background --factory-startup --python lamplighter_blender.py -- lamplighter.glb

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Quaternion, Vector

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
here = os.path.dirname(out)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 24
TEXTURE_SIZE = 128


# --- Materials (for the bake) -----------------------------------------------------------------------

def material(name, build):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = 1.0
    p.inputs["Specular IOR Level"].default_value = 0.0
    coord = t.nodes.new("ShaderNodeTexCoord").outputs["Object"]
    t.links.new(build(t, coord), p.inputs["Base Color"])
    return m


def node(t, kind, **inputs):
    n = t.nodes.new(kind)
    for k, v in inputs.items():
        if isinstance(v, bpy.types.NodeSocket):
            t.links.new(v, n.inputs[k])
        else:
            n.inputs[k].default_value = v
    return n


def mix(t, factor, a, b):
    n = t.nodes.new("ShaderNodeMix")
    n.data_type = "RGBA"
    for socket, v in ((n.inputs["Factor"], factor), (n.inputs[6], a), (n.inputs[7], b)):
        if isinstance(v, bpy.types.NodeSocket):
            t.links.new(v, socket)
        else:
            socket.default_value = v
    return n.outputs[2]


def times(t, a, b):
    n = t.nodes.new("ShaderNodeMath")
    n.operation = "MULTIPLY"
    t.links.new(a, n.inputs[0])
    t.links.new(b, n.inputs[1])
    return n.outputs[0]


def band(t, value, lo, hi, soft=0.004):
    """1 between lo and hi along `value`, 0 outside."""
    up = node(t, "ShaderNodeMapRange", Value=value, **{"From Min": lo - soft, "From Max": lo + soft})
    down = node(t, "ShaderNodeMapRange", Value=value, **{"From Min": hi + soft, "From Max": hi - soft})
    return times(t, up.outputs[0], down.outputs[0])


def axis(t, coord, k):
    return node(t, "ShaderNodeSeparateXYZ", Vector=coord).outputs[k]


def absolute(t, v):
    n = t.nodes.new("ShaderNodeMath")
    n.operation = "ABSOLUTE"
    t.links.new(v, n.inputs[0])
    return n.outputs[0]


def cloth(colour, trim_from=None, trim_to=None, trim=(0.85, 0.72, 0.45)):
    """Cloth: the colour, streaked by folds (stretched noise), and optionally a trim band between two
    heights (object space: metres above the feet)."""
    def build(t, coord):
        stretched = node(t, "ShaderNodeMapping", Vector=coord, Scale=(9.0, 9.0, 1.2)).outputs[0]
        folds = node(t, "ShaderNodeTexNoise", Vector=stretched, Scale=1.0, Detail=3.0).outputs["Fac"]
        shade = node(t, "ShaderNodeMapRange", Value=folds, **{"From Min": 0.3, "From Max": 0.7,
                                                              "To Min": 0.65, "To Max": 1.15}).outputs[0]
        dark = tuple(c * 0.6 for c in colour)
        base = mix(t, shade, (*dark, 1), (*colour, 1))
        if trim_from is None:
            return base
        return mix(t, band(t, axis(t, coord, 2), trim_from, trim_to), base, (*trim, 1))
    return build


def flat(colour, grain=0.0, scale=20.0):
    def build(t, coord):
        if not grain:
            n = t.nodes.new("ShaderNodeRGB")
            n.outputs[0].default_value = (*colour, 1)
            return n.outputs[0]
        n = node(t, "ShaderNodeTexNoise", Vector=coord, Scale=scale, Detail=4.0).outputs["Fac"]
        return mix(t, n, (*[c * (1 - grain) for c in colour], 1), (*[min(1, c * (1 + grain)) for c in colour], 1))
    return build


def skin(t, coord):
    """Skin, with two big dark eyes on the face (the head faces -y) and rosy cheeks below them."""
    x, y, z = (axis(t, coord, k) for k in range(3))
    front = node(t, "ShaderNodeMapRange", Value=y, **{"From Min": -0.08, "From Max": -0.13}).outputs[0]
    sideways = absolute(t, x)
    eyes = times(t, times(t, front, band(t, z, 0.565, 0.625)), band(t, sideways, 0.035, 0.08))
    cheeks = times(t, times(t, front, band(t, z, 0.52, 0.555)), band(t, sideways, 0.05, 0.11))
    face = mix(t, cheeks, (1.0, 0.70, 0.52, 1), (1.0, 0.45, 0.42, 1))
    return mix(t, eyes, face, (0.08, 0.05, 0.05, 1))


RUST = (0.85, 0.28, 0.06)                 # saturated: the bake keeps colours as they are (Standard view)
MATERIALS = {
    "cloak": material("Cloak", cloth(RUST, 0.08, 0.115)),          # the pale hem
    "hood": material("Hood", cloth(RUST)),
    "sleeve": material("Sleeve", cloth(RUST)),
    "scarf": material("Scarf", cloth((0.95, 0.66, 0.08))),
    "skin": material("Skin", skin),
    "hair": material("Hair", flat((0.30, 0.15, 0.06), 0.25, 40.0)),  # dark brown, a fringe under the hood
    "leather": material("Leather", flat((0.28, 0.14, 0.06), 0.25, 25.0)),
    "trousers": material("Trousers", flat((0.18, 0.20, 0.32), 0.2)),
    "wood": material("Wood", flat((0.55, 0.32, 0.12), 0.35, 12.0)),
    "iron": material("Iron", flat((0.16, 0.15, 0.18), 0.3, 30.0)),
    "glass": material("Glass", flat((1.0, 0.85, 0.40))),
}
ORDER = list(MATERIALS)


# --- The armature -----------------------------------------------------------------------------------
# Standing at the origin, facing -y (Blender's front: +z in glTF, towards a camera behind the player in the
# scene, which turns the model 180 degrees). The pole leans out to the right hand's side (-x) and a little
# forwards, so the lantern hangs clear of the body.

HAND = Vector((-0.12, -0.03, 0.24))
POLE_TOP = Vector((-0.30, -0.12, 1.08))
LAMP_LENGTH = 0.17                                              # the hook and the lantern below the top
BONES = [  # name, head, tail, parent
    ("Hips", (0, 0, 0.22), (0, 0, 0.28), None),
    ("Spine", (0, 0, 0.28), (0, 0, 0.42), "Hips"),
    ("Head", (0, 0, 0.43), (0, 0, 0.68), "Spine"),
    ("Arm.L", (0.12, 0, 0.40), (0.12, 0, 0.24), "Spine"),
    ("Arm.R", (-0.12, 0, 0.40), (-0.12, 0, 0.24), "Spine"),
    ("Thigh.L", (0.055, 0, 0.22), (0.055, 0, 0.13), "Hips"),
    ("Shin.L", (0.055, 0, 0.13), (0.055, 0, 0.02), "Thigh.L"),
    ("Thigh.R", (-0.055, 0, 0.22), (-0.055, 0, 0.13), "Hips"),
    ("Shin.R", (-0.055, 0, 0.13), (-0.055, 0, 0.02), "Thigh.R"),
    ("Tip", (0, 0.12, 0.70), (0, 0.24, 0.80), "Head"),         # the hood's floppy tip
    ("Pole", tuple(HAND), tuple(POLE_TOP), "Arm.R"),
    ("Lamp", tuple(POLE_TOP), tuple(POLE_TOP - Vector((0, 0, LAMP_LENGTH))), "Pole"),
]
armature_data = bpy.data.armatures.new("Armature")
armature = bpy.data.objects.new("Armature", armature_data)
scene.collection.objects.link(armature)
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="EDIT")
for name, head, tail, parent in BONES:
    b = armature_data.edit_bones.new(name)
    b.head, b.tail = head, tail
    if parent:
        b.parent = armature_data.edit_bones[parent]
bpy.ops.object.mode_set(mode="OBJECT")


# --- The body: parts, each moved by one bone --------------------------------------------------------

bm = bmesh.new()
groups = {}


def claim(bone, mat, before):
    new = [f for f in bm.faces if f not in before]
    for f in new:
        f.material_index = ORDER.index(mat)
    verts = {v for f in new for v in f.verts}
    groups.setdefault(bone, set()).update(verts)
    return new


def frustum(bone, mat, x, y, z0, z1, r0, r1, sides, caps=(True, True), squash=1.0):
    """A ring of `sides` faces from radius r0 at z0 to r1 at z1, centred on (x, y); squash scales y."""
    before = set(bm.faces)
    rings = []
    for z, r in ((z0, r0), (z1, r1)):
        rings.append([bm.verts.new((x + r * math.cos(2 * math.pi * k / sides + math.pi / sides),
                                    y + squash * r * math.sin(2 * math.pi * k / sides + math.pi / sides), z))
                      for k in range(sides)])
    for k in range(sides):
        j = (k + 1) % sides
        bm.faces.new((rings[0][k], rings[0][j], rings[1][j], rings[1][k]))
    if caps[0] and r0 > 0:
        bm.faces.new(rings[0][::-1])
    if caps[1] and r1 > 0:
        bm.faces.new(rings[1])
    return claim(bone, mat, before)


def along(bone, mat, start, end, r0, r1, sides):
    """A frustum from point `start` to point `end` (any direction), no caps."""
    start, end = Vector(start), Vector(end)
    faces = frustum(bone, mat, 0, 0, 0, (end - start).length, r0, r1, sides, caps=(False, False))
    turn = Vector((0, 0, 1)).rotation_difference((end - start).normalized()).to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation(start) @ turn, verts=list({v for f in faces for v in f.verts}))
    return faces


def ball(bone, mat, centre, radius, segments=6, rings=4):
    before = set(bm.faces)
    bmesh.ops.create_uvsphere(bm, u_segments=segments, v_segments=rings, radius=radius,
                              matrix=Matrix.Translation(centre))
    return claim(bone, mat, before)


# Legs: short, chunky boots, mostly hidden by the cloak.
for side, bone_t, bone_s in ((1, "Thigh.L", "Shin.L"), (-1, "Thigh.R", "Shin.R")):
    x = 0.055 * side
    frustum(bone_t, "trousers", x, 0, 0.13, 0.22, 0.04, 0.045, 4, caps=(False, False))
    frustum(bone_s, "trousers", x, 0, 0.05, 0.13, 0.035, 0.04, 4, caps=(False, False))
    frustum(bone_s, "leather", x, -0.025, 0.0, 0.07, 0.062, 0.05, 4, caps=(False, False), squash=1.5)
# The cloak: a bell to just above the boots, the body above, a scarf at the neck.
frustum("Hips", "cloak", 0, 0, 0.09, 0.30, 0.17, 0.11, 8, caps=(False, False))
frustum("Spine", "cloak", 0, 0, 0.29, 0.43, 0.11, 0.085, 8, caps=(False, False))
frustum("Spine", "scarf", 0, 0, 0.40, 0.46, 0.10, 0.095, 6, caps=(False, False))
# Head: a third of the height; a fringe, and the hood round it, open at the front.
ball("Head", "skin", (0, 0, 0.58), 0.16, segments=8, rings=4)
frustum("Head", "hair", 0, -0.01, 0.62, 0.68, 0.165, 0.16, 6, caps=(False, False))
hood = ball("Head", "hood", (0, 0.03, 0.60), 0.19, segments=8, rings=4)
opening = [f for f in hood if f.calc_center_median().y < -0.05 and 0.44 < f.calc_center_median().z < 0.70]
bmesh.ops.delete(bm, geom=opening, context="FACES")
tip = frustum("Tip", "hood", 0, 0.12, 0.66, 0.86, 0.10, 0.0, 5, caps=(False, False))
for v in {v for f in tip for v in f.verts}:                   # the tip flops back and down
    rise = v.co.z - 0.66
    v.co.y += 0.9 * rise
    v.co.z -= 0.6 * rise * rise / 0.2
# Arms: sleeves and hands.
for side, bone in ((1, "Arm.L"), (-1, "Arm.R")):
    x = 0.12 * side
    frustum(bone, "sleeve", x, 0, 0.28, 0.41, 0.055, 0.04, 6, caps=(False, False))
    frustum(bone, "skin", x, 0, 0.22, 0.28, 0.0, 0.032, 4, caps=(False, False))
# The pole from the hand to its top, a hook bent over the top, and the lantern hanging from it: an iron cap
# and base round four glowing panes.
along("Pole", "wood", HAND - (POLE_TOP - HAND).normalized() * 0.2, POLE_TOP, 0.014, 0.012, 4)
lamp = POLE_TOP - Vector((0, 0, LAMP_LENGTH))
along("Lamp", "iron", POLE_TOP, POLE_TOP - Vector((0, 0, 0.035)), 0.006, 0.006, 3)
frustum("Lamp", "iron", lamp.x, lamp.y, lamp.z + 0.075, lamp.z + 0.115, 0.055, 0.0, 4, caps=(True, False))
glass = frustum("Lamp", "glass", lamp.x, lamp.y, lamp.z, lamp.z + 0.075, 0.042, 0.048, 4, caps=(False, False))
frustum("Lamp", "iron", lamp.x, lamp.y, lamp.z - 0.02, lamp.z, 0.035, 0.045, 4, caps=(True, False))

bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
bm.normal_update()
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
bm.verts.index_update()
indices = {bone: [v.index for v in verts if v.is_valid] for bone, verts in groups.items()}
mesh = bpy.data.meshes.new("Lamplighter")
bm.to_mesh(mesh)
bm.free()
for m in MATERIALS.values():
    mesh.materials.append(m)
for p in mesh.polygons:
    p.use_smooth = True
body = bpy.data.objects.new("Lamplighter", mesh)
scene.collection.objects.link(body)
for bone, vertex_indices in indices.items():
    body.vertex_groups.new(name=bone).add(vertex_indices, 1.0, "REPLACE")
body.parent = armature
body.modifiers.new("Armature", "ARMATURE").object = armature
triangles = sum(len(p.vertices) - 2 for p in mesh.polygons)
print("lamplighter: %d triangles" % triangles)
# The frame's 2048: the courtyard about 950, the sky 128, five lanterns and the wisp about 150, the rest here.
if triangles > 300:
    raise SystemExit("lamplighter: %d triangles, over the 300 planned for the player" % triangles)


# --- The bake: colour and ambient shade into one texture --------------------------------------------

bpy.ops.object.select_all(action="DESELECT")
body.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.03, area_weight=0.0)
bpy.ops.object.mode_set(mode="OBJECT")

scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 64
scene.view_settings.view_transform = "Standard"
world = bpy.data.worlds.new("Even")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (1, 1, 1, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 1.25
baked = bpy.data.images.new("lamplighter", TEXTURE_SIZE, TEXTURE_SIZE, alpha=False)
for m in MATERIALS.values():
    n = m.node_tree.nodes.new("ShaderNodeTexImage")
    n.image = baked
    for other in m.node_tree.nodes:
        other.select = False
    n.select = True
    m.node_tree.nodes.active = n
scene.render.bake.margin = 4
bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT", "COLOR"})
baked.filepath_raw = os.path.join(here, "lamplighter.png")
baked.file_format = "PNG"
baked.save()


# --- The model the game gets: one lit material showing the texture, and the glowing panes ------------

final = bpy.data.materials.new("Lamplighter")
final.use_nodes = True
final.use_backface_culling = True
p = final.node_tree.nodes["Principled BSDF"]
p.inputs["Roughness"].default_value = 1.0
tex = final.node_tree.nodes.new("ShaderNodeTexImage")
tex.image = baked
tex.interpolation = "Closest"
final.node_tree.links.new(tex.outputs["Color"], p.inputs["Base Color"])
GLOW_COLOUR = (1.0, 0.82, 0.35, 1)
glow = bpy.data.materials.new("Glow")
glow.use_nodes = True
glow.use_backface_culling = True
gp = glow.node_tree.nodes["Principled BSDF"]
gp.inputs["Base Color"].default_value = GLOW_COLOUR
gp.inputs["Emission Color"].default_value = GLOW_COLOUR
gp.inputs["Emission Strength"].default_value = 1.0
glass_index = ORDER.index("glass")
glowing = [poly.material_index == glass_index for poly in mesh.polygons]
mesh.materials.clear()
mesh.materials.append(final)
mesh.materials.append(glow)
for poly, lit_up in zip(mesh.polygons, glowing):
    poly.material_index = 1 if lit_up else 0


# --- The actions --------------------------------------------------------------------------------------
# Pose rotations are in each bone's own axes (as in examples/hedge_wizard's wizard_blender.py): turn(a) about x
# swings a bone hanging down (arm, thigh, lamp) backwards for a > 0, and tips a bone pointing up (spine,
# head) forwards for a > 0; turn(-a, Z) takes the left arm out, turn(a, Z) the right. The lantern hangs
# straight down when its turn about x undoes the arm's and the pole's together (2 degrees at rest), and
# swings about that.

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)

bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="POSE")
pose = armature.pose.bones
for pb in pose:
    pb.rotation_mode = "QUATERNION"


def turn(degrees, axis_=X):
    return Quaternion(axis_, math.radians(degrees))


def rotate(bone, *turns):
    q = Quaternion()
    for t_ in turns:
        q = q @ t_
    pose[bone].rotation_quaternion = q


def key_action(name, frames, step, posing):
    """Keys `posing(t)` every `step` frames, t running 0 .. 2 pi over the action, last frame included."""
    armature.animation_data_create()
    action = bpy.data.actions.new(name)
    armature.animation_data.action = action
    for f in range(1, frames + 2, step):
        t = 2 * math.pi * (f - 1) / frames
        for pb in pose:
            pb.rotation_quaternion = Quaternion()
            pb.location = Vector()
        posing(t)
        for pb in pose:
            pb.keyframe_insert("rotation_quaternion", frame=f)
            pb.keyframe_insert("location", frame=f)
    track = armature.animation_data.nla_tracks.new()
    track.name = name
    track.strips.new(name, 1, action)
    armature.animation_data.action = None
    return action


def idle(t):
    rotate("Spine", turn(2 + 2 * math.sin(t)))
    rotate("Head", turn(-1 * math.sin(t)), turn(3 * math.sin(t / 2), Y))
    rotate("Tip", turn(4 * math.sin(t + 0.6)))
    rotate("Arm.L", turn(-4 - 2 * math.sin(t), Z))
    rotate("Arm.R", turn(-14))                                         # the hand a little forwards
    rotate("Pole", turn(12))                                           # the pole upright in it
    rotate("Lamp", turn(2 + 4 * math.sin(t - 0.8)), turn(3 * math.sin(t / 2 + 1.0), Y))
    pose["Hips"].location = Vector((0, 0.004 * math.sin(t), 0))


def walk(t):
    s, c = math.sin(t), math.cos(t)
    rotate("Thigh.L", turn(-34 * s))
    rotate("Thigh.R", turn(34 * s))
    rotate("Shin.L", turn(38 * max(0.0, math.sin(t + 1.3)) + 6))
    rotate("Shin.R", turn(38 * max(0.0, math.sin(t + 1.3 + math.pi)) + 6))
    pose["Hips"].location = Vector((0.008 * s, -0.02 + 0.025 * abs(c), 0))
    rotate("Hips", turn(-8 * s, Y), turn(4 * c, Z))
    rotate("Spine", turn(7), turn(12 * s, Y), turn(-3 * c, Z))
    rotate("Head", turn(-4 + 1.2 * math.cos(2 * t)), turn(-10 * s, Y))
    rotate("Arm.L", turn(30 * s), turn(-8, Z))
    rotate("Arm.R", turn(-16 - 8 * s), turn(6, Z))
    rotate("Pole", turn(14 + 6 * s))
    # The lantern swings a moment behind the step: twice a cycle, the bounce's rhythm.
    rotate("Lamp", turn(2 + 2 * s - 14 * math.sin(2 * t - 1.2)), turn(6 * s, Z))
    rotate("Tip", turn(-6 + 10 * math.cos(2 * t - 0.9)), turn(6 * s, Z))


def flare(t):
    """0 .. 0.35 of the way: the pole thrust up overhead; held to 0.7; lowered back to the idle stance."""
    u = t / (2 * math.pi)
    up = min(1.0, u / 0.35) if u < 0.7 else max(0.0, 1 - (u - 0.7) / 0.3)
    up = up * up * (3 - 2 * up)                                        # eased
    rotate("Arm.R", turn(-14 - 150 * up), turn(-10 * up, Z))
    rotate("Pole", turn(12 + 140 * up))                                # turned against the arm: upright
    rotate("Spine", turn(2 - 12 * up))                                 # leaning back to reach high
    rotate("Head", turn(-14 * up))                                     # looking up at the light
    rotate("Arm.L", turn(-20 * up), turn(-35 * up, Z))
    rotate("Tip", turn(-18 * up))
    rotate("Lamp", turn(2 + 10 * up - 20 * up * math.sin(3 * t)))    # still hanging down, swinging
    pose["Hips"].location = Vector((0, 0.02 * up, 0))                 # on tiptoe


ACTIONS = [("Idle", 48, 4, idle), ("Walk", 24, 2, walk), ("Flare", 12, 1, flare)]
for name, frames, step, posing in ACTIONS:
    key_action(name, frames, step, posing)


# --- A contact sheet of the poses, side on (facing left), for checking by eye ---------------------------

TILE = 200


def pose_sheet(path):
    import numpy as np
    shots = []
    for name, frames, step, posing in ACTIONS:
        shots += [(posing, 2 * math.pi * k / 4) for k in range(4)]
    cam_data = bpy.data.cameras.new("Side")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 1.4
    cam = bpy.data.objects.new("Side", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (4, 0, 0.55)
    cam.rotation_euler = (math.radians(90), 0, math.radians(90))
    scene.camera = cam
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = scene.render.resolution_y = TILE
    tiles = []
    tmp = os.path.join(here, "_pose.png")
    armature.animation_data.use_nla = False
    for posing, t in shots:
        for pb in pose:
            pb.rotation_quaternion = Quaternion()
            pb.location = Vector()
        posing(t)
        bpy.context.view_layer.update()
        scene.render.filepath = tmp
        bpy.ops.render.render(write_still=True)
        img = bpy.data.images.load(tmp)
        tiles.append(np.array(img.pixels[:]).reshape(TILE, TILE, 4))
        bpy.data.images.remove(img)
    os.remove(tmp)
    cols = 4
    rows = (len(tiles) + cols - 1) // cols
    sheet = np.ones((rows * TILE, cols * TILE, 4))
    for i, tile in enumerate(tiles):
        r, c_ = divmod(i, cols)
        y0 = (rows - 1 - r) * TILE
        sheet[y0:y0 + TILE, c_ * TILE:(c_ + 1) * TILE] = tile
    out_img = bpy.data.images.new("sheet", cols * TILE, rows * TILE, alpha=True)
    out_img.pixels = sheet.ravel()
    out_img.filepath_raw = path
    out_img.file_format = "PNG"
    out_img.save()
    for pb in pose:
        pb.rotation_quaternion = Quaternion()
        pb.location = Vector()
    armature.animation_data.use_nla = True
    bpy.data.objects.remove(cam)


pose_sheet(os.path.join(here, "lamplighter_poses.png"))
bpy.ops.object.mode_set(mode="OBJECT")

bpy.ops.object.select_all(action="DESELECT")
armature.select_set(True)
body.select_set(True)
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, use_selection=True, export_skins=True,
                          export_animations=True, export_animation_mode="ACTIONS", export_materials="EXPORT",
                          export_image_format="AUTO")
print("lamplighter: wrote %s (%d triangles)" % (out, triangles))
