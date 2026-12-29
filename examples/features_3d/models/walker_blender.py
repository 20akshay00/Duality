# Makes models/walker.glb (3D-14): a box figure on a nine-bone armature with two actions, Walk (a
# one-second cycle) and Idle (two seconds of breathing). Every vertex has one bone, weight 1, as the
# DS draws it. Run with Blender 4.x from this folder:
#
#     blender --background --factory-startup --python walker_blender.py -- walker.glb

import math
import sys

import bmesh
import bpy
from mathutils import Matrix, Quaternion, Vector

out = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 24


def material(name, rgb):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = 1
    return m


MATERIALS = [material("Skin", (0.85, 0.55, 0.4)), material("Shirt", (0.15, 0.3, 0.75)),
             material("Trousers", (0.2, 0.15, 0.1))]
SKIN, SHIRT, TROUSERS = 0, 1, 2

# The armature, standing at the origin, facing -Y (Blender's front: +Z in glTF, towards the camera).
BONES = [  # name, head, tail, parent
    ("Hips", (0, 0, 0.95), (0, 0, 1.05), None),
    ("Spine", (0, 0, 1.05), (0, 0, 1.45), "Hips"),
    ("Head", (0, 0, 1.5), (0, 0, 1.78), "Spine"),
    ("Arm.L", (0.26, 0, 1.42), (0.26, 0, 0.98), "Spine"),
    ("Arm.R", (-0.26, 0, 1.42), (-0.26, 0, 0.98), "Spine"),
    ("Thigh.L", (0.1, 0, 0.92), (0.1, 0, 0.5), "Hips"),
    ("Shin.L", (0.1, 0, 0.5), (0.1, 0, 0.06), "Thigh.L"),
    ("Thigh.R", (-0.1, 0, 0.92), (-0.1, 0, 0.5), "Hips"),
    ("Shin.R", (-0.1, 0, 0.5), (-0.1, 0, 0.06), "Thigh.R"),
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

# The body: boxes, each moved by one bone.
PARTS = [  # bone, centre, size, material
    ("Hips", (0, 0, 0.94), (0.34, 0.2, 0.16), TROUSERS),
    ("Spine", (0, 0, 1.24), (0.4, 0.22, 0.44), SHIRT),
    ("Head", (0, 0, 1.62), (0.24, 0.24, 0.26), SKIN),
    ("Head", (0, -0.13, 1.6), (0.06, 0.04, 0.06), SKIN),  # a nose, to see which way it faces
    ("Arm.L", (0.27, 0, 1.22), (0.1, 0.1, 0.4), SHIRT),
    ("Arm.L", (0.27, 0, 0.97), (0.08, 0.08, 0.1), SKIN),
    ("Arm.R", (-0.27, 0, 1.22), (0.1, 0.1, 0.4), SHIRT),
    ("Arm.R", (-0.27, 0, 0.97), (0.08, 0.08, 0.1), SKIN),
    ("Thigh.L", (0.1, 0, 0.71), (0.14, 0.14, 0.42), TROUSERS),
    ("Shin.L", (0.1, 0, 0.29), (0.12, 0.12, 0.42), TROUSERS),
    ("Shin.L", (0.1, -0.04, 0.04), (0.13, 0.24, 0.08), SKIN),
    ("Thigh.R", (-0.1, 0, 0.71), (0.14, 0.14, 0.42), TROUSERS),
    ("Shin.R", (-0.1, 0, 0.29), (0.12, 0.12, 0.42), TROUSERS),
    ("Shin.R", (-0.1, -0.04, 0.04), (0.13, 0.24, 0.08), SKIN),
]
mesh = bpy.data.meshes.new("Body")
body = bpy.data.objects.new("Body", mesh)
scene.collection.objects.link(body)
for m in MATERIALS:
    mesh.materials.append(m)
bm = bmesh.new()
groups = {}
for bone, centre, size, mat in PARTS:
    before = set(bm.faces)
    made = bmesh.ops.create_cube(bm, size=1.0,
                                 matrix=Matrix.Translation(centre) @ Matrix.Diagonal((*size, 1)))
    for f in bm.faces:
        if f not in before:
            f.material_index = mat
    groups.setdefault(bone, []).extend(made["verts"])
bm.verts.index_update()
indices = {bone: [v.index for v in verts] for bone, verts in groups.items()}
bm.to_mesh(mesh)
bm.free()
for bone, vertex_indices in indices.items():
    body.vertex_groups.new(name=bone).add(vertex_indices, 1.0, "REPLACE")
body.parent = armature
body.modifiers.new("Armature", "ARMATURE").object = armature

# The actions: rotations about each bone's own x axis (for the hanging limbs: forward and back).
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="POSE")
pose = armature.pose.bones
for p in pose:
    p.rotation_mode = "QUATERNION"


def turn(degrees):
    return Quaternion((1, 0, 0), math.radians(degrees))


def key_action(name, frames, step, posing):
    armature.animation_data_create()
    action = bpy.data.actions.new(name)
    armature.animation_data.action = action
    for f in range(1, frames + 2, step):
        t = 2 * math.pi * (f - 1) / frames  # one cycle over the action
        for p in pose:
            p.rotation_quaternion = Quaternion()
            p.location = Vector()
        posing(t)
        for p in pose:
            p.keyframe_insert("rotation_quaternion", frame=f)
            p.keyframe_insert("location", frame=f)
    track = armature.animation_data.nla_tracks.new()
    track.name = name
    track.strips.new(name, 1, action)
    armature.animation_data.action = None


def walk(t):
    s = math.sin(t)
    pose["Thigh.L"].rotation_quaternion = turn(-32 * s)
    pose["Thigh.R"].rotation_quaternion = turn(32 * s)
    pose["Shin.L"].rotation_quaternion = turn(30 * max(0.0, math.sin(t + 1.2)) + 5)
    pose["Shin.R"].rotation_quaternion = turn(30 * max(0.0, math.sin(t + 1.2 + math.pi)) + 5)
    pose["Arm.L"].rotation_quaternion = turn(28 * s)
    pose["Arm.R"].rotation_quaternion = turn(-28 * s)
    pose["Hips"].location = Vector((0, 0.035 * math.cos(2 * t), 0))  # the hips bone points up: its y is up
    pose["Spine"].rotation_quaternion = Quaternion((0, 1, 0), math.radians(6 * s))
    pose["Head"].rotation_quaternion = Quaternion((0, 1, 0), math.radians(-6 * s))


def idle(t):
    pose["Spine"].rotation_quaternion = turn(3 * math.sin(t))
    pose["Head"].rotation_quaternion = turn(-2 * math.sin(t)) @ Quaternion((0, 1, 0), math.radians(8 * math.sin(t / 2)))
    pose["Arm.L"].rotation_quaternion = Quaternion((0, 1, 0), math.radians(4 + 2 * math.sin(t)))
    pose["Arm.R"].rotation_quaternion = Quaternion((0, 1, 0), math.radians(-4 - 2 * math.sin(t)))


key_action("Walk", 24, 3, walk)
key_action("Idle", 48, 6, idle)
bpy.ops.object.mode_set(mode="OBJECT")

bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, export_skins=True,
                          export_animations=True, export_animation_mode="ACTIONS", export_materials="EXPORT")
