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
# Also written: tufts.glb (the grass tufts, see below), and for comparing by eye: ruin_baked.png (the texture) and ruin_cycles.png (Cycles' own
# render from the game's starting view, 256 x 192).
#
# Run with Blender 4.x from this folder (a few minutes on the CPU):
#
#     blender --background --factory-startup --python ruin_blender.py -- ruin.glb
#
# Blender's z is up; the export turns it to the game's y (Blender's +y becomes the game's -z).

import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lighting  # noqa: E402  (beside this script)

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
here = os.path.dirname(out)
bpy.ops.wm.read_factory_settings(use_empty=True)

TEXTURE_SIZE = 512
SAMPLES = 256


# --- Materials for the bake ------------------------------------------------------------------------

def math_node(t, op, a, b=None, clamp=False):
    """A Math node: a and b are sockets or numbers. Returns its output."""
    n = t.nodes.new("ShaderNodeMath")
    n.operation = op
    n.use_clamp = clamp
    for i, v in enumerate((a, b)):
        if v is None:
            continue
        if isinstance(v, (int, float)):
            n.inputs[i].default_value = v
        else:
            t.links.new(v, n.inputs[i])
    return n.outputs[0]


def ramp_node(t, value, lo, hi):
    """0 at `lo`, 1 at `hi` (either way round), smooth between, clamped."""
    n = t.nodes.new("ShaderNodeMapRange")
    n.interpolation_type = "SMOOTHSTEP"
    n.inputs["From Min"].default_value = lo
    n.inputs["From Max"].default_value = hi
    t.links.new(value, n.inputs["Value"])
    return n.outputs["Result"]


def mix_colour(t, factor, a, b, blend="MIX"):
    """a where factor is 0, b where it is 1 (a and b: sockets or RGBA tuples)."""
    n = t.nodes.new("ShaderNodeMix")
    n.data_type = "RGBA"
    n.blend_type = blend
    if isinstance(factor, float):
        n.inputs["Factor"].default_value = factor
    else:
        t.links.new(factor, n.inputs["Factor"])
    for socket, v in ((n.inputs[6], a), (n.inputs[7], b)):
        if isinstance(v, tuple):
            socket.default_value = v
        else:
            t.links.new(v, socket)
    return n.outputs[2]


def separate(t, vector):
    n = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(vector, n.inputs[0])
    return n.outputs["X"], n.outputs["Y"], n.outputs["Z"]


def noise_node(t, vector, scale, detail=4.0):
    n = t.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    t.links.new(vector, n.inputs["Vector"])
    return n.outputs["Fac"]


# The path: from the foot of the steps (x 0, y 0) towards the front right, about 1 m wide. Shared by the
# grass (earth and pebbles there) and the tufts (none there).
def path_centre_x(y):
    return 0.05 - 0.6 * y


def on_path(x, y):
    return y < 0.25 and abs(x - path_centre_x(y)) < 0.75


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
    # Moss: where the stone meets the grass (fading out by 35 cm up) and in patches on faces that look up.
    position = t.nodes.new("ShaderNodeNewGeometry")
    _, _, z = separate(t, position.outputs["Position"])
    _, _, up = separate(t, position.outputs["Normal"])
    patchy = ramp_node(t, noise_node(t, coord.outputs["Object"], 3.5, 6.0), 0.45, 0.62)
    low = ramp_node(t, z, 0.35, 0.02)
    facing_up = math_node(t, "MULTIPLY", ramp_node(t, up, 0.6, 0.95), 0.6)
    moss = math_node(t, "MULTIPLY", math_node(t, "MAXIMUM", low, facing_up), patchy, clamp=True)
    moss_tone = mix_colour(t, noise_node(t, coord.outputs["Object"], 9.0), (0.10, 0.17, 0.04, 1),
                           (0.22, 0.30, 0.08, 1))
    t.links.new(mix_colour(t, moss, shade.outputs[2], moss_tone), p.inputs["Base Color"])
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
    # Fine variation a few texels across, so the grass has grain at the texture's own scale.
    fine = noise_node(t, coord.outputs["Object"], 14.0, 2.0)
    grass = mix_colour(t, ramp_node(t, fine, 0.35, 0.65), ramp.outputs["Color"], (0.75, 0.75, 0.6, 1),
                       blend="MULTIPLY")
    grass = mix_colour(t, 0.5, ramp.outputs["Color"], grass)

    # The path (path_centre_x): bare earth, its edge wobbling, pebbles along it and a few in the grass.
    x, y, _ = separate(t, coord.outputs["Object"])
    centre = math_node(t, "ADD", math_node(t, "MULTIPLY", y, -0.6), 0.05)   # path_centre_x(y)
    off = math_node(t, "ABSOLUTE", math_node(t, "SUBTRACT", x, centre))
    wobble = math_node(t, "MULTIPLY", math_node(t, "SUBTRACT", noise_node(t, coord.outputs["Object"], 1.6), 0.5), 0.5)
    across = ramp_node(t, math_node(t, "ADD", off, wobble), 0.55, 0.3)
    along = ramp_node(t, y, 0.35, 0.05)
    path = math_node(t, "MULTIPLY", across, along)
    earth = mix_colour(t, noise_node(t, coord.outputs["Object"], 6.0), (0.26, 0.19, 0.11, 1), (0.40, 0.31, 0.19, 1))
    ground_colour = mix_colour(t, path, grass, earth)
    stones = t.nodes.new("ShaderNodeTexVoronoi")
    stones.inputs["Scale"].default_value = 7.0
    stones.inputs["Randomness"].default_value = 1.0
    t.links.new(coord.outputs["Object"], stones.inputs["Vector"])
    pebble_shape = ramp_node(t, stones.outputs["Distance"], 0.2, 0.12)
    pebble_here = ramp_node(t, noise_node(t, coord.outputs["Object"], 11.0), 0.5, 0.6)
    pebbles = math_node(t, "MULTIPLY", pebble_shape,
                        math_node(t, "MAXIMUM", math_node(t, "MULTIPLY", path, pebble_here), math_node(t, "MULTIPLY", pebble_here, 0.25)))
    pebble_colour = mix_colour(t, noise_node(t, coord.outputs["Object"], 25.0), (0.36, 0.33, 0.29, 1), (0.58, 0.54, 0.47, 1))
    t.links.new(mix_colour(t, pebbles, ground_colour, pebble_colour), p.inputs["Base Color"])

    blades = t.nodes.new("ShaderNodeTexNoise")
    blades.inputs["Scale"].default_value = 40.0
    blades.inputs["Detail"].default_value = 2.0
    t.links.new(coord.outputs["Object"], blades.inputs["Vector"])
    height = math_node(t, "ADD", math_node(t, "MULTIPLY", blades.outputs["Fac"], math_node(t, "SUBTRACT", 1.0, path)),
                       math_node(t, "MULTIPLY", pebbles, 1.5))
    bump = t.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.8
    bump.inputs["Distance"].default_value = 0.03
    t.links.new(height, bump.inputs["Height"])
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


# The collision mesh, kept apart from the drawn one: a plain box per block, the shafts as boxes, the same
# ground grid, nothing for the arch's stones (out of reach). The drawn mesh's bevels put more triangles
# near a body than the engine takes (48: "more than 48 triangles near one body"), and pushing out of a few
# big faces is cheaper on the DS. Exported as "Ruin-colonly": collision only, never drawn.
COLLISION = bmesh.new()


def collide_faces(points, faces):
    verts = [COLLISION.verts.new(p) for p in points]
    for f in faces:
        COLLISION.faces.new([verts[i] for i in f])


def collide_box(lo, hi, turn=0.0, tilt=0.0, bottom=True):
    """A plain box from lo to hi, turned like block(). Without its bottom when it stands on the ground."""
    size = Vector(hi) - Vector(lo)
    centre = (Vector(hi) + Vector(lo)) / 2
    m = Matrix.Translation(centre) @ Matrix.Rotation(math.radians(turn), 4, "Z") @         Matrix.Rotation(math.radians(tilt), 4, "X")
    points = [m @ Vector((((i & 1) - 0.5) * size.x, ((i >> 1 & 1) - 0.5) * size.y, ((i >> 2) - 0.5) * size.z))
              for i in range(8)]
    faces = [(4, 5, 7, 6), (0, 1, 5, 4), (1, 3, 7, 5), (3, 2, 6, 7), (2, 0, 4, 6)]   # top and sides, outwards
    if bottom:
        faces.append((0, 2, 3, 1))
    collide_faces(points, faces)


def collide_ramp(x0, x1, y0, y1, height):
    """A slope rising from the ground at y0 to `height` at y1 (against a wall there): its top and two sides."""
    points = [(x0, y0, 0), (x1, y0, 0), (x0, y1, 0), (x1, y1, 0), (x0, y1, height), (x1, y1, height)]
    collide_faces(points, [(0, 1, 5, 4), (0, 4, 2), (1, 3, 5)])


def block(name, lo, hi, bevel=0.06, segments=1, rough=0.025, seed=0, turn=0.0, tilt=0.0, grounded=True,
          collide=True):
    """A bevelled stone box from corner lo to corner hi (x, y, z), turned about z by `turn` degrees; also a
    plain box in the collision mesh unless `collide` is off."""
    if collide:
        collide_box(lo, hi, turn, tilt, bottom=not grounded)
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
    block(name + "Base", (x - 0.36, y - 0.36, z), (x + 0.36, y + 0.36, z + 0.22), seed=seed, collide=False)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=10, radius1=radius, radius2=radius * 0.92,
                          depth=height, matrix=Matrix.Translation((x, y, z + 0.22 + height / 2)))
    top = z + 0.22 + height
    # One collision box for the whole column, the base's size: three would crowd the engine's 48.
    collide_box((x - 0.36, y - 0.36, z), (x + 0.36, y + 0.36, top + (0 if broken else 0.2)), bottom=False)
    if broken:
        for v in bm.verts:
            if v.co.z > top - 0.01:
                v.co.z -= 0.05 + 0.25 * (0.5 + 0.5 * noise.noise(v.co * 4.0 + Vector((seed, 0, 0))))
    roughen(bm, 0.012, seed + 1)
    add_object(name + "Shaft", bm, STONE)
    if not broken:
        block(name + "Capital", (x - 0.34, y - 0.34, top), (x + 0.34, y + 0.34, top + 0.2), seed=seed + 2,
              grounded=False, collide=False)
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


LEDGE_LO, LEDGE_HI = (-3.6, 1.5), (1.6, 3.8)            # the ledge's footprint (below)


def ground():
    """The grass: 8 x 8 m in 1 m squares, gently uneven, its rim sloping down out of sight."""
    bm = bmesh.new()
    grid = bmesh.ops.create_grid(bm, x_segments=8, y_segments=8, size=4.0)["verts"]
    solid = bmesh.ops.create_grid(COLLISION, x_segments=8, y_segments=8, size=4.0)["verts"]
    for v, w in zip(grid, solid):
        v.co.z = 0.06 * noise.noise(v.co * 0.6)
        rim = max(abs(v.co.x), abs(v.co.y))
        if rim > 3.99:
            v.co.z -= 0.25
        w.co.z = v.co.z
    # No collision under the ledge, where nothing can stand: those triangles would only crowd the engine's
    # 48 near a body at the ledge's foot.
    under = {f for w in solid for f in w.link_faces
             if all(LEDGE_LO[0] <= v.co.x <= LEDGE_HI[0] and LEDGE_LO[1] <= v.co.y <= LEDGE_HI[1] for v in f.verts)}
    bmesh.ops.delete(COLLISION, geom=list(under), context="FACES_ONLY")
    add_object("Ground", bm, GRASS)


ground()

# The ledge across the back, the higher block on its left, and three steps up to its front.
LEDGE_TOP = 1.2
block("Ledge", (*LEDGE_LO, 0.0), (*LEDGE_HI, LEDGE_TOP), bevel=0.1, segments=1, rough=0.04, seed=1)
block("Upper", (-3.6, 2.6, LEDGE_TOP - 0.02), (-1.7, 3.8, 2.2), bevel=0.08, segments=1, rough=0.04, seed=2)
for i in range(3):
    y0 = 0.0 + 0.5 * i
    block("Step%d" % i, (-0.6, y0, 0.0), (0.7, y0 + 0.62, 0.4 * (i + 1)), seed=3 + i, collide=False)
# The steps collide as one ramp (39 degrees; a body climbs up to 45): 4 triangles, not 3 boxes, and the
# walk up is smooth.
collide_ramp(-0.6, 0.7, 0.0, 1.5, LEDGE_TOP)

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
block("Float1", (-3.0, -1.6, 0.8), (-2.0, -0.6, 1.15), bevel=0.08, segments=1, seed=60, turn=12, grounded=False)
block("Float2", (-1.6, -3.4, 1.5), (-0.6, -2.4, 1.85), bevel=0.08, segments=1, seed=61, turn=-20, grounded=False)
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


# --- Grass tufts -----------------------------------------------------------------------------------
# Two crossed cards each, showing a 64 x 64 picture of blades with see-through texels between them (drawn
# here, tuft.png). They aren't in the ruin's texture: their light is baked into their vertex colours
# (below), which the DS multiplies with the picture. They stand in the scene during the ruin's bake, so
# their small shadows fall into the grass.

TUFT_SIZE = 64


def tuft_image():
    """Blades from the bottom edge, curving, dark green at the root to yellow-green at the tip."""
    img = bpy.data.images.new("tuft", TUFT_SIZE, TUFT_SIZE, alpha=True)
    px = [0.0] * (TUFT_SIZE * TUFT_SIZE * 4)
    rng = random.Random(7)
    for b in range(11):
        root = rng.uniform(14, 50)
        lean = rng.uniform(-18, 18)
        height = rng.uniform(34, 62)
        width = rng.uniform(2.0, 3.4)
        for yy in range(int(height)):
            f = yy / height
            cx = root + lean * f * f
            w = width * (1.0 - f) + 0.6
            colour = (0.16 + 0.5 * f, 0.30 + 0.45 * f, 0.06 + 0.10 * f)
            for xx in range(int(cx - w), int(cx + w) + 1):
                if 0 <= xx < TUFT_SIZE:
                    i = (yy * TUFT_SIZE + xx) * 4
                    px[i:i + 4] = [*colour, 1.0]
    img.pixels = px
    img.filepath_raw = os.path.join(here, "tuft.png")
    img.file_format = "PNG"
    img.save()
    return img


TUFT_IMAGE = tuft_image()


def tuft_bake_material():
    """For Cycles: the picture's colour, its alpha cutting the card, lit from both sides like a leaf."""
    m = bpy.data.materials.new("TuftBake")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    tex = t.nodes.new("ShaderNodeTexImage")
    tex.image = TUFT_IMAGE
    diffuse = t.nodes.new("ShaderNodeBsdfDiffuse")
    through = t.nodes.new("ShaderNodeBsdfTranslucent")
    t.links.new(tex.outputs["Color"], diffuse.inputs["Color"])
    t.links.new(tex.outputs["Color"], through.inputs["Color"])
    leaf = t.nodes.new("ShaderNodeMixShader")
    leaf.inputs["Fac"].default_value = 0.35
    t.links.new(diffuse.outputs[0], leaf.inputs[1])
    t.links.new(through.outputs[0], leaf.inputs[2])
    cut = t.nodes.new("ShaderNodeMixShader")
    clear = t.nodes.new("ShaderNodeBsdfTransparent")
    t.links.new(tex.outputs["Alpha"], cut.inputs["Fac"])
    t.links.new(clear.outputs[0], cut.inputs[1])
    t.links.new(leaf.outputs[0], cut.inputs[2])
    out_node = t.nodes.new("ShaderNodeOutputMaterial")
    t.links.new(cut.outputs[0], out_node.inputs["Surface"])
    return m


def ground_height_at(x, y):
    """The height of whatever is below (x, y): the grass, or a stone if one is there."""
    depsgraph = bpy.context.evaluated_depsgraph_get()
    hit, location, *_ = bpy.context.scene.ray_cast(depsgraph, Vector((x, y, 10.0)), Vector((0, 0, -1)))
    return location.z if hit else None


def tufts(count=36, seed=3):
    rng = random.Random(seed)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    placed = 0
    tries = 0
    while placed < count and tries < 4000:
        tries += 1
        x, y = rng.uniform(-3.7, 3.7), rng.uniform(-3.7, 3.7)
        if on_path(x, y) or noise.noise(Vector((x, y, 0)) * 0.7) < -0.1:   # clumps, none on the path
            continue
        z = ground_height_at(x, y)
        if z is None or z > 0.12:                                        # on a stone: no
            continue
        size = rng.uniform(0.75, 1.2)
        w, h = 0.38 * size, 0.3 * size
        turn = rng.uniform(0, math.pi)
        for a in (turn, turn + math.pi / 2):
            dx, dy = math.cos(a) * w / 2, math.sin(a) * w / 2
            # Each bottom corner just above the grass under it: below, it would bake black (no light reaches).
            z0 = (ground_height_at(x - dx, y - dy) or z) + 0.01
            z1 = (ground_height_at(x + dx, y + dy) or z) + 0.01
            corners = [(x - dx, y - dy, z0), (x + dx, y + dy, z1), (x + dx, y + dy, z1 + h), (x - dx, y - dy, z0 + h)]
            f = bm.faces.new([bm.verts.new(c) for c in corners])
            for loop, t in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
                loop[uv].uv = t
        placed += 1
    mesh = bpy.data.meshes.new("Tufts")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(tuft_bake_material())
    obj = bpy.data.objects.new("Tufts", mesh)
    bpy.context.scene.collection.objects.link(obj)
    print("ruin: %d tufts" % placed)
    return obj


tuft_obj = tufts()


# --- Light and the bake ----------------------------------------------------------------------------

scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.view_settings.view_transform = "Standard"       # the bake's colours are written as they are

lighting.add_sun_and_sky(scene)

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

# The tufts' light, into their vertex colours: the light alone (no colour pass), so the DS's texture x
# vertex colour gives picture x light. Scaled by TUFT_LIGHT so full sun stays under 1 (the DS's colours
# stop there); the picture is drawn bright to make up for it.
TUFT_LIGHT = 0.55
# A plain leaf for this bake, without the cut-out: a vertex sits at a card's corner, where the picture is
# see-through, and Cycles would find no surface there to light.
leaf = bpy.data.materials.new("TuftLight")
leaf.use_nodes = True
leaf_tree = leaf.node_tree
leaf_tree.nodes.clear()
leaf_mix = leaf_tree.nodes.new("ShaderNodeMixShader")
leaf_mix.inputs["Fac"].default_value = 0.35
leaf_tree.links.new(leaf_tree.nodes.new("ShaderNodeBsdfDiffuse").outputs[0], leaf_mix.inputs[1])
leaf_tree.links.new(leaf_tree.nodes.new("ShaderNodeBsdfTranslucent").outputs[0], leaf_mix.inputs[2])
leaf_tree.links.new(leaf_mix.outputs[0], leaf_tree.nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
tuft_obj.data.materials.clear()
tuft_obj.data.materials.append(leaf)
colours = tuft_obj.data.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
tuft_obj.data.color_attributes.active_color = colours
bpy.ops.object.select_all(action="DESELECT")
tuft_obj.select_set(True)
bpy.context.view_layer.objects.active = tuft_obj
bake.use_pass_color = False
bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"}, target="VERTEX_COLORS")
for c in colours.data:
    r, g, b, _ = c.color
    c.color = (min(1.0, r * TUFT_LIGHT), min(1.0, g * TUFT_LIGHT), min(1.0, b * TUFT_LIGHT), 1.0)
lights = sorted(c.color[1] for c in colours.data)
print("ruin: tuft light %.2f .. %.2f, median %.2f (green, after scaling)" % (lights[0], lights[-1],
                                                                          lights[len(lights) // 2]))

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

tuft_lit = bpy.data.materials.new("Tufts")
tuft_lit.use_nodes = True                             # double-sided: a card is seen from both sides
nodes = tuft_lit.node_tree.nodes
nodes.clear()
tex = nodes.new("ShaderNodeTexImage")
tex.image = TUFT_IMAGE
tex.interpolation = "Closest"
light = nodes.new("ShaderNodeVertexColor")
light.layer_name = "Col"
times = nodes.new("ShaderNodeMix")
times.data_type = "RGBA"
times.blend_type = "MULTIPLY"
times.inputs["Factor"].default_value = 1.0
tuft_lit.node_tree.links.new(tex.outputs["Color"], times.inputs[6])
tuft_lit.node_tree.links.new(light.outputs["Color"], times.inputs[7])
output = nodes.new("ShaderNodeOutputMaterial")
tuft_lit.node_tree.links.new(times.outputs[2], output.inputs["Surface"])
tuft_obj.data.materials.clear()
tuft_obj.data.materials.append(tuft_lit)

# Two files: the tufts are a model of their own so their small picture gets its own format (the
# converter picks Palette16, its texels on or off). Compressed4x4 must keep its texels in texture slot 0,
# which the ruin's and the sky's 512 x 512 and 1024 x 256 fill (128 KB); other formats go in slot 1's
# free 64 KB.
# With the ruin goes its collision mesh ("-colonly", built above): the converter makes it a StaticBody3D,
# so the player walks on the ground, steps and stones. The tufts stay out of it.
solid_mesh = bpy.data.meshes.new("Ruin-colonly")
COLLISION.to_mesh(solid_mesh)
COLLISION.free()
solid = bpy.data.objects.new("Ruin-colonly", solid_mesh)
scene.collection.objects.link(solid)
print("ruin: collision %d triangles" % sum(len(p.vertices) - 2 for p in solid_mesh.polygons))


def most_triangles_near_a_body(mesh, cell, radius=0.3, move=0.1):
    """The most collision triangles a body could have near it anywhere in the level: the engine takes 48
    (core/math/geometry/collision_mesh.cpp). The converter files triangles in columns of `cell` metres on
    the ground plane (asset_pipeline/models/collision_mesh_builder.h: 0.5 to 8 m, its choice) and a body
    gets every triangle in the columns its capsule and one frame's move touch, at any height."""
    columns = []
    for p in mesh.polygons:
        pts = [mesh.vertices[i].co for i in p.vertices]
        lo = [math.floor(min(v[k] for v in pts) / cell) for k in range(2)]
        hi = [math.floor(max(v[k] for v in pts) / cell) for k in range(2)]
        columns.append((lo, hi, len(pts) - 2))             # triangles once exported
    worst, where = 0, None
    reach = radius + move
    steps = [i * 0.1 for i in range(-40, 41)]
    for x in steps:
        for y in steps:
            q_lo = [math.floor((x - reach) / cell), math.floor((y - reach) / cell)]
            q_hi = [math.floor((x + reach) / cell), math.floor((y + reach) / cell)]
            count = sum(n for lo, hi, n in columns if all(lo[k] <= q_hi[k] and hi[k] >= q_lo[k] for k in range(2)))
            if count > worst:
                worst, where = count, (round(x, 1), round(y, 1))
    return worst, where


for cell in (0.5, 1.0):
    worst, where = most_triangles_near_a_body(solid_mesh, cell)
    print("ruin: at most %d collision triangles near a body with %.1f m cells (the engine takes 48), at %s"
          % (worst, cell, where))
    if worst > 48:
        raise SystemExit("ruin: the collision mesh is too dense near %s" % (where,))

for objs, path in (((ruin, solid), out), ((tuft_obj,), os.path.join(here, "tufts.glb"))):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objs:
        obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, use_selection=True,
                              export_materials="EXPORT", export_image_format="AUTO",
                              export_vertex_color="MATERIAL")
print("ruin: wrote %s (%d triangles)" % (out, triangles))
