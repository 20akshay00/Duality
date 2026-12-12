# Makes models/clearing.glb (3D-20 R1, examples/wizard): a small clearing in the game's cartoony look, a
# diorama about 10 m across with its light baked by Cycles into one 512 x 512 texture, shown unlit on the DS.
#
# The parts: a round grass island whose edge is a jagged lip of grass overhanging an earth cliff (the island
# floats over a valley: the sky panorama, sky_blender.py); a raised grass tier at the back left with the
# same lip, reached by three stone steps; faceted rock columns, grass on their tops, in clusters; a few
# boulders; clumps of big leaves. Shapes are chunky and few; colour comes in big flat areas (colour ramps
# with hard steps, not fine noise), lit by a warm sun with teal shade (lighting.py).
#
# Two moods from one script, the same shapes: "day" (the default: clearing.glb) and "mystic", an
# otherworldly night (clearing_mystic.glb): violet shade under a pale moon, teal grass, glowing crystal
# clusters whose light the bake spreads over the ground round them, rune veins glowing in the rock and
# rock islands floating above the clearing. The mood is the argument after the output file.
#
# Also written: cards.glb (grass tufts and hanging vines: cut-out pictures on crossed or flat cards, their
# light baked into vertex colours), and for comparing by eye clearing_baked.png (the texture) and
# clearing_cycles.png (Cycles' own picture from the starting view, 256 x 192).
#
# How the texture is shared out: smart UV projection gives every face its place, then faces the camera
# rarely sees get less of the image (UV_WEIGHT: cliffs 0.6, the island's underside 0.2) before the islands
# are packed again, so the grass the player walks on keeps the most texels.
#
# Run with Blender 4.x from this folder (a few minutes on the CPU):
#
#     blender --background --factory-startup --python clearing_blender.py -- clearing.glb
#     blender --background --factory-startup --python clearing_blender.py -- clearing_mystic.glb mystic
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
args = sys.argv[sys.argv.index("--") + 1:]
MOOD = args[1] if len(args) > 1 else "day"
MYSTIC = MOOD == "mystic"
SUFFIX = "_mystic" if MYSTIC else ""                 # on every file written beside the model
STEM = os.path.splitext(os.path.basename(out))[0]
bpy.ops.wm.read_factory_settings(use_empty=True)

TEXTURE_SIZE = 512
SAMPLES = 256


# --- Node helpers ----------------------------------------------------------------------------------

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


def steps_ramp(t, value, stops):
    """A colour ramp with hard steps (CONSTANT): stops are (position, rgb). The cartoony look's flat areas."""
    n = t.nodes.new("ShaderNodeValToRGB")
    r = n.color_ramp
    r.interpolation = "CONSTANT"
    r.elements[0].position, r.elements[0].color = stops[0][0], (*stops[0][1], 1)
    r.elements[1].position, r.elements[1].color = stops[1][0], (*stops[1][1], 1)
    for pos, colour in stops[2:]:
        r.elements.new(pos).color = (*colour, 1)
    t.links.new(value, n.inputs["Fac"])
    return n.outputs["Color"]


def separate(t, vector):
    n = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(vector, n.inputs[0])
    return n.outputs["X"], n.outputs["Y"], n.outputs["Z"]


def noise_node(t, vector, scale, detail=2.0):
    n = t.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    t.links.new(vector, n.inputs["Vector"])
    return n.outputs["Fac"]


def new_material(name):
    """A rough, non-shiny material (the bake leaves out reflections). Returns it, its tree, the BSDF and
    the object coordinates (world coordinates once joined: every part is built in place)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    p = t.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = 1.0
    p.inputs["Specular IOR Level"].default_value = 0.0
    return m, t, p, t.nodes.new("ShaderNodeTexCoord").outputs["Object"]


def bump(t, p, height, strength, distance=0.03):
    b = t.nodes.new("ShaderNodeBump")
    b.inputs["Strength"].default_value = strength
    b.inputs["Distance"].default_value = distance
    t.links.new(height, b.inputs["Height"])
    t.links.new(b.outputs["Normal"], p.inputs["Normal"])


# --- Materials -------------------------------------------------------------------------------------
# Albedos stay at or under about 0.5 in their strongest channel: the warm sun at 2.4 on top of the fill
# would clip anything brighter to white (nothing past 1.0 survives in the PNG).

PALETTES = {
    "day": {
        "grass": [(0.0, (0.16, 0.40, 0.05)), (0.42, (0.24, 0.48, 0.06)), (0.62, (0.36, 0.52, 0.07))],
        "flowers": ((0.55, 0.22, 0.40), (0.60, 0.55, 0.30)),
        "earth": ((0.42, 0.26, 0.12), (0.50, 0.33, 0.16)),
        "cliff": ((0.50, 0.30, 0.15), (0.42, 0.24, 0.13), (0.52, 0.36, 0.20)), "deep": (0.22, 0.16, 0.22),
        "rock": ((0.30, 0.28, 0.40), (0.36, 0.33, 0.46), (0.42, 0.38, 0.50)),
        "stone": ((0.52, 0.42, 0.30), (0.60, 0.50, 0.36)),
        "leaf": ((0.06, 0.36, 0.10), (0.12, 0.46, 0.08)),
        "tuft": ((0.22, 0.55, 0.08), (0.84, 0.97, 0.20)),
        "vine": ((0.20, 0.42, 0.10), (0.30, 0.62, 0.12), (0.60, 0.87, 0.12)),
    },
    "mystic": {
        "grass": [(0.0, (0.04, 0.20, 0.26)), (0.42, (0.06, 0.28, 0.32)), (0.62, (0.10, 0.36, 0.36))],
        "flowers": ((1.0, 0.35, 0.90), (0.40, 1.0, 0.95)),          # these glow (emission)
        "earth": ((0.20, 0.14, 0.30), (0.26, 0.18, 0.36)),
        "cliff": ((0.22, 0.14, 0.34), (0.17, 0.10, 0.28), (0.28, 0.18, 0.40)), "deep": (0.06, 0.04, 0.12),
        "rock": ((0.16, 0.14, 0.30), (0.20, 0.17, 0.36), (0.25, 0.21, 0.42)),
        "stone": ((0.30, 0.26, 0.42), (0.36, 0.30, 0.48)),
        "leaf": ((0.12, 0.10, 0.42), (0.30, 0.12, 0.50)),
        "tuft": ((0.05, 0.25, 0.35), (0.40, 1.0, 0.92)),
        "vine": ((0.25, 0.12, 0.40), (0.40, 0.25, 0.80), (0.60, 0.50, 1.0)),
    },
}
PALETTE = PALETTES[MOOD]
GRASS_TONES = PALETTE["grass"]
# The glows of the mystic mood: rune veins in the rock, and the crystals.
VEIN_COLOUR = (0.35, 1.0, 0.95)
CRYSTAL_COLOURS = ((0.35, 1.0, 0.95), (1.0, 0.35, 0.95))


# The path: from the island's front edge to the foot of the steps (x about -1.1, y -1.0), curving.
def path_centre_x(y):
    return -1.1 + 0.08 * (y + 1.0) ** 2


def on_path(x, y):
    return -5.5 < y < -0.8 and abs(x - path_centre_x(y)) < 0.6


def grass_material():
    """Grass in big flat patches of three greens, a few flowers, and the earth path."""
    m, t, p, coord = new_material("Grass")
    patches = noise_node(t, coord, 0.35, 1.0)
    grass = steps_ramp(t, patches, GRASS_TONES)
    # Flowers: small dots where a Voronoi cell's centre is close, only in some patches; two colours.
    cells = t.nodes.new("ShaderNodeTexVoronoi")
    cells.inputs["Scale"].default_value = 6.0
    t.links.new(coord, cells.inputs["Vector"])
    dot = ramp_node(t, cells.outputs["Distance"], 0.07, 0.05)
    some = ramp_node(t, noise_node(t, coord, 0.9), 0.55, 0.6)
    flower_colour = mix_colour(t, ramp_node(t, cells.outputs["Color"], 0.45, 0.55), (*PALETTE["flowers"][0], 1),
                               (*PALETTE["flowers"][1], 1))
    flowers = math_node(t, "MULTIPLY", dot, some)
    grass = mix_colour(t, flowers, grass, flower_colour)
    if MYSTIC:                                           # the flowers glow
        t.links.new(mix_colour(t, flowers, (0, 0, 0, 1), flower_colour), p.inputs["Emission Color"])
        p.inputs["Emission Strength"].default_value = 2.0
    # The path: warm earth, its edge wobbling, fading in from the island's front.
    x, y, _ = separate(t, coord)
    centre = math_node(t, "ADD", math_node(t, "MULTIPLY", math_node(t, "POWER", math_node(t, "ADD", y, 1.0), 2.0), 0.08), -1.1)
    off = math_node(t, "ABSOLUTE", math_node(t, "SUBTRACT", x, centre))
    wobble = math_node(t, "MULTIPLY", math_node(t, "SUBTRACT", noise_node(t, coord, 1.4), 0.5), 0.5)
    across = ramp_node(t, math_node(t, "ADD", off, wobble), 0.5, 0.42)
    along = ramp_node(t, y, -0.7, -0.95)
    path = math_node(t, "MULTIPLY", across, along)
    earth = steps_ramp(t, noise_node(t, coord, 2.5), [(0.0, PALETTE["earth"][0]), (0.55, PALETTE["earth"][1])])
    t.links.new(mix_colour(t, path, grass, earth), p.inputs["Base Color"])
    bump(t, p, noise_node(t, coord, 30.0), 0.35)
    return m


def cliff_material():
    """Earth and rock under the grass: warm bands (strata) by height, wavering, darker further down."""
    m, t, p, coord = new_material("Cliff")
    _, _, z = separate(t, coord)
    waver = math_node(t, "MULTIPLY", math_node(t, "SUBTRACT", noise_node(t, coord, 0.8), 0.5), 0.5)
    strata = math_node(t, "FRACT", math_node(t, "MULTIPLY", math_node(t, "ADD", z, waver), 1.6))
    bands = steps_ramp(t, strata, [(0.0, PALETTE["cliff"][0]), (0.35, PALETTE["cliff"][1]),
                                   (0.7, PALETTE["cliff"][2])])
    deep = ramp_node(t, z, -0.3, -2.5)
    t.links.new(mix_colour(t, math_node(t, "MULTIPLY", deep, 0.55), bands, (*PALETTE["deep"], 1)),
                p.inputs["Base Color"])
    bump(t, p, strata, 0.25, 0.05)
    return m


def capped(m, t, p, coord, colour):
    """Grass on faces that look up (column tops, boulders' backs): the island's greens."""
    geometry = t.nodes.new("ShaderNodeNewGeometry")
    _, _, up = separate(t, geometry.outputs["Normal"])
    cap = ramp_node(t, up, 0.72, 0.8)
    grass = steps_ramp(t, noise_node(t, coord, 0.35, 1.0), GRASS_TONES)
    t.links.new(mix_colour(t, cap, colour, grass), p.inputs["Base Color"])


def rock_material():
    """The columns: cool lavender-grey stone, each facet a little different, lighter towards the top."""
    m, t, p, coord = new_material("Rock")
    _, _, z = separate(t, coord)
    rock = PALETTE["rock"]
    facet = steps_ramp(t, noise_node(t, coord, 1.2, 0.0), [(0.0, rock[0]), (0.45, rock[1]), (0.6, rock[2])])
    lighter = mix_colour(t, ramp_node(t, z, 0.0, 3.5), (0.75, 0.75, 0.80, 1), (1.15, 1.1, 1.05, 1), blend="MIX")
    colour = mix_colour(t, 1.0, facet, lighter, blend="MULTIPLY")
    capped(m, t, p, coord, colour)
    bump(t, p, noise_node(t, coord, 6.0), 0.3)
    if MYSTIC:
        # Rune veins: thin glowing lines along the edges of large Voronoi cells, broken up by noise.
        veins = t.nodes.new("ShaderNodeTexVoronoi")
        veins.feature = "DISTANCE_TO_EDGE"
        veins.inputs["Scale"].default_value = 1.1
        t.links.new(coord, veins.inputs["Vector"])
        line = ramp_node(t, veins.outputs["Distance"], 0.016, 0.006)       # about 1-2 texels wide
        broken = ramp_node(t, noise_node(t, coord, 0.8), 0.52, 0.6)        # in places, not a web
        glow = math_node(t, "MULTIPLY", line, broken)
        t.links.new(mix_colour(t, glow, (0, 0, 0, 1), (*VEIN_COLOUR, 1)), p.inputs["Emission Color"])
        p.inputs["Emission Strength"].default_value = 2.5
    return m


def stone_material():
    """Steps and boulders: warm sandstone in two tones, moss-green on their tops."""
    m, t, p, coord = new_material("Stone")
    tone = steps_ramp(t, noise_node(t, coord, 1.8), [(0.0, PALETTE["stone"][0]), (0.5, PALETTE["stone"][1])])
    capped(m, t, p, coord, tone)
    bump(t, p, noise_node(t, coord, 9.0), 0.4)
    return m


def leaf_material():
    m, t, p, coord = new_material("Leaf")
    t.links.new(steps_ramp(t, noise_node(t, coord, 1.5), [(0.0, PALETTE["leaf"][0]), (0.5, PALETTE["leaf"][1])]),
                p.inputs["Base Color"])
    return m


GRASS = grass_material()
CLIFF = cliff_material()
ROCK = rock_material()
STONE = stone_material()
LEAF = leaf_material()


def crystal_material():
    """The mystic mood's crystals: their colour as strong emission, so the bake spreads their light over
    the ground round them, and the texture shows them at full colour."""
    m, t, p, coord = new_material("Crystal")
    colours = mix_colour(t, ramp_node(t, noise_node(t, coord, 0.25, 0.0), 0.45, 0.55), (*CRYSTAL_COLOURS[0], 1),
                         (*CRYSTAL_COLOURS[1], 1))
    t.links.new(colours, p.inputs["Base Color"])
    t.links.new(colours, p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = 4.0
    return m


CRYSTAL = crystal_material() if MYSTIC else None
# How much of the texture a part's faces get, relative to the grass (see the top of this file).
UV_WEIGHT = {"top": 1.0, "cliff": 0.6, "under": 0.2, "rock": 0.75, "stone": 0.85, "leaf": 0.35, "crystal": 0.3}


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


def face_towards(bm, verts, want):
    """A face from verts, wound so its normal points along `want` (the meshes here aren't closed, so
    Blender can't work the outside out by itself)."""
    f = bm.faces.new(verts)
    f.normal_update()
    if f.normal.dot(want) < 0:
        f.normal_flip()
    return f


def roughen(bm, amount, seed):
    """Push every vertex by smooth noise, so nothing is a perfect box (the same spot moves the same way)."""
    for v in bm.verts:
        v.co += noise.noise_vector(v.co * 1.7 + Vector((seed * 13.1, seed * 7.3, seed * 3.7))) * amount


# The collision mesh, kept apart from the drawn one: plain shapes, few triangles (the engine takes 48 near
# one body). Exported as "Clearing-colonly": collision only, never drawn.
COLLISION = bmesh.new()


def collide_faces(points, faces):
    verts = [COLLISION.verts.new(p) for p in points]
    for f in faces:
        COLLISION.faces.new([verts[i] for i in f])


def collide_box(lo, hi, bottom=False):
    """A plain axis-aligned box: top and sides, and its bottom only if asked (nothing stands under one)."""
    points = [(hi[0] if i & 1 else lo[0], hi[1] if i & 2 else lo[1], hi[2] if i & 4 else lo[2]) for i in range(8)]
    faces = [(4, 5, 7, 6), (0, 1, 5, 4), (1, 3, 7, 5), (3, 2, 6, 7), (2, 0, 4, 6)]
    if bottom:
        faces.append((0, 2, 3, 1))
    collide_faces(points, faces)


def collide_ramp(x0, x1, y0, y1, height):
    """A slope rising from the ground at y0 to `height` at y1: its top and two sides."""
    points = [(x0, y0, 0), (x1, y0, 0), (x0, y1, 0), (x1, y1, 0), (x0, y1, height), (x1, y1, height)]
    collide_faces(points, [(0, 1, 5, 4), (0, 4, 2), (1, 3, 5)])


def inside(polygon, x, y):
    """Is (x, y) inside the polygon (a list of (x, y))? Even-odd rule."""
    result = False
    for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            result = not result
    return result


def ground_z(x, y):
    return 0.08 * noise.noise(Vector((x, y, 0)) * 0.5)


def jagged_edge(bm, top, outward, drop_lip=0.10, reach=0.18, cliff_to=-1.4, teeth=True, skip_teeth=(),
                seed=0):
    """The grass lip and the cliff below a closed outline of ground vertices `top` (in order round it),
    each with its outward direction (2D, unit). The lip leans out `reach` m and down `drop_lip`, then hangs
    two teeth of grass per edge; the cliff starts tucked under it and falls to `cliff_to`, its middle
    pushed in and out by noise so the faces catch the light differently. Returns the cliff's bottom ring.
    The edges listed in skip_teeth (by index) get no teeth (where steps meet the edge)."""
    rng = random.Random(seed)
    n = len(top)
    lip = []
    for v, d in zip(top, outward):
        lip.append(bm.verts.new(v.co + Vector((d.x * reach, d.y * reach, -drop_lip))))
    grass, cliff = [], []
    for i in range(n):
        j = (i + 1) % n
        out = Vector((outward[i].x + outward[j].x, outward[i].y + outward[j].y, 0)).normalized()
        grass.append(face_towards(bm, (top[i], top[j], lip[j], lip[i]), out + Vector((0, 0, 1))))
        if teeth and i not in skip_teeth:
            a, b = lip[i].co, lip[j].co
            mid = bm.verts.new((a + b) / 2)
            for f0, f1 in ((0.0, 0.5), (0.5, 1.0)):
                tip = a.lerp(b, (f0 + f1) / 2) + out * 0.05 - Vector((0, 0, rng.uniform(0.22, 0.38)))
                ends = (lip[i] if f0 == 0.0 else mid, mid if f1 == 0.5 else lip[j])
                grass.append(face_towards(bm, (ends[0], ends[1], bm.verts.new(tip)), out))
    # The cliff: three rings, tucked 8 cm in under the lip at the top.
    rings = []
    span = top[0].co.z - cliff_to
    for k, (depth, push) in enumerate(((0.08, -0.08), (0.5, 0.0), (1.0, -0.12))):
        ring = []
        for i, (v, d) in enumerate(zip(top, outward)):
            wobble = 0.16 * noise.noise(Vector((v.co.x, v.co.y, k * 3.1 + seed))) if k == 1 else 0.0
            z = v.co.z - depth * span + (0.12 * noise.noise(v.co * 1.3) if k == 1 else 0.0)
            ring.append(bm.verts.new((v.co.x + d.x * (push + wobble), v.co.y + d.y * (push + wobble), z)))
        rings.append(ring)
    for upper, lower in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            out = Vector((outward[i].x + outward[j].x, outward[i].y + outward[j].y, 0))
            cliff.append(face_towards(bm, (upper[i], upper[j], lower[j], lower[i]), out))
    return grass, cliff, rings[-1]


def outline_normals(points):
    """Outward directions at the corners of a counter-clockwise outline: the average of the two edges'."""
    n = len(points)
    result = []
    for i in range(n):
        a, b, c = Vector(points[i - 1]), Vector(points[i]), Vector(points[(i + 1) % n])
        e0, e1 = (b - a).normalized(), (c - b).normalized()
        out = Vector((e0.y + e1.y, -(e0.x + e1.x)))
        result.append(out.normalized())
    return result


# The tier at the back left: its outline (counter-clockwise seen from above); the edge from point 9 to
# point 0 is its straight front, where the steps meet it.
TIER = [(-0.1, 0.5), (0.7, 1.2), (1.0, 2.4), (0.4, 3.6), (-0.8, 4.2), (-2.2, 4.0), (-3.2, 3.0), (-3.3, 1.7),
        (-2.6, 0.9), (-2.1, 0.5)]
TIER_TOP = 1.2
ISLAND_RADIUS = 5.0


def island_radius(angle):
    return ISLAND_RADIUS + 0.45 * noise.noise(Vector((math.cos(angle), math.sin(angle), 0.5)) * 1.3)


def island():
    """The grass top (a 6 x 6 grid bent into a disc), its jagged lip and cliff, and a cone underneath."""
    bm = bmesh.new()
    cells = 6
    grid = {}
    for i in range(cells + 1):
        for j in range(cells + 1):
            u, v = 2 * i / cells - 1, 2 * j / cells - 1
            x, y = u * math.sqrt(1 - v * v / 2), v * math.sqrt(1 - u * u / 2)     # the square into a disc
            r = island_radius(math.atan2(y, x))
            grid[i, j] = bm.verts.new((x * r, y * r, ground_z(x * r, y * r)))
    solid = {k: COLLISION.verts.new(v.co) for k, v in grid.items()}
    for i in range(cells):
        for j in range(cells):
            corners = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            under_tier = all(inside(TIER, grid[c].co.x, grid[c].co.y) for c in corners)
            if under_tier:
                continue                         # hidden under the tier: neither drawn nor solid
            face_towards(bm, [grid[c] for c in corners], Vector((0, 0, 1)))
            COLLISION.faces.new([solid[c] for c in corners])
    # The rim, counter-clockwise, from the grid's border.
    border = [(i, 0) for i in range(cells)] + [(cells, j) for j in range(cells)] + \
             [(i, cells) for i in range(cells, 0, -1)] + [(0, j) for j in range(cells, 0, -1)]
    top = [grid[k] for k in border]
    outward = [Vector((v.co.x, v.co.y)).normalized() for v in top]
    grass, cliff, bottom = jagged_edge(bm, top, outward, seed=1)
    # No fence round the rim: the camera's arm hit it near the edge and pulled in (owner, 2026-12-12). The
    # wizard can walk off and falls; below 10 m down the game puts it back at the start (source/wizard_player.h).
    tip = bm.verts.new((0.3, -0.2, -3.4))
    under = [face_towards(bm, (bottom[i], bottom[(i + 1) % len(bottom)], tip),
                          Vector((bottom[i].co.x, bottom[i].co.y, -2.0))) for i in range(len(bottom))]
    return bm, grass, cliff, under


def tier():
    """The raised grass tier: a fan of grass round its middle, its lip and cliff down into the ground."""
    bm = bmesh.new()
    top = [bm.verts.new((x, y, TIER_TOP + 0.04 * noise.noise(Vector((x, y, 2.0))))) for x, y in TIER]
    middle = bm.verts.new((-1.0, 2.3, TIER_TOP + 0.05))
    for i in range(len(top)):
        face_towards(bm, (top[i], top[(i + 1) % len(top)], middle), Vector((0, 0, 1)))
    collide_faces([v.co for v in top] + [middle.co],
                  [(i, (i + 1) % len(top), len(top)) for i in range(len(top))])
    grass, cliff, _ = jagged_edge(bm, top, outline_normals(TIER), reach=0.15, cliff_to=-0.05,
                                  skip_teeth=(len(TIER) - 1,), seed=2)
    # The tier's sides in the collision mesh: plain walls from the ground to its top.
    for (x0, y0), (x1, y1) in zip(TIER, TIER[1:] + TIER[:1]):
        collide_faces([(x0, y0, -0.1), (x1, y1, -0.1), (x1, y1, TIER_TOP), (x0, y0, TIER_TOP)], [(0, 1, 2, 3)])
    return bm, grass, cliff


def split_materials(bm, groups):
    """Gives the faces of each group its material slot (groups: (slot, faces))."""
    for slot, faces in groups:
        for f in faces:
            f.material_index = slot


def add_grounds():
    bm, grass, cliff, under = island()
    top = [f for f in bm.faces if f not in set(grass) | set(cliff) | set(under)]
    split_materials(bm, [(0, top + grass), (1, cliff + under)])
    mesh = bpy.data.meshes.new("Island")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(GRASS)
    mesh.materials.append(CLIFF)
    obj = bpy.data.objects.new("Island", mesh)
    bpy.context.scene.collection.objects.link(obj)
    parts.append(obj)

    bm, grass, cliff = tier()
    top = [f for f in bm.faces if f not in set(grass) | set(cliff)]
    split_materials(bm, [(0, top + grass), (1, cliff)])
    mesh = bpy.data.meshes.new("Tier")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(GRASS)
    mesh.materials.append(CLIFF)
    obj = bpy.data.objects.new("Tier", mesh)
    bpy.context.scene.collection.objects.link(obj)
    parts.append(obj)


add_grounds()


def column(x, y, z0, height, radius, seed, tilt=4.0):
    """A faceted rock column: six uneven sides, a bevelled top (a chamfer ring), a low point in the middle
    of its top. 30 triangles. One box in the collision mesh."""
    rng = random.Random(seed)
    bm = bmesh.new()
    turn = rng.uniform(0, 60)
    radii = [radius * rng.uniform(0.85, 1.12) for _ in range(6)]
    rings = []
    for z, scale in ((z0 - 0.15, 1.0), (z0 + height - 0.16, 1.0), (z0 + height, 0.7)):
        rings.append([bm.verts.new((x + radii[k] * scale * math.cos(math.radians(turn + 60 * k)),
                                    y + radii[k] * scale * math.sin(math.radians(turn + 60 * k)), z))
                      for k in range(6)])
    centre = bm.verts.new((x, y, z0 + height + 0.04))
    for lower, upper in zip(rings, rings[1:]):
        for k in range(6):
            j = (k + 1) % 6
            mid = (lower[k].co + upper[j].co) / 2
            face_towards(bm, (lower[k], lower[j], upper[j], upper[k]), mid - Vector((x, y, mid.z - 0.3)))
    for k in range(6):
        face_towards(bm, (rings[2][k], rings[2][(k + 1) % 6], centre), Vector((0, 0, 1)))
    lean = Matrix.Rotation(math.radians(rng.uniform(-tilt, tilt)), 4, "X") @ \
        Matrix.Rotation(math.radians(rng.uniform(-tilt, tilt)), 4, "Y")
    bmesh.ops.transform(bm, matrix=Matrix.Translation((x, y, z0)) @ lean @ Matrix.Translation((-x, -y, -z0)),
                        verts=bm.verts)
    roughen(bm, 0.03, seed)
    r = max(radii) * 0.9
    collide_box((x - r, y - r, z0), (x + r, y + r, z0 + height + 0.02))
    return add_object("Column%d" % seed, bm, ROCK)


COLUMNS = [  # x, y, base, height, radius
    (0.3, 3.3, TIER_TOP, 2.4, 0.5), (-0.6, 3.75, TIER_TOP, 3.4, 0.55), (0.75, 2.5, TIER_TOP, 1.6, 0.42),
    (3.2, 0.9, 0.0, 2.8, 0.55), (3.7, -0.2, 0.0, 1.9, 0.48), (2.55, 1.75, 0.0, 1.3, 0.42),
    (1.7, -1.9, 0.0, 0.45, 0.45), (2.5, -1.1, 0.0, 0.9, 0.42), (-3.5, -1.6, 0.0, 2.0, 0.5),
]
for i, (x, y, z0, h, r) in enumerate(COLUMNS):
    column(x, y, z0, h, r, seed=10 + i)


def step(i, x0, x1, y0, y1, height):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(x1 - x0, y1 - y0, height + 0.1), verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:] + bm.verts[:], offset=0.06, segments=1, profile=0.5, affect="EDGES")
    roughen(bm, 0.035, 30 + i)
    turn = Matrix.Rotation(math.radians((-3, 4, -2)[i]), 4, "Z")
    bmesh.ops.transform(bm, matrix=Matrix.Translation(((x0 + x1) / 2, (y0 + y1) / 2, (height - 0.1) / 2)) @ turn,
                        verts=bm.verts)
    bm.normal_update()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.z < -0.9], context="FACES")   # under the ground
    return add_object("Step%d" % i, bm, STONE)


# Three steps of 0.3 m up to the tier's 1.2 m; they collide as one ramp (39 degrees; a body climbs up to 45).
for i in range(3):
    step(i, -1.65, -0.55, -1.0 + 0.5 * i, 0.65, 0.3 * (i + 1))
collide_ramp(-1.65, -0.55, -1.0, 0.5, TIER_TOP)


def boulder(x, y, size, seed):
    """A faceted boulder: an icosahedron (20 triangles) squashed and pushed about."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1.0)
    rng = random.Random(seed)
    bmesh.ops.transform(bm, matrix=Matrix.Translation((x, y, size * 0.25)) @
                        Matrix.Rotation(rng.uniform(0, 6.3), 4, "Z") @ Matrix.Diagonal((size, size * 0.8, size * 0.6, 1)),
                        verts=bm.verts)
    roughen(bm, size * 0.12, seed)
    collide_box((x - size * 0.8, y - size * 0.7, 0), (x + size * 0.8, y + size * 0.7, size * 0.8))
    return add_object("Boulder%d" % seed, bm, STONE)


for i, (x, y, s) in enumerate([(-0.1, -1.7, 0.42), (-3.0, 0.1, 0.55), (1.0, -3.5, 0.5)]):
    boulder(x, y, s, seed=40 + i)


# --- One object, so far without the leaves (they need the ground's heights first) -----------------

def ground_height_at(x, y):
    """The height of whatever is below (x, y), or None."""
    depsgraph = bpy.context.evaluated_depsgraph_get()
    hit, location, *_ = bpy.context.scene.ray_cast(depsgraph, Vector((x, y, 10.0)), Vector((0, 0, -1)))
    return location.z if hit else None


def leaf_clump(x, y, seed, leaves=6):
    """Big leaves round a point, arching out and drooping at the tips, each a diamond folded along its
    middle (2 triangles), with its back faces too (2 more): seen from above or below."""
    rng = random.Random(seed)
    base_z = (ground_height_at(x, y) or 0.0) - 0.02
    bm = bmesh.new()
    for k in range(leaves):
        a = 2 * math.pi * k / leaves + rng.uniform(-0.3, 0.3)
        rise = math.radians(rng.uniform(25, 55))
        length = rng.uniform(0.5, 0.8)
        d = Vector((math.cos(a) * math.cos(rise), math.sin(a) * math.cos(rise), math.sin(rise)))
        side = Vector((-math.sin(a), math.cos(a), 0)) * rng.uniform(0.13, 0.17)
        base = Vector((x, y, base_z)) + d * 0.04
        tip = base + d * length - Vector((0, 0, 0.18 * length))
        mid = base + d * length * 0.45 + Vector((0, 0, 0.06))
        up = Vector((-d.x * d.z, -d.y * d.z, d.x * d.x + d.y * d.y))     # the leaf's upper side
        # The back is a second copy of the leaf (BMesh allows one face per set of vertices).
        for facing in (up, -up):
            b, t = bm.verts.new(base), bm.verts.new(tip)
            left, right = bm.verts.new(mid + side), bm.verts.new(mid - side)
            for half in ((b, left, t), (b, t, right)):
                face_towards(bm, half, facing)
    return add_object("Leaves%d" % seed, bm, LEAF)


for i, (x, y) in enumerate([(2.7, 0.2), (-2.3, -0.6), (1.05, 1.95), (-3.3, -0.7), (3.0, -1.6), (-1.95, 0.1),
                            (-0.3, 4.4)]):
    leaf_clump(x, y, seed=50 + i)


def crystal_cluster(x, y, seed):
    """The mystic mood: three pointed four-sided crystals leaning out of the ground (12 triangles each).
    One box in the collision mesh."""
    rng = random.Random(seed)
    base_z = (ground_height_at(x, y) or 0.0) - 0.05
    bm = bmesh.new()
    for k in range(3):
        height = rng.uniform(0.35, 0.75) * (1.3 if k == 0 else 1.0)
        width = rng.uniform(0.07, 0.11)
        a = 2 * math.pi * k / 3 + rng.uniform(-0.4, 0.4)
        lean = 0.0 if k == 0 else rng.uniform(0.25, 0.5)
        foot = Vector((x + 0.12 * math.cos(a) * (k > 0), y + 0.12 * math.sin(a) * (k > 0), base_z))
        axis = Vector((math.cos(a) * lean, math.sin(a) * lean, 1.0)).normalized()
        side = axis.cross(Vector((0, 0, 1)) if lean else Vector((1, 0, 0))).normalized()
        other = axis.cross(side)
        ring = lambda along: [bm.verts.new(foot + axis * along + (side * math.cos(j * math.pi / 2 + 0.8) +
                                                                   other * math.sin(j * math.pi / 2 + 0.8)) * width)
                              for j in range(4)]
        low, high = ring(0.0), ring(height * 0.75)
        tip = bm.verts.new(foot + axis * height)
        for j in range(4):
            jj = (j + 1) % 4
            out = (low[j].co + low[jj].co) / 2 - foot
            face_towards(bm, (low[j], low[jj], high[jj], high[j]), out - axis * out.dot(axis))
            face_towards(bm, (high[j], high[jj], tip), out)
    collide_box((x - 0.3, y - 0.3, base_z), (x + 0.3, y + 0.3, base_z + 0.6))
    return add_object("Crystals%d" % seed, bm, CRYSTAL)


def floating_rock(x, y, z, radius, seed):
    """The mystic mood: a chunk of grass-topped rock hanging in the air, a faceted cone to a point below
    (24 triangles). Out of reach: no collision."""
    rng = random.Random(seed)
    bm = bmesh.new()
    turn = rng.uniform(0, 60)
    radii = [radius * rng.uniform(0.8, 1.15) for _ in range(6)]
    top = [bm.verts.new((x + radii[k] * math.cos(math.radians(turn + 60 * k)),
                         y + radii[k] * math.sin(math.radians(turn + 60 * k)), z + rng.uniform(-0.05, 0.05)))
           for k in range(6)]
    mid = [bm.verts.new((x + 0.7 * radii[k] * math.cos(math.radians(turn + 60 * k + 20)),
                         y + 0.7 * radii[k] * math.sin(math.radians(turn + 60 * k + 20)), z - radius * 0.6))
           for k in range(6)]
    centre = bm.verts.new((x, y, z + 0.05))
    point = bm.verts.new((x + rng.uniform(-0.2, 0.2), y + rng.uniform(-0.2, 0.2), z - radius * 1.8))
    for k in range(6):
        j = (k + 1) % 6
        out = Vector((top[k].co.x - x, top[k].co.y - y, 0))
        face_towards(bm, (top[k], top[j], centre), Vector((0, 0, 1)))
        face_towards(bm, (top[k], top[j], mid[j], mid[k]), out)
        face_towards(bm, (mid[k], mid[j], point), out - Vector((0, 0, 1)))
    return add_object("Floating%d" % seed, bm, ROCK)


if MYSTIC:
    for i, (x, y) in enumerate([(1.9, 0.3), (-2.9, -0.2), (-2.3, 3.0), (2.2, -3.0), (-1.9, -3.2)]):
        crystal_cluster(x, y, seed=60 + i)
    for i, (x, y, z, r) in enumerate([(2.6, 4.8, 3.6, 0.8), (-3.9, 3.8, 4.4, 1.0), (4.6, -1.9, 2.6, 0.6)]):
        floating_rock(x, y, z, r, seed=70 + i)

bpy.ops.object.select_all(action="DESELECT")
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
clearing = bpy.context.view_layer.objects.active
clearing.name = "Clearing"
clearing.data.name = "Clearing"
bpy.ops.object.shade_flat()
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.delete_loose()                           # the grid's corners under the tier
bpy.ops.mesh.select_all(action="SELECT")              # (deleting cleared the selection)
# Islands at least 8 texels apart at 512: a Compressed4x4 block (4 x 4 texels) never spans two of them.
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.02, area_weight=0.0)
bpy.ops.object.mode_set(mode="OBJECT")

# Less of the texture for faces seen less: scale each face's coordinates about the origin by its weight
# (faces of one island scale alike, so islands stay whole), then pack again, which keeps the sizes'
# proportions while filling the square.
# The weight by material, and for the cliff by height (the island's underside is below 1.5 m down). A
# per-face attribute set on each part didn't survive the join (every value read back 0).
WEIGHT_OF = {GRASS.name: "top", ROCK.name: "rock", STONE.name: "stone", LEAF.name: "leaf", "Crystal": "crystal"}
slots = [m.name for m in clearing.data.materials]
uv_layer = clearing.data.uv_layers.active.data
for poly in clearing.data.polygons:
    name = slots[poly.material_index]
    w = UV_WEIGHT[WEIGHT_OF.get(name) or ("under" if poly.center.z < -1.5 else "cliff")]
    for li in poly.loop_indices:
        uv_layer[li].uv = uv_layer[li].uv * w
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.pack_islands(rotate=True, margin=0.02)
bpy.ops.object.mode_set(mode="OBJECT")
triangles = sum(len(p.vertices) - 2 for p in clearing.data.polygons)
print("clearing: %d triangles" % triangles)


# --- Cards: grass tufts and hanging vines ----------------------------------------------------------
# Cut-out pictures drawn here (tuft.png 64 x 64, vine.png 32 x 128), on cards whose light is baked into
# their vertex colours (below), which the DS multiplies with the picture. They stand in the scene during
# the clearing's bake, so their shadows fall into its texture.

def draw_image(name, width, height, draw):
    img = bpy.data.images.new(name, width, height, alpha=True)
    px = [0.0] * (width * height * 4)

    def plot(xx, yy, colour):
        if 0 <= xx < width and 0 <= yy < height:
            i = (yy * width + xx) * 4
            px[i:i + 4] = [*colour, 1.0]
    draw(plot)
    img.pixels = px
    img.filepath_raw = os.path.join(here, name + ".png")
    img.file_format = "PNG"
    img.save()
    return img


def tuft_picture(plot):
    """Seven thick blades from the bottom edge, curving, deep green at the root to yellow-green at the tip:
    chunkier than the look test's, in the cartoony style."""
    rng = random.Random(7)
    for _ in range(7):
        root = rng.uniform(16, 48)
        lean = rng.uniform(-16, 16)
        height = rng.uniform(36, 62)
        width = rng.uniform(4.0, 5.5)
        for yy in range(int(height)):
            f = yy / height
            cx = root + lean * f * f
            w = width * (1.0 - f) + 0.8
            colour = tuple(r + (q - r) * f for r, q in zip(*PALETTE["tuft"]))   # root to tip
            for xx in range(int(cx - w), int(cx + w) + 1):
                plot(xx, yy, colour)


def vine_picture(plot):
    """A vine hanging from the top: a wavy stem and pairs of round leaves, lighter at the bottom."""
    for yy in range(128):
        f = yy / 127
        cx = 16 + 5 * math.sin(yy * 0.11)
        for xx in range(int(cx - 1), int(cx + 2)):
            plot(xx, yy, PALETTE["vine"][0])
        if yy % 14 == 7:
            for side in (-1, 1):
                lx, ly = cx + side * 6, yy
                for dx in range(-5, 6):
                    for dy in range(-4, 5):
                        if (dx / 5) ** 2 + (dy / 4) ** 2 <= 1:
                            top, bottom = PALETTE["vine"][1:]
                            plot(int(lx + dx), int(ly + dy), tuple(a + (b - a) * f for a, b in zip(top, bottom)))


TUFT_IMAGE = draw_image("tuft" + SUFFIX, 64, 64, tuft_picture)
VINE_IMAGE = draw_image("vine" + SUFFIX, 32, 128, vine_picture)


def cutout_material(name, image):
    """For Cycles: the picture's colour, its alpha cutting the card, lit from both sides like a leaf."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    tex = t.nodes.new("ShaderNodeTexImage")
    tex.image = image
    leaf = t.nodes.new("ShaderNodeMixShader")
    leaf.inputs["Fac"].default_value = 0.35
    diffuse, through = t.nodes.new("ShaderNodeBsdfDiffuse"), t.nodes.new("ShaderNodeBsdfTranslucent")
    t.links.new(tex.outputs["Color"], diffuse.inputs["Color"])
    t.links.new(tex.outputs["Color"], through.inputs["Color"])
    t.links.new(diffuse.outputs[0], leaf.inputs[1])
    t.links.new(through.outputs[0], leaf.inputs[2])
    cut = t.nodes.new("ShaderNodeMixShader")
    t.links.new(tex.outputs["Alpha"], cut.inputs["Fac"])
    t.links.new(t.nodes.new("ShaderNodeBsdfTransparent").outputs[0], cut.inputs[1])
    t.links.new(leaf.outputs[0], cut.inputs[2])
    t.links.new(cut.outputs[0], t.nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    return m


def card(bm, uv, corners, slot):
    f = bm.faces.new([bm.verts.new(c) for c in corners])
    f.material_index = slot
    for loop, t in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
        loop[uv].uv = t


def cards(count=34, seed=3):
    rng = random.Random(seed)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    placed = tries = 0
    while placed < count and tries < 4000:
        tries += 1
        x, y = rng.uniform(-4.6, 4.6), rng.uniform(-4.6, 4.6)
        if math.hypot(x, y) > ISLAND_RADIUS - 0.6 or on_path(x, y) or \
                noise.noise(Vector((x, y, 0)) * 0.7) < -0.1:                # clumps, none on the path
            continue
        z = ground_height_at(x, y)
        if z is None or (z > 0.15 and abs(z - TIER_TOP) > 0.1):           # on stone: no
            continue
        size = rng.uniform(0.8, 1.2)
        w, h = 0.36 * size, 0.3 * size
        turn = rng.uniform(0, math.pi)
        for a in (turn, turn + math.pi / 2):
            dx, dy = math.cos(a) * w / 2, math.sin(a) * w / 2
            # Each bottom corner just above the ground under it: below, it would bake black.
            z0 = (ground_height_at(x - dx, y - dy) or z) + 0.01
            z1 = (ground_height_at(x + dx, y + dy) or z) + 0.01
            card(bm, uv, [(x - dx, y - dy, z0), (x + dx, y + dy, z1), (x + dx, y + dy, z1 + h), (x - dx, y - dy, z0 + h)], 0)
        placed += 1
    # Vines down the tier's sides that face the start, flat against the cliff, 5 cm out.
    normals = outline_normals(TIER)
    for i in (0, 1, 6, 7, 8):
        (x0, y0), (x1, y1) = TIER[i], TIER[(i + 1) % len(TIER)]
        out = (normals[i] + normals[(i + 1) % len(TIER)]).normalized()
        cx, cy = (x0 + x1) / 2 + out.x * 0.12, (y0 + y1) / 2 + out.y * 0.12
        along = Vector((x1 - x0, y1 - y0)).normalized() * 0.2
        top, bottom = TIER_TOP - 0.12, TIER_TOP - 1.05
        card(bm, uv, [(cx - along.x, cy - along.y, bottom), (cx + along.x, cy + along.y, bottom),
                      (cx + along.x, cy + along.y, top), (cx - along.x, cy - along.y, top)], 1)
    mesh = bpy.data.meshes.new("Cards")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(cutout_material("TuftBake", TUFT_IMAGE))
    mesh.materials.append(cutout_material("VineBake", VINE_IMAGE))
    obj = bpy.data.objects.new("Cards", mesh)
    bpy.context.scene.collection.objects.link(obj)
    print("clearing: %d tufts" % placed)
    return obj


cards_obj = cards()


# --- Light and the bake ----------------------------------------------------------------------------

scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.view_settings.view_transform = "Standard"       # the bake's colours are written as they are
lighting.add_bake_light(scene, MOOD)

baked = bpy.data.images.new(STEM + "_baked", TEXTURE_SIZE, TEXTURE_SIZE, alpha=False)
for m in (GRASS, CLIFF, ROCK, STONE, LEAF) + ((CRYSTAL,) if MYSTIC else ()):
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
bake.use_pass_emit = True                             # the mystic mood's glows; the day has none
bake.margin = 8
bpy.ops.object.select_all(action="DESELECT")
clearing.select_set(True)
bpy.context.view_layer.objects.active = clearing
bpy.ops.object.bake(type="COMBINED")
baked.filepath_raw = os.path.join(here, STEM + "_baked.png")
baked.file_format = "PNG"
baked.save()

# The cards' light, into their vertex colours: the light alone (no colour pass), so the DS's texture x
# vertex colour gives picture x light, scaled by CARD_LIGHT so full sun stays under 1 (the DS's colours
# stop there); the pictures are drawn bright to make up for it. A plain leaf material for this bake,
# without the cut-out: a vertex sits at a card's corner, where the picture is see-through, and Cycles would
# find no surface there to light.
CARD_LIGHT = 1.0 if MYSTIC else 0.5                  # the night is dim: its light needs no scaling down
leaf = bpy.data.materials.new("CardLight")
leaf.use_nodes = True
lt = leaf.node_tree
lt.nodes.clear()
leaf_mix = lt.nodes.new("ShaderNodeMixShader")
leaf_mix.inputs["Fac"].default_value = 0.35
lt.links.new(lt.nodes.new("ShaderNodeBsdfDiffuse").outputs[0], leaf_mix.inputs[1])
lt.links.new(lt.nodes.new("ShaderNodeBsdfTranslucent").outputs[0], leaf_mix.inputs[2])
lt.links.new(leaf_mix.outputs[0], lt.nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
card_materials = list(cards_obj.data.materials)
cards_obj.data.materials.clear()
cards_obj.data.materials.append(leaf)
cards_obj.data.materials.append(leaf)
colours = cards_obj.data.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
cards_obj.data.color_attributes.active_color = colours
bpy.ops.object.select_all(action="DESELECT")
cards_obj.select_set(True)
bpy.context.view_layer.objects.active = cards_obj
bake.use_pass_color = False
bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"}, target="VERTEX_COLORS")
for c in colours.data:
    r, g, b, _ = c.color
    c.color = (min(1.0, r * CARD_LIGHT), min(1.0, g * CARD_LIGHT), min(1.0, b * CARD_LIGHT), 1.0)
lights = sorted(c.color[1] for c in colours.data)
print("clearing: card light %.2f .. %.2f, median %.2f (green, after scaling)" % (lights[0], lights[-1],
                                                                              lights[len(lights) // 2]))
cards_obj.data.materials.clear()
for m in card_materials:
    cards_obj.data.materials.append(m)

# Cycles' own picture from the starting view (scenes/play.scene.json: the camera 3.6 m behind and above
# the wizard at the island's front, looking along +y, tilted 24 degrees down; 55 degrees from bottom to top).
cam_data = bpy.data.cameras.new("View")
cam_data.sensor_fit = "VERTICAL"
cam_data.angle = math.radians(55)
cam = bpy.data.objects.new("View", cam_data)
scene.collection.objects.link(cam)
look_at, pitch, dist = Vector((0.3, -2.8, 0.6)), math.radians(24), 3.6
cam.location = look_at + Vector((0, -dist * math.cos(pitch), dist * math.sin(pitch)))
cam.rotation_euler = (look_at - cam.location).to_track_quat("-Z", "Y").to_euler()
scene.camera = cam
scene.render.resolution_x, scene.render.resolution_y = 256, 192
scene.render.filepath = os.path.join(here, STEM + "_cycles.png")
scene.cycles.samples = 128
bpy.ops.render.render(write_still=True)


# --- The models the game gets ----------------------------------------------------------------------

lit = bpy.data.materials.new("Clearing")
lit.use_nodes = True
lit.use_backface_culling = True                       # glTF: not double-sided, so the DS culls back faces
nodes = lit.node_tree.nodes
nodes.clear()
tex = nodes.new("ShaderNodeTexImage")
tex.image = baked
tex.interpolation = "Closest"
lit.node_tree.links.new(tex.outputs["Color"], nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
clearing.data.materials.clear()
clearing.data.materials.append(lit)
for p in clearing.data.polygons:
    p.material_index = 0


def card_material(name, image):
    """Double-sided (a card is seen from both sides): the picture times the baked light."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nodes_ = m.node_tree.nodes
    nodes_.clear()
    tex_ = nodes_.new("ShaderNodeTexImage")
    tex_.image = image
    tex_.interpolation = "Closest"
    light = nodes_.new("ShaderNodeVertexColor")
    light.layer_name = "Col"
    times = nodes_.new("ShaderNodeMix")
    times.data_type = "RGBA"
    times.blend_type = "MULTIPLY"
    times.inputs["Factor"].default_value = 1.0
    m.node_tree.links.new(tex_.outputs["Color"], times.inputs[6])
    m.node_tree.links.new(light.outputs["Color"], times.inputs[7])
    m.node_tree.links.new(times.outputs[2], nodes_.new("ShaderNodeOutputMaterial").inputs["Surface"])
    return m


cards_obj.data.materials.clear()
cards_obj.data.materials.append(card_material("Tufts", TUFT_IMAGE))
cards_obj.data.materials.append(card_material("Vines", VINE_IMAGE))

solid_mesh = bpy.data.meshes.new("Clearing-colonly")
COLLISION.to_mesh(solid_mesh)
COLLISION.free()
solid = bpy.data.objects.new("Clearing-colonly", solid_mesh)
scene.collection.objects.link(solid)
print("clearing: collision %d triangles" % sum(len(p.vertices) - 2 for p in solid_mesh.polygons))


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
        columns.append((lo, hi, len(pts) - 2))
    worst, where = 0, None
    reach = radius + move
    steps = [i * 0.1 for i in range(-55, 56)]
    for x in steps:
        for y in steps:
            if math.hypot(x, y) > ISLAND_RADIUS + 0.5:
                continue
            q_lo = [math.floor((x - reach) / cell), math.floor((y - reach) / cell)]
            q_hi = [math.floor((x + reach) / cell), math.floor((y + reach) / cell)]
            count = sum(n for lo, hi, n in columns if all(lo[k] <= q_hi[k] and hi[k] >= q_lo[k] for k in range(2)))
            if count > worst:
                worst, where = count, (round(x, 1), round(y, 1))
    return worst, where


for cell in (0.5, 1.0):
    worst, where = most_triangles_near_a_body(solid_mesh, cell)
    print("clearing: at most %d collision triangles near a body with %.1f m cells (the engine takes 48), at %s"
          % (worst, cell, where))
    if worst > 48:
        raise SystemExit("clearing: the collision mesh is too dense near %s" % (where,))

for objs, path in (((clearing, solid), out), ((cards_obj,), os.path.join(here, "cards%s.glb" % SUFFIX))):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objs:
        obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, use_selection=True,
                              export_materials="EXPORT", export_image_format="AUTO",
                              export_vertex_color="MATERIAL")
print("clearing: wrote %s (%d triangles, cards %d)" % (out, triangles,
                                                       sum(len(p.vertices) - 2 for p in cards_obj.data.polygons)))
