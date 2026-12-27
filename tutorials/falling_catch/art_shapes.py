"""Shapes and materials for the falling-catch tutorial's art. Imported by make_art.py, inside Blender.

Backgrounds are placed in pixels: the world is one picture, 256 wide and 448 tall (the top screen,
the 64 hidden behind the hinge, the bottom screen), and at(px, py, depth) is the point that lands on
that pixel at that depth. Depth 0 is where the cart runs, larger is further away.
"""
import math
import random

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

UNIT = 32.0                       # pixels to a Blender unit, at depth 0
CAMERA = Vector((0.0, -20.0, 6.0))
HAZE = (0.030, 0.105, 0.135)      # what far rock fades towards


def at(px, py, depth=0.0):
    on_plane = Vector(((px - 128.0) / UNIT, 0.0, (224.0 - py) / UNIT))
    return CAMERA + (on_plane - CAMERA) * ((depth - CAMERA.y) / -CAMERA.y)


# --- materials ---------------------------------------------------------------------------------
def material(name, colours, scale=0.8, rough=1.0, metal=0.0, shine=0.0, haze=True, glow=0.0,
             stretch=(1, 1, 1)):
    """Flat patches of the colours (dark to light) over large noise, fading into the haze with distance."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = rough
    p.inputs["Metallic"].default_value = metal
    p.inputs["Specular IOR Level"].default_value = shine
    if len(colours) == 1:
        p.inputs["Base Color"].default_value = (*colours[0], 1)
        p.inputs["Emission Color"].default_value = (*colours[0], 1)
    else:
        coord = t.nodes.new("ShaderNodeTexCoord")
        n = t.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = 1.5
        move = t.nodes.new("ShaderNodeMapping")
        move.inputs["Scale"].default_value = stretch
        t.links.new(coord.outputs["Object"], move.inputs["Vector"])
        t.links.new(move.outputs["Vector"], n.inputs["Vector"])
        r = t.nodes.new("ShaderNodeValToRGB")
        r.color_ramp.interpolation = "CONSTANT"
        while len(r.color_ramp.elements) < len(colours):
            r.color_ramp.elements.new(0.5)
        for i, colour in enumerate(colours):  # noise stays near 0.5: spread the steps over 0.38..0.62
            r.color_ramp.elements[i].position = 0.0 if i == 0 else 0.38 + 0.24 * i / len(colours)
            r.color_ramp.elements[i].color = (*colour, 1)
        t.links.new(n.outputs["Fac"], r.inputs["Fac"])
        t.links.new(r.outputs["Color"], p.inputs["Base Color"])
        t.links.new(r.outputs["Color"], p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = glow
    if haze:
        depth = t.nodes.new("ShaderNodeCameraData")
        fade = t.nodes.new("ShaderNodeMapRange")
        fade.inputs["From Min"].default_value = 22.0
        fade.inputs["From Max"].default_value = 40.0
        fade.inputs["To Max"].default_value = 0.8
        t.links.new(depth.outputs["View Z Depth"], fade.inputs["Value"])
        air = t.nodes.new("ShaderNodeEmission")
        air.inputs["Color"].default_value = (*HAZE, 1)
        mix = t.nodes.new("ShaderNodeMixShader")
        t.links.new(fade.outputs["Result"], mix.inputs[0])
        t.links.new(p.outputs[0], mix.inputs[1])
        t.links.new(air.outputs[0], mix.inputs[2])
        t.links.new(mix.outputs[0], t.nodes["Material Output"].inputs["Surface"])
    return m


def lava_material(stretch, bright=0.0):
    """Bright streaks between darker crust, giving light. stretch: the noise's scale along x, y, z;
    bright: above 0 for more of the light colours, below for more crust."""
    m = bpy.data.materials.new("lava")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.remove(t.nodes["Principled BSDF"])
    coord = t.nodes.new("ShaderNodeTexCoord")
    move = t.nodes.new("ShaderNodeMapping")
    move.inputs["Scale"].default_value = stretch
    n = t.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = 1.0
    r = t.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.interpolation = "CONSTANT"
    steps = [(0.0, (0.42, 0.03, 0.01)), (0.41, (0.80, 0.10, 0.01)), (0.48, (1.0, 0.27, 0.02)),
             (0.55, (1.0, 0.52, 0.06)), (0.63, (1.0, 0.84, 0.32))]
    while len(r.color_ramp.elements) < len(steps):
        r.color_ramp.elements.new(0.5)
    for e, (pos, colour) in zip(r.color_ramp.elements, steps):
        e.position, e.color = max(pos - bright, 0.0), (*colour, 1)
    e = t.nodes.new("ShaderNodeEmission")
    e.inputs["Strength"].default_value = 1.0
    t.links.new(coord.outputs["Object"], move.inputs["Vector"])
    t.links.new(move.outputs["Vector"], n.inputs["Vector"])
    t.links.new(n.outputs["Fac"], r.inputs["Fac"])
    t.links.new(r.outputs["Color"], e.inputs["Color"])
    t.links.new(e.outputs[0], t.nodes["Material Output"].inputs["Surface"])
    return m


def flame_material():
    """Yellow where it faces the viewer, through orange to deep red at the edges."""
    m = bpy.data.materials.new("flame")
    m.use_nodes = True
    t = m.node_tree
    edge = t.nodes.new("ShaderNodeLayerWeight")
    edge.inputs["Blend"].default_value = 0.4
    r = t.nodes.new("ShaderNodeValToRGB")
    steps = [(0.0, (1.0, 0.70, 0.16)), (0.25, (1.0, 0.42, 0.04)), (0.55, (0.90, 0.14, 0.01)), (0.9, (0.45, 0.03, 0.01))]
    while len(r.color_ramp.elements) < len(steps):
        r.color_ramp.elements.new(0.5)
    for e, (pos, colour) in zip(r.color_ramp.elements, steps):
        e.position, e.color = pos, (*colour, 1)
    e = t.nodes.new("ShaderNodeEmission")
    t.links.new(edge.outputs["Facing"], r.inputs["Fac"])
    t.links.new(r.outputs["Color"], e.inputs["Color"])
    t.links.new(e.outputs[0], t.nodes["Material Output"].inputs["Surface"])
    return m


def smoke_material(strength):
    """Pale and see-through, thinner towards the edges."""
    m = bpy.data.materials.new("smoke")
    m.use_nodes = True
    t = m.node_tree
    edge = t.nodes.new("ShaderNodeLayerWeight")
    edge.inputs["Blend"].default_value = 0.35
    solid = t.nodes.new("ShaderNodeMapRange")
    solid.inputs["To Min"].default_value, solid.inputs["To Max"].default_value = strength, 0.0
    t.links.new(edge.outputs["Facing"], solid.inputs["Value"])
    puff = t.nodes.new("ShaderNodeEmission")
    puff.inputs["Color"].default_value = (0.62, 0.66, 0.70, 1)
    mix = t.nodes.new("ShaderNodeMixShader")
    t.links.new(solid.outputs["Result"], mix.inputs[0])
    t.links.new(t.nodes.new("ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    t.links.new(puff.outputs[0], mix.inputs[2])
    t.links.new(mix.outputs[0], t.nodes["Material Output"].inputs["Surface"])
    return m


# --- meshes ------------------------------------------------------------------------------------
def add(bm, name, materials, smooth=False, matrix=None):
    if matrix is not None:
        bm.transform(matrix)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    for f in bm.faces:
        f.smooth = smooth
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def boulder(centre, size, mat, seed, detail=2, rough=0.22):
    """A lump with flat faces. size: the half sizes along x, y, z."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=detail, radius=1.0)
    for v in bm.verts:
        v.co *= 1.0 + rough * noise.noise(v.co * 1.7 + Vector((seed * 7.3, seed * 3.1, 0))) * 2
    return add(bm, "boulder", [mat], matrix=Matrix.Translation(centre) @ Matrix.Diagonal((*size, 1)))


def ball(centre, size, mat, turn=None):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=20, v_segments=12, radius=1.0)
    m = Matrix.Translation(centre) @ (turn or Matrix()) @ Matrix.Diagonal((*size, 1))
    return add(bm, "ball", [mat], smooth=True, matrix=m)


def box(centre, half, mat, turn=(0, 0, 0), jitter=0.0, cuts=0, seed=0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * half[0], v.co.y * half[1], v.co.z * half[2]))
    if cuts:
        bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=cuts, use_grid_fill=True)
    rand = random.Random(seed)
    for v in bm.verts:
        v.co += Vector([rand.uniform(-jitter, jitter) for _ in range(3)])
    turned = Matrix.Rotation(turn[2], 4, "Z") @ Matrix.Rotation(turn[1], 4, "Y") @ Matrix.Rotation(turn[0], 4, "X")
    return add(bm, "box", [mat], matrix=Matrix.Translation(centre) @ turned)


def cone(base, tip, radius, mat, sides=6, end=0.0, smooth=False):
    axis = tip - base
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=radius, radius2=end, depth=axis.length)
    m = Matrix.Translation((base + tip) / 2) @ axis.to_track_quat("Z", "Y").to_matrix().to_4x4()
    return add(bm, "cone", [mat], smooth=smooth, matrix=m)


def catmull(points, steps):
    """A smooth curve through tuples of any length."""
    p = [points[0]] + list(points) + [points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        for s in range(steps):
            u = s / steps
            out.append(tuple(0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u
                                    + (3 * b - a - 3 * c + d) * u ** 3)
                             for a, b, c, d in zip(p[i - 1], p[i], p[i + 1], p[i + 2])))
    return out + [tuple(points[-1])]


def tube(points, materials, belly=None, steps=7, sides=18, matrix=None):
    """A smooth limb through (x, y, z, radius) points. The faces round the side nearest to `belly` get
    materials[1] and [2] in turn, as plates."""
    line = catmull(points, steps)
    bm = bmesh.new()
    rings, across = [], None
    for i, (x, y, z, r) in enumerate(line):
        a, b = line[max(i - 1, 0)], line[min(i + 1, len(line) - 1)]
        along = (Vector(b[:3]) - Vector(a[:3])).normalized()
        if across is None:
            across = along.orthogonal().normalized()
        across = (across - along * across.dot(along)).normalized()  # carried along, so it never twists
        up = along.cross(across)
        rings.append([bm.verts.new(Vector((x, y, z)) + (across * math.cos(k * math.tau / sides)
                                                       + up * math.sin(k * math.tau / sides)) * max(r, 0.01))
                      for k in range(sides)])
    for i in range(len(rings) - 1):
        middle = Vector(line[i][:3])
        if belly is not None:
            front = max(range(sides), key=lambda k: (rings[i][k].co - middle).dot(belly))
        for k in range(sides):
            f = bm.faces.new((rings[i][k], rings[i][(k + 1) % sides], rings[i + 1][(k + 1) % sides], rings[i + 1][k]))
            if belly is not None and (k - front + 3) % sides < 6:
                f.material_index = 1 + (i // 2) % 2
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    return add(bm, "tube", materials, smooth=True, matrix=matrix), line


def loft(sections, mat, matrix, sides=20, square=2.4):
    """A smooth solid along x through (x, centre z, half width, half height) sections, a little boxy."""
    bm = bmesh.new()
    rings = []
    for x, cz, hw, hh in catmull(sections, 5):
        ring = []
        for k in range(sides):
            c, s = math.cos(k * math.tau / sides), math.sin(k * math.tau / sides)
            ring.append(bm.verts.new((x, hw * math.copysign(abs(c) ** (2 / square), c),
                                      cz + hh * math.copysign(abs(s) ** (2 / square), s))))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for k in range(sides):
            bm.faces.new((a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    return add(bm, "loft", [mat], smooth=True, matrix=matrix)


def sheet(columns, rows, place, mat, smooth=False):
    """A grid of points place(u, v), u and v in 0..1: walls, the lavafall, the treasure heap."""
    bm = bmesh.new()
    grid = [[bm.verts.new(place(i / columns, j / rows)) for i in range(columns + 1)] for j in range(rows + 1)]
    for j in range(rows):
        for i in range(columns):
            quad = (grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i])
            if smooth:
                bm.faces.new(quad)
            else:  # two triangles, turned at random, so the facets don't line up
                k = (i * 7 + j * 13) % 2
                bm.faces.new((quad[k], quad[k + 1], quad[k + 2]))
                bm.faces.new((quad[k], quad[k + 2], quad[(k + 3) % 4]))
    return add(bm, "sheet", [mat], smooth=smooth)


def coin(centre, radius, mat, turn):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=14, radius1=radius, radius2=radius, depth=radius * 0.3)
    return add(bm, "coin", [mat], matrix=Matrix.Translation(centre) @ turn)


def coins(places, mat):
    """Many coins as one mesh (an object each is slow to make): (centre, radius, turn) of each."""
    bm = bmesh.new()
    for centre, radius, turn in places:
        bmesh.ops.create_cone(bm, cap_ends=True, segments=14, radius1=radius, radius2=radius, depth=radius * 0.3,
                              matrix=Matrix.Translation(centre) @ turn)
    return add(bm, "coins", [mat])


def gem(centre, radius, mats, turn=None):
    """A cut stone: a flat top, a wide girdle, a point below. Several materials take turns by facet."""
    mats = mats if isinstance(mats, list) else [mats]
    bm = bmesh.new()
    n = 8
    ring = lambda r, z, shift: [bm.verts.new((r * math.cos((k + shift) * math.tau / n),
                                              r * math.sin((k + shift) * math.tau / n), z)) for k in range(n)]
    top, girdle, tip = ring(0.58, 0.48, 0.5), ring(1.0, 0.12, 0.0), bm.verts.new((0, 0, -0.95))
    bm.faces.new(top)
    for k in range(n):
        j = (k + 1) % n
        bm.faces.new((girdle[k], girdle[j], top[k]))
        bm.faces.new((girdle[j], top[j], top[k]))
        bm.faces.new((girdle[k], tip, girdle[j]))
    for i, f in enumerate(bm.faces):
        f.material_index = (i * 2 + i // 3) % len(mats)
    return add(bm, "gem", mats, matrix=Matrix.Translation(centre) @ (turn or Matrix()) @ Matrix.Scale(radius, 4))


def crown(centre, radius, gold, jewel, turn=None):
    m = Matrix.Translation(centre) @ (turn or Matrix()) @ Matrix.Scale(radius, 4)
    bm = bmesh.new()
    n = 20                          # five points of four faces each
    low = [bm.verts.new((0.82 * math.cos(k * math.tau / n), 0.82 * math.sin(k * math.tau / n), -0.6)) for k in range(n)]
    high = []
    for k in range(n):
        up = (0.95, 0.35, 0.0, 0.35)[k % 4]
        high.append(bm.verts.new((1.05 * math.cos(k * math.tau / n), 1.05 * math.sin(k * math.tau / n), up)))
    for k in range(n):
        bm.faces.new((low[k], low[(k + 1) % n], high[(k + 1) % n], high[k]))
    add(bm, "crown", [gold], matrix=m)
    for k in range(5):
        a = k * math.tau / 5
        ball(m @ Vector((1.05 * math.cos(a), 1.05 * math.sin(a), 0.92)), [radius * 0.17] * 3, gold)
        ball(m @ Vector((0.92 * math.cos(a), 0.92 * math.sin(a), -0.2)), [radius * 0.19] * 3, jewel)


def light(kind, place, colour, energy, size=1.0, towards=None):
    data = bpy.data.lights.new(kind, kind)
    data.color, data.energy = colour, energy
    if kind == "AREA":
        data.size = size
    elif kind == "SUN":
        data.angle = 0.1
    else:
        data.shadow_soft_size = size
    obj = bpy.data.objects.new(kind, data)
    obj.location = place
    if towards is not None:
        obj.rotation_euler = (towards - place).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(obj)
    return obj
