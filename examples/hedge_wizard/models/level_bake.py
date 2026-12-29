# The steps from a Level's parts to the .glb the game loads, in the order a level script calls them:
# join_and_unwrap, share_texture, bake_level (then the cards: level_cards.bake_card_light), preview_render,
# show_baked, collision_object + check_collision, export_glb. The light is lighting.py's, by mood.

import math
import os

import bpy
from mathutils import Vector

import lighting


def triangles(obj):
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def join_and_unwrap(parts, name):
    """Joins the parts into one flat-shaded object and gives every face its place in one texture (smart
    UV projection)."""
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    obj.data.name = name
    bpy.ops.object.shade_flat()
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.delete_loose()
    bpy.ops.mesh.select_all(action="SELECT")              # (deleting cleared the selection: without this the
    #                                                       projection unwraps nothing and the bake is black)
    # Islands at least 8 texels apart at 512: a Compressed4x4 block (4 x 4 texels) never spans two of them.
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.02, area_weight=0.0)
    bpy.ops.object.mode_set(mode="OBJECT")
    return obj


def share_texture(obj, weight_of):
    """Less of the texture for faces seen less: scales each face's coordinates about the origin by
    weight_of(material_name, polygon) (faces of one island scale alike, so islands stay whole), then packs
    again, which keeps the sizes' proportions while filling the square. Weigh by material and position:
    a per-face attribute set on each part doesn't survive the join (every value reads back 0)."""
    slots = [m.name for m in obj.data.materials]
    uv_layer = obj.data.uv_layers.active.data
    for poly in obj.data.polygons:
        w = weight_of(slots[poly.material_index], poly)
        for li in poly.loop_indices:
            uv_layer[li].uv = uv_layer[li].uv * w
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(rotate=True, margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")


def bake_level(obj, materials, mood, size, samples, path):
    """Cycles bakes the mood's light (and the glows' emission) on every material into one size x size
    image, saved at `path`. Everything else in the scene (cards, other parts) casts its shadow into it.
    Returns the image."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.view_settings.view_transform = "Standard"       # the bake's colours are written as they are
    lighting.add_bake_light(scene, mood)

    stem = os.path.splitext(os.path.basename(path))[0]
    baked = bpy.data.images.new(stem, size, size, alpha=False)
    for m in materials:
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
    bake.use_pass_emit = True                             # glows go into the texture at full colour
    bake.margin = 8
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.bake(type="COMBINED")
    baked.filepath_raw = path
    baked.file_format = "PNG"
    baked.save()
    return baked


def preview_render(path, look_at, pitch_degrees, distance, fov_degrees=55, samples=128):
    """Cycles' own picture at the DS's size (256 x 192) from a camera `distance` m from `look_at`, looking
    along +y and tilted down `pitch_degrees`: to compare by eye with the game's view (Camera3D's numbers)."""
    scene = bpy.context.scene
    cam_data = bpy.data.cameras.new("View")
    cam_data.sensor_fit = "VERTICAL"
    cam_data.angle = math.radians(fov_degrees)
    cam = bpy.data.objects.new("View", cam_data)
    scene.collection.objects.link(cam)
    look_at, pitch = Vector(look_at), math.radians(pitch_degrees)
    cam.location = look_at + Vector((0, -distance * math.cos(pitch), distance * math.sin(pitch)))
    cam.rotation_euler = (look_at - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    scene.render.resolution_x, scene.render.resolution_y = 256, 192
    scene.render.filepath = path
    scene.cycles.samples = samples
    bpy.ops.render.render(write_still=True)


def show_baked(obj, image, name):
    """Replaces the object's materials with one that shows the baked image, unlit, nearest-texel, culling
    back faces (glTF: not double-sided, so the DS culls them)."""
    lit = bpy.data.materials.new(name)
    lit.use_nodes = True
    lit.use_backface_culling = True
    nodes = lit.node_tree.nodes
    nodes.clear()
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.interpolation = "Closest"
    lit.node_tree.links.new(tex.outputs["Color"], nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    obj.data.materials.clear()
    obj.data.materials.append(lit)
    for p in obj.data.polygons:
        p.material_index = 0


def collision_object(level, name):
    """The Level's collision mesh as an object named NAME-colonly (the converter makes it collision only)."""
    mesh = bpy.data.meshes.new(name + "-colonly")
    level.collision.to_mesh(mesh)
    level.collision.free()
    obj = bpy.data.objects.new(name + "-colonly", mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def most_triangles_near_a_body(mesh, cell, area_radius, radius=0.3, move=0.1):
    """The most collision triangles a body could have near it anywhere within area_radius + 0.5 m of the
    middle: the engine takes 48 (core/math/geometry/collision_mesh.cpp). The converter files triangles in
    columns of `cell` metres on the ground plane (asset_pipeline/models/collision_mesh_builder.h: 0.5 to
    8 m, its choice) and a body gets every triangle in the columns its capsule and one frame's move touch,
    at any height."""
    columns = []
    for p in mesh.polygons:
        pts = [mesh.vertices[i].co for i in p.vertices]
        lo = [math.floor(min(v[k] for v in pts) / cell) for k in range(2)]
        hi = [math.floor(max(v[k] for v in pts) / cell) for k in range(2)]
        columns.append((lo, hi, len(pts) - 2))
    worst, where = 0, None
    reach = radius + move
    extent = int(round((area_radius + 0.5) * 10))
    steps = [i * 0.1 for i in range(-extent, extent + 1)]
    for x in steps:
        for y in steps:
            if math.hypot(x, y) > area_radius + 0.5:
                continue
            q_lo = [math.floor((x - reach) / cell), math.floor((y - reach) / cell)]
            q_hi = [math.floor((x + reach) / cell), math.floor((y + reach) / cell)]
            count = sum(n for lo, hi, n in columns if all(lo[k] <= q_hi[k] and hi[k] >= q_lo[k] for k in range(2)))
            if count > worst:
                worst, where = count, (round(x, 1), round(y, 1))
    return worst, where


def check_collision(obj, area_radius, label):
    """Prints the collision mesh's size and its densest spot, and stops the script if a body could meet
    more than the engine's 48 triangles there."""
    print("%s: collision %d triangles" % (label, triangles(obj)))
    for cell in (0.5, 1.0):
        worst, where = most_triangles_near_a_body(obj.data, cell, area_radius)
        print("%s: at most %d collision triangles near a body with %.1f m cells (the engine takes 48), at %s"
              % (label, worst, cell, where))
        if worst > 48:
            raise SystemExit("%s: the collision mesh is too dense near %s" % (label, where))


def export_glb(objs, path):
    """The objects into one .glb, z up turned to the game's y up, with materials, images and vertex colours."""
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objs:
        obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, use_selection=True,
                              export_materials="EXPORT", export_image_format="AUTO",
                              export_vertex_color="MATERIAL")
