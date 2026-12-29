# Makes models/wizard.glb (3D-20 R1, examples/hedge_wizard): the player, a small big-headed wizard, about 1 m to
# the hat's tip (examples/hilltop's wizard_blender.py, reshaped). The head is a third of the height, as
# in cartoon figures: it carries the face at DS size. A bell-shaped robe of bright cobalt with gold trim,
# a wide hat with a bent tip and gold stars, big sleeves, chunky boots, a satchel, and a staff as tall as
# the wizard whose crystal glows (its own material, "Glow": an unlit-looking emission colour, so the
# scene's light doesn't dim it).
#
# Like the walking demo's figure (examples/features_3d, walker_blender.py) every part follows one bone, weight 1,
# as the DS draws it: eleven bones. Seven actions: Idle (two seconds of breathing), Walk (a one-second cycle
# with hip sway, a counter-twist, bounce, and the robe and hat swinging), Rise and Fall (one pose each, held
# in the air going up and coming down; the game blends between them at the top), Land (a third of a
# second: a crouch eased back to standing; played once), CastStart (a third of a second: the staff raised overhead, then thrust forwards; played once) and Cast
# (the stance held: braced, leaning in, the staff and hat stirring a little). Also written:
# wizard_poses.png, a side view of every action's key poses, to check them by eye.
#
# The look: the parts' colours and detail (fabric streaks, trim, stars, the face) come from materials
# baked by Cycles into one 128 x 128 texture, lit only by an even white sky, so the bake holds the colour
# and the shade in folds and under the hat (ambient occlusion), no sun. The game lights the model with the
# scene's DirectionalLight3D as it moves, so it walks into shade as the level does.
#
#     blender --background --factory-startup --python wizard_blender.py -- wizard.glb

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


def band(t, value, lo, hi, soft=0.004):
    """1 between lo and hi along `value`, 0 outside."""
    up = node(t, "ShaderNodeMapRange", Value=value, **{"From Min": lo - soft, "From Max": lo + soft})
    down = node(t, "ShaderNodeMapRange", Value=value, **{"From Min": hi + soft, "From Max": hi - soft})
    return _times(t, up.outputs[0], down.outputs[0])


def _times(t, a, b):
    n = t.nodes.new("ShaderNodeMath")
    n.operation = "MULTIPLY"
    t.links.new(a, n.inputs[0])
    t.links.new(b, n.inputs[1])
    return n.outputs[0]


def axis(t, coord, k):
    return node(t, "ShaderNodeSeparateXYZ", Vector=coord).outputs[k]


def cloth(colour, trim_from=None, trim_to=None):
    """Robe cloth: the colour, streaked by folds (stretched noise), and optionally a gold trim band
    between two heights (object space: metres above the feet)."""
    def build(t, coord):
        stretched = node(t, "ShaderNodeMapping", Vector=coord, Scale=(9.0, 9.0, 1.2)).outputs[0]
        folds = node(t, "ShaderNodeTexNoise", Vector=stretched, Scale=1.0, Detail=3.0).outputs["Fac"]
        shade = node(t, "ShaderNodeMapRange", Value=folds, **{"From Min": 0.3, "From Max": 0.7,
                                                              "To Min": 0.65, "To Max": 1.15}).outputs[0]
        dark = tuple(c * 0.6 for c in colour)
        base = mix(t, shade, (*dark, 1), (*colour, 1))
        if trim_from is None:
            return base
        wear = node(t, "ShaderNodeTexNoise", Vector=coord, Scale=30.0).outputs["Fac"]
        gold = mix(t, wear, (0.55, 0.38, 0.10, 1), (0.85, 0.65, 0.22, 1))
        return mix(t, band(t, axis(t, coord, 2), trim_from, trim_to), base, gold)
    return build


def flat(colour, grain=0.0, scale=20.0):
    def build(t, coord):
        if not grain:
            return _rgb(t, colour)
        n = node(t, "ShaderNodeTexNoise", Vector=coord, Scale=scale, Detail=4.0).outputs["Fac"]
        return mix(t, n, (*[c * (1 - grain) for c in colour], 1), (*[min(1, c * (1 + grain)) for c in colour], 1))
    return build


def _rgb(t, colour):
    n = t.nodes.new("ShaderNodeRGB")
    n.outputs[0].default_value = (*colour, 1)
    return n.outputs[0]


def skin(t, coord):
    """Skin, with two dark eyes on the face (the head faces -y) and a little blush below them."""
    x, y, z = (axis(t, coord, k) for k in range(3))
    # Big eyes, as the head is big: tall ovals' worth of texels at the DS's 128 x 128.
    front = node(t, "ShaderNodeMapRange", Value=y, **{"From Min": -0.09, "From Max": -0.14}).outputs[0]
    eye_height = band(t, z, 0.555, 0.615)
    sideways = _abs(t, x)
    eye_cols = band(t, sideways, 0.04, 0.085)
    eyes = _times(t, _times(t, front, eye_height), eye_cols)
    face = mix(t, _times(t, _times(t, front, band(t, z, 0.51, 0.545)), band(t, sideways, 0.05, 0.11)),
               (1.0, 0.66, 0.46, 1), (1.0, 0.42, 0.40, 1))
    return mix(t, eyes, face, (0.08, 0.05, 0.05, 1))


def _abs(t, v):
    n = t.nodes.new("ShaderNodeMath")
    n.operation = "ABSOLUTE"
    t.links.new(v, n.inputs[0])
    return n.outputs[0]


def hat(t, coord):
    """The hat's blue with a gold band at its base and gold stars above it."""
    base = cloth(BLUE)(t, coord)
    with_band = mix(t, band(t, axis(t, coord, 2), 0.715, 0.745), base, (1.0, 0.72, 0.05, 1))
    stars = node(t, "ShaderNodeTexVoronoi", Vector=coord, Scale=18.0).outputs["Distance"]
    star = node(t, "ShaderNodeMapRange", Value=stars, **{"From Min": 0.10, "From Max": 0.06}).outputs[0]
    return mix(t, _times(t, star, band(t, axis(t, coord, 2), 0.76, 1.0)), with_band, (1.0, 0.86, 0.15, 1))


BLUE = (0.03, 0.16, 0.88)                 # saturated: the bake keeps colours as they are (Standard view)
MATERIALS = {
    "robe": material("Robe", cloth(BLUE, 0.08, 0.12)),             # gold trim at the hem
    "torso": material("Torso", cloth(BLUE, 0.29, 0.32)),           # the belt at the waist
    "sleeve": material("Sleeve", cloth(BLUE)),
    "hat": material("Hat", hat),
    "skin": material("Skin", skin),
    "hair": material("Hair", flat((0.92, 0.30, 0.03), 0.25, 40.0)),  # ginger
    "leather": material("Leather", flat((0.58, 0.24, 0.05), 0.25, 25.0)),
    "trousers": material("Trousers", flat((0.50, 0.10, 0.55), 0.2)),
    "wood": material("Wood", flat((0.62, 0.34, 0.10), 0.35, 12.0)),
    "crystal": material("Crystal", flat((0.55, 1.0, 0.95))),
}
ORDER = list(MATERIALS)


# --- The armature -----------------------------------------------------------------------------------
# Standing at the origin, facing -y (Blender's front: +z in glTF, towards a camera behind the player in the
# scene, which turns the model 180 degrees).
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
    ("Hat", (0, 0, 0.70), (0, 0, 0.92), "Head"),
    # The staff turns in the hand: casting holds the hand out and the staff's top forwards, which one bone
    # for arm and staff can't (raising the hand forwards would swing the top backwards).
    ("Staff", (-0.12, -0.03, 0.24), (-0.12, -0.03, 0.6), "Arm.R"),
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
flat_faces = set()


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


def box(bone, mat, centre, size, turn=0.0):
    before = set(bm.faces)
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation(centre) @ Matrix.Rotation(math.radians(turn), 4, "X")
                          @ Matrix.Diagonal((*size, 1)))
    return claim(bone, mat, before)


def ball(bone, mat, centre, radius, segments=6, rings=4):
    before = set(bm.faces)
    bmesh.ops.create_uvsphere(bm, u_segments=segments, v_segments=rings, radius=radius,
                              matrix=Matrix.Translation(centre))
    return claim(bone, mat, before)


# Legs: short and stubby, chunky boots (4 sides, squashed long), mostly hidden by the robe.
for side, bone_t, bone_s in ((1, "Thigh.L", "Shin.L"), (-1, "Thigh.R", "Shin.R")):
    x = 0.055 * side
    frustum(bone_t, "trousers", x, 0, 0.13, 0.22, 0.04, 0.045, 4, caps=(False, False))
    frustum(bone_s, "trousers", x, 0, 0.05, 0.13, 0.035, 0.04, 4, caps=(False, False))
    frustum(bone_s, "leather", x, -0.025, 0.0, 0.07, 0.065, 0.05, 4, caps=(False, False), squash=1.5)
# The robe: a bell to just above the boots, the torso above, gold trim at the hem and a belt.
frustum("Hips", "robe", 0, 0, 0.08, 0.30, 0.18, 0.11, 8, caps=(False, False))
frustum("Spine", "torso", 0, 0, 0.29, 0.44, 0.11, 0.09, 8, caps=(False, True))
box("Spine", "leather", (0.10, 0.07, 0.22), (0.06, 0.09, 0.08))                  # the satchel at the hip
# Head: a third of the height; a face, hair showing under the hat, and a wide hat with a bent tip.
flat_faces.update(ball("Head", "skin", (0, 0, 0.58), 0.17, segments=8, rings=4))
frustum("Head", "hair", 0, 0.01, 0.64, 0.71, 0.172, 0.176, 6, caps=(False, False))
frustum("Hat", "hat", 0, 0, 0.69, 0.72, 0.27, 0.25, 8, caps=(False, True))     # the brim, seen from above
frustum("Hat", "hat", 0, 0, 0.72, 0.86, 0.16, 0.10, 8, caps=(False, False))
tip = frustum("Hat", "hat", 0, 0, 0.86, 1.02, 0.10, 0.0, 6, caps=(False, False))
for v in {v for f in tip for v in f.verts}:                                     # bend the tip backwards
    if v.co.z > 0.98:
        v.co.y += 0.09
        v.co.z -= 0.03
# Arms: wide sleeves, hands; the staff in the right hand, the crystal on top.
for side, bone in ((1, "Arm.L"), (-1, "Arm.R")):
    x = 0.12 * side
    frustum(bone, "sleeve", x, 0, 0.28, 0.40, 0.065, 0.04, 6, caps=(False, False))
    frustum(bone, "skin", x, 0, 0.22, 0.28, 0.0, 0.035, 4, caps=(False, False))  # a hand: 4 triangles
frustum("Staff", "wood", -0.12, -0.03, 0.02, 0.62, 0.015, 0.018, 4, caps=(False, False))
crystal = frustum("Staff", "crystal", -0.12, -0.03, 0.62, 0.67, 0.0, 0.04, 4, caps=(False, False)) + \
    frustum("Staff", "crystal", -0.12, -0.03, 0.67, 0.76, 0.04, 0.0, 4, caps=(False, False))
flat_faces.update(crystal)
# Lean the staff and crystal outwards (to -x, the right hand's side), so the top clears the hat's wide brim
# in every pose: STAFF_LEAN metres out per metre up from the hand.
STAFF_LEAN = 0.4
for f in [f for f in bm.faces if f.material_index in (ORDER.index("wood"), ORDER.index("crystal"))]:
    for v in f.verts:
        v.tag = True
for v in [v for v in bm.verts if v.tag]:
    v.co.x -= STAFF_LEAN * (v.co.z - 0.24)
    v.tag = False

bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
bm.normal_update()
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
bm.verts.index_update()
indices = {bone: [v.index for v in verts if v.is_valid] for bone, verts in groups.items()}
mesh = bpy.data.meshes.new("Wizard")
bm.to_mesh(mesh)
bm.free()
for m in MATERIALS.values():
    mesh.materials.append(m)
for p in mesh.polygons:
    p.use_smooth = True
body = bpy.data.objects.new("Wizard", mesh)
scene.collection.objects.link(body)
for bone, vertex_indices in indices.items():
    body.vertex_groups.new(name=bone).add(vertex_indices, 1.0, "REPLACE")
body.parent = armature
body.modifiers.new("Armature", "ARMATURE").object = armature
triangles = sum(len(p.vertices) - 2 for p in mesh.polygons)
print("wizard: %d triangles" % triangles)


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
baked = bpy.data.images.new("wizard", TEXTURE_SIZE, TEXTURE_SIZE, alpha=False)
for m in MATERIALS.values():
    n = m.node_tree.nodes.new("ShaderNodeTexImage")
    n.image = baked
    for other in m.node_tree.nodes:
        other.select = False
    n.select = True
    m.node_tree.nodes.active = n
scene.render.bake.margin = 4
bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT", "COLOR"})
baked.filepath_raw = os.path.join(here, "wizard.png")
baked.file_format = "PNG"
baked.save()


# --- The model the game gets: one lit material showing the texture -----------------------------------

final = bpy.data.materials.new("Wizard")
final.use_nodes = True
final.use_backface_culling = True
p = final.node_tree.nodes["Principled BSDF"]
p.inputs["Roughness"].default_value = 1.0
tex = final.node_tree.nodes.new("ShaderNodeTexImage")
tex.image = baked
tex.interpolation = "Closest"
final.node_tree.links.new(tex.outputs["Color"], p.inputs["Base Color"])
# The crystal: no texture, its colour as emission (the DS's material emission), so it stays bright in the
# shade as a glowing thing should. A Particles3D glow on the staff's bone adds the halo
# (scenes/play.scene.json).
GLOW_COLOUR = (0.45, 1.0, 0.9, 1)
glow = bpy.data.materials.new("Glow")
glow.use_nodes = True
glow.use_backface_culling = True
gp = glow.node_tree.nodes["Principled BSDF"]
gp.inputs["Base Color"].default_value = GLOW_COLOUR
gp.inputs["Emission Color"].default_value = GLOW_COLOUR
gp.inputs["Emission Strength"].default_value = 1.0
crystal_index = ORDER.index("crystal")
glowing = [poly.material_index == crystal_index for poly in mesh.polygons]
mesh.materials.clear()
mesh.materials.append(final)
mesh.materials.append(glow)
for poly, lit_up in zip(mesh.polygons, glowing):
    poly.material_index = 1 if lit_up else 0


# --- The actions --------------------------------------------------------------------------------------
# Pose rotations are in each bone's own axes. For these bones (all straight up or down, no roll) the x
# axis is Blender's +x for every bone: turn(a) about x swings a bone hanging down (arm, thigh) backwards
# for a > 0 and forwards for a < 0, and tips a bone pointing up (spine, head, hat, staff) forwards for
# a > 0. The z axis swings a hanging arm sideways: turn(-a, Z) takes the left arm out, turn(a, Z) the
# right. The y axis runs along the bone: a twist. The hips bone points up, so its location's y is up.

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)

bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="POSE")
pose = armature.pose.bones
for pb in pose:
    pb.rotation_mode = "QUATERNION"
for name in ("Spine", "Arm.R", "Thigh.L", "Staff"):
    m = armature.data.bones[name].matrix_local.to_3x3()
    print("wizard: bone %s x axis %s" % (name, tuple(round(c, 2) for c in m.col[0])))


def turn(degrees, axis_=X):
    return Quaternion(axis_, math.radians(degrees))


def rotate(bone, *turns):
    q = Quaternion()
    for t_ in turns:
        q = q @ t_
    pose[bone].rotation_quaternion = q


def key_action(name, frames, step, posing):
    """Keys `posing(t)` every `step` frames, t running 0 .. 2 pi over the action (a cycle), last frame
    included."""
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
    rotate("Head", turn(-1 * math.sin(t)), turn(3 * math.sin(t / 2), Y))   # a big head: small moves
    rotate("Hat", turn(3 * math.sin(t + 0.6)))
    rotate("Arm.L", turn(-4 - 2 * math.sin(t), Z))
    rotate("Arm.R", turn(-12))                                         # the hand a little forwards
    rotate("Staff", turn(12))                                          # the staff upright in it
    pose["Hips"].location = Vector((0, 0.004 * math.sin(t), 0))


def walk(t):
    s, c = math.sin(t), math.cos(t)
    rotate("Thigh.L", turn(-32 * s))
    rotate("Thigh.R", turn(32 * s))
    # The knee bends as the leg swings through, and stays a little bent.
    rotate("Shin.L", turn(38 * max(0.0, math.sin(t + 1.3)) + 6))
    rotate("Shin.R", turn(38 * max(0.0, math.sin(t + 1.3 + math.pi)) + 6))
    # Hips: a bounce twice a step, a sway towards the standing leg, a twist with the stride.
    pose["Hips"].location = Vector((0.008 * s, -0.02 + 0.025 * abs(c), 0))
    rotate("Hips", turn(-8 * s, Y), turn(4 * c, Z))
    # The body twists against the hips and leans a little into the walk; the head keeps looking ahead.
    rotate("Spine", turn(7), turn(14 * s, Y), turn(-3 * c, Z))
    # The head undoes most of the body's twist and bob: on a head this big, small turns show.
    rotate("Head", turn(-4 + 1.2 * math.cos(2 * t)), turn(-11 * s, Y))
    rotate("Arm.L", turn(30 * s), turn(-8, Z))
    rotate("Arm.R", turn(-14 - 12 * s), turn(6, Z))
    rotate("Staff", turn(14 + 8 * s))                                  # the staff stays nearly upright
    rotate("Hat", turn(-4 + 5 * math.cos(2 * t - 0.9)), turn(3 * s, Z))  # bobbing a moment behind


def rise(t):
    """Going up: one knee tucked, arms flung up, the hat blown back."""
    rotate("Thigh.L", turn(-50))
    rotate("Shin.L", turn(75))
    rotate("Thigh.R", turn(-10))
    rotate("Shin.R", turn(45))
    rotate("Spine", turn(-4))
    rotate("Arm.L", turn(-35), turn(-55, Z))
    rotate("Arm.R", turn(-60), turn(25, Z))
    rotate("Staff", turn(60))
    rotate("Hat", turn(-15))                                            # blown back


def fall(t):
    """Coming down: legs reaching for the ground, arms out for balance, the hat lifted forwards."""
    rotate("Thigh.L", turn(-22))
    rotate("Shin.L", turn(18))
    rotate("Thigh.R", turn(8))
    rotate("Shin.R", turn(28))
    rotate("Spine", turn(5))
    rotate("Arm.L", turn(-10), turn(-80, Z))
    rotate("Arm.R", turn(-40), turn(50, Z))
    rotate("Staff", turn(30))
    rotate("Hat", turn(12))                                             # the air pushes it up and over


def land(t):
    """A crouch on touching down, eased back to standing over the action (played once)."""
    u = t / (2 * math.pi)
    k = (1 - u) ** 2                                                    # deepest at the start
    pose["Hips"].location = Vector((0, -0.07 * k, 0))
    for side in ("L", "R"):
        rotate("Thigh." + side, turn(-42 * k))
        rotate("Shin." + side, turn(80 * k))
    rotate("Spine", turn(14 * k))
    rotate("Arm.L", turn(-15 * k), turn(-30 * k, Z))
    rotate("Arm.R", turn(-30 * k), turn(20 * k, Z))
    rotate("Hat", turn(14 * k))                                         # squashed forwards


def lerp(a, b, u):
    return a + (b - a) * u


def cast_stance(t, strength=1.0):
    """The held cast: braced, leaning in, the hand out and the staff's top forwards, pulsing."""
    pulse = math.sin(2 * t)
    k = strength
    rotate("Thigh.L", turn(-28 * k))
    rotate("Shin.L", turn(18 * k))
    rotate("Thigh.R", turn(18 * k))
    rotate("Shin.R", turn(14 * k))
    pose["Hips"].location = Vector((0, -0.03 * k, 0))
    # Held steady (owner: the first version wobbled too much): small movements only.
    rotate("Hips", turn(1.5 * k * math.sin(4 * t), Z))                  # the robe stirs
    rotate("Spine", turn(14 * k + 0.7 * pulse), turn(-12 * k, Y))
    rotate("Head", turn(-10 * k))
    rotate("Arm.R", turn(-78 * k - 2 * pulse))                          # the hand out at shoulder height
    rotate("Staff", turn(150 * k + 2.5 * pulse))                        # the top forwards and a little up
    rotate("Arm.L", turn(-30 * k), turn(-50 * k, Z))                    # the free arm out for balance
    rotate("Hat", turn(-10 * k + 3 * math.sin(4 * t + 0.5)))            # streaming back, fluttering


def cast_start(t):
    """0 .. 0.6 of the way: the staff swung up overhead; then thrust into the stance."""
    u = t / (2 * math.pi)
    if u < 0.6:
        w = u / 0.6
        rotate("Arm.R", turn(lerp(-12, -165, w)))                       # the arm up
        rotate("Staff", turn(lerp(12, 150, w)))                         # the staff above the head
        rotate("Spine", turn(lerp(0, -10, w)))                          # leaning back to swing
        rotate("Arm.L", turn(lerp(0, -30, w)), turn(lerp(0, -50, w), Z))
        rotate("Hat", turn(lerp(0, 10, w)))
    else:
        w = (u - 0.6) / 0.4
        cast_stance(0.0, 1.0)
        rotate("Arm.R", turn(lerp(-165, -78, w)))
        rotate("Spine", turn(lerp(-10, 14, w)), turn(-12 * w, Y))


def cast(t):
    cast_stance(t)


ACTIONS = [("Idle", 48, 4, idle), ("Walk", 24, 2, walk), ("Rise", 2, 1, rise), ("Fall", 2, 1, fall),
           ("Land", 8, 1, land), ("CastStart", 8, 1, cast_start), ("Cast", 24, 2, cast)]
HELD_POSES = ("Rise", "Fall")                           # one pose each: one tile in the contact sheet
for name, frames, step, posing in ACTIONS:
    key_action(name, frames, step, posing)


# --- A contact sheet of the poses, side on (the wizard faces left), for checking by eye ----------------

TILE = 200


def pose_sheet(path):
    import numpy as np
    shots = []                                          # (posing, t)
    for name, frames, step, posing in ACTIONS:
        count = 1 if name in HELD_POSES else 4
        shots += [(posing, 2 * math.pi * k / count) for k in range(count)]
    cam_data = bpy.data.cameras.new("Side")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 1.4
    cam = bpy.data.objects.new("Side", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (4, 0, 0.5)
    cam.rotation_euler = (math.radians(90), 0, math.radians(90))
    scene.camera = cam
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = scene.render.resolution_y = TILE
    tiles = []
    tmp = os.path.join(here, "_pose.png")
    armature.animation_data.use_nla = False             # or the actions' tracks override the poses set here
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
    cols = 6
    rows = (len(tiles) + cols - 1) // cols
    sheet = np.ones((rows * TILE, cols * TILE, 4))
    for i, tile in enumerate(tiles):
        r, c_ = divmod(i, cols)
        y0 = (rows - 1 - r) * TILE                      # Blender's pixels run bottom to top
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


pose_sheet(os.path.join(here, "wizard_poses.png"))
bpy.ops.object.mode_set(mode="OBJECT")

bpy.ops.object.select_all(action="DESELECT")
armature.select_set(True)
body.select_set(True)
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, use_selection=True, export_skins=True,
                          export_animations=True, export_animation_mode="ACTIONS", export_materials="EXPORT",
                          export_image_format="AUTO")
print("wizard: wrote %s (%d triangles)" % (out, triangles))
