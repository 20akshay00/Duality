# Makes models/courtyard.glb (the docs site's second tutorial, site/tutorial-3d/): a small paved courtyard
# on a floating island at night, in examples/hedge_wizard's cartoony "mystic" look, its light baked by Cycles
# into one 512 x 512 texture that the DS shows unlit. The pieces, materials and bake steps are the wizard
# example's kit (examples/hedge_wizard/models, its AGENTS.md); what is here is only the courtyard's layout.
#
# The parts: a round grass island with a jagged lip over an earth cliff; a square of paving stones in its
# middle; low broken walls of sandstone blocks on three sides (the front, towards the start, is open), with
# a gap in the back wall; rock columns at the walls' ends and corners; a round well in the middle whose water glows, the
# wisp's path runs round it; glowing crystals, boulders and leaf clumps outside the walls; rock islands
# floating above.
#
# Also written: cards.glb (grass tufts and vines), and for comparing by eye courtyard_baked.png (the texture)
# and courtyard_cycles.png (Cycles' own picture from the starting view, 256 x 192).
#
# Run with Blender 4.x from this folder (about a minute on the CPU):
#
#     blender --background --factory-startup --python courtyard_blender.py -- courtyard.glb
#
# Blender's z is up; the export turns it to the game's y (Blender's +y becomes the game's -z).

import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

KIT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "examples", "wizard", "models")
sys.path.insert(0, os.path.normpath(KIT))
# noqa: E402 below: the kit's modules are found through KIT.
import level_bake  # noqa: E402
import level_cards  # noqa: E402
from level_shapes import (Level, boulder, column, crystal_cluster, face_towards, floating_rock,  # noqa: E402
                          ground_height_at, jagged_edge, leaf_clump, roughen, split_materials)
from shader_nodes import bump, math_node, mix_colour, new_material, noise_node, ramp_node, separate, steps_ramp  # noqa: E402
from style_materials import PALETTES, UV_WEIGHT, level_materials  # noqa: E402

out = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
here = os.path.dirname(out)
STEM = os.path.splitext(os.path.basename(out))[0]
bpy.ops.wm.read_factory_settings(use_empty=True)

MOOD = "mystic"
TEXTURE_SIZE = 512
SAMPLES = 256
PALETTE = PALETTES[MOOD]

ISLAND_RADIUS = 6.2
SQUARE = 3.8                     # the paving runs from -SQUARE to SQUARE in x and y
PAVING_TOP = 0.05
WALL = 0.32                      # the walls' thickness
WELL_RADIUS = 0.62
WELL_HEIGHT = 0.55


def on_square(x, y, margin=0.0):
    return abs(x) < SQUARE + margin and abs(y) < SQUARE + margin


# --- Materials: the kit's, the paving and the well's water ------------------------------------------

def paving_material():
    """Irregular flagstones: Voronoi cells about 0.6 m across, each slab one of three stone tones (picked by
    the cell's own random value, so a slab is one flat patch), a dark joint between them, and moss in big
    patches that creeps along the joints."""
    m, t, p, coord = new_material("Paving")
    cells = t.nodes.new("ShaderNodeTexVoronoi")
    cells.inputs["Scale"].default_value = 1.6
    cells.inputs["Randomness"].default_value = 0.8
    t.links.new(coord, cells.inputs["Vector"])
    edges = t.nodes.new("ShaderNodeTexVoronoi")
    edges.feature = "DISTANCE_TO_EDGE"
    edges.inputs["Scale"].default_value = 1.6
    edges.inputs["Randomness"].default_value = 0.8
    t.links.new(coord, edges.inputs["Vector"])
    lo, hi = PALETTE["stone"]
    mid = tuple((a + b) / 2 for a, b in zip(lo, hi))
    pale = tuple(min(0.5, c * 1.15) for c in hi)
    slab = steps_ramp(t, separate(t, cells.outputs["Color"])[0], [(0.0, lo), (0.33, mid), (0.66, pale)])
    joint = ramp_node(t, edges.outputs["Distance"], 0.025, 0.045)            # 0 in a joint, 1 on a slab
    stone = mix_colour(t, joint, (*PALETTE["deep"], 1), slab)
    moss_patch = ramp_node(t, noise_node(t, coord, 0.7), 0.52, 0.6)
    near_joint = ramp_node(t, edges.outputs["Distance"], 0.12, 0.05)
    moss = math_node(t, "MULTIPLY", moss_patch, math_node(t, "MAXIMUM", near_joint, ramp_node(t, noise_node(t, coord, 0.7), 0.6, 0.68)))
    moss_colour = PALETTE["grass"][1][1]
    t.links.new(mix_colour(t, moss, stone, (*moss_colour, 1)), p.inputs["Base Color"])
    bump(t, p, joint, 0.6)
    return m


def water_material():
    """The well's water: a glow in the crystals' cyan, so the bake spreads its light over the stones round
    it, rippled in big rings."""
    m, t, p, coord = new_material("Water")
    rings = ramp_node(t, noise_node(t, coord, 3.0, 0.0), 0.4, 0.6)
    colour = mix_colour(t, rings, (0.10, 0.55, 0.60, 1), (0.30, 0.95, 0.90, 1))
    t.links.new(colour, p.inputs["Base Color"])
    t.links.new(colour, p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = 8.0
    return m


MATERIALS = level_materials(MOOD)
MATERIALS["paving"] = paving_material()
MATERIALS["water"] = water_material()
level = Level(MATERIALS)


# --- The ground: the island, the paving -------------------------------------------------------------

def ground_z(x, y):
    if on_square(x, y, 0.3):
        return 0.0                                             # flat under the paving
    return 0.08 * noise.noise(Vector((x, y, 0)) * 0.5)


def island_radius(angle):
    return ISLAND_RADIUS + 0.45 * noise.noise(Vector((math.cos(angle), math.sin(angle), 0.5)) * 1.3)


def island():
    """The grass top (a 6 x 6 grid bent into a disc), its jagged lip and cliff, and a cone underneath.
    Its collision is the grid, except under the paving, which has its own."""
    bm = bmesh.new()
    cells = 6
    grid = {}
    for i in range(cells + 1):
        for j in range(cells + 1):
            u, v = 2 * i / cells - 1, 2 * j / cells - 1
            x, y = u * math.sqrt(1 - v * v / 2), v * math.sqrt(1 - u * u / 2)     # the square into a disc
            r = island_radius(math.atan2(y, x))
            grid[i, j] = bm.verts.new((x * r, y * r, ground_z(x * r, y * r)))
    solid = {k: level.collision.verts.new(v.co) for k, v in grid.items()}
    for i in range(cells):
        for j in range(cells):
            corners = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            if all(on_square(grid[c].co.x, grid[c].co.y, -0.2) for c in corners):
                continue                                       # under the paving: neither drawn nor solid
            face_towards(bm, [grid[c] for c in corners], Vector((0, 0, 1)))
            level.collision.faces.new([solid[c] for c in corners])
    border = [(i, 0) for i in range(cells)] + [(cells, j) for j in range(cells)] + \
             [(i, cells) for i in range(cells, 0, -1)] + [(0, j) for j in range(cells, 0, -1)]
    top = [grid[k] for k in border]
    outward = [Vector((v.co.x, v.co.y)).normalized() for v in top]
    grass, cliff, bottom = jagged_edge(bm, top, outward, seed=1)
    tip = bm.verts.new((0.3, -0.2, -3.8))
    under = [face_towards(bm, (bottom[i], bottom[(i + 1) % len(bottom)], tip),
                          Vector((bottom[i].co.x, bottom[i].co.y, -2.0))) for i in range(len(bottom))]
    return bm, grass, cliff, under


def paving():
    """The square of slabs: a low block with bevelled edges, 4 x 4 faces on top so the bake has room."""
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=4, y_segments=4, size=SQUARE)
    for v in bm.verts:
        v.co.z = PAVING_TOP
    rim = [e for e in bm.edges if e.is_boundary]
    sides = bmesh.ops.extrude_edge_only(bm, edges=rim)
    for v in [g for g in sides["geom"] if isinstance(g, bmesh.types.BMVert)]:
        v.co.z = -0.12
        v.co.x *= 1.015
        v.co.y *= 1.015
    bm.normal_update()
    for f in bm.faces:                                         # the top looks up, the sides outwards
        c = f.calc_center_median()
        want = Vector((0, 0, 1)) if c.z > PAVING_TOP - 0.01 else Vector((c.x, c.y, 0))
        if f.normal.dot(want) < 0:
            f.normal_flip()
    # Only its top collides: its sides are 5 cm, which a body steps up, and a box would put 10 triangles
    # in every cell of the collision grid (the engine takes 48 near a body).
    level.collide_faces([(-SQUARE, -SQUARE, PAVING_TOP), (SQUARE, -SQUARE, PAVING_TOP), (SQUARE, SQUARE, PAVING_TOP),
                         (-SQUARE, SQUARE, PAVING_TOP)], [(0, 1, 2, 3)])
    return level.add_object("Paving", bm, MATERIALS["paving"])


bm, grass, cliff, under = island()
top = [f for f in bm.faces if f not in set(grass) | set(cliff) | set(under)]
split_materials(bm, [(0, top + grass), (1, cliff + under)])
level.add_object("Island", bm, MATERIALS["grass"], MATERIALS["cliff"])
paving()


# --- Walls, columns, the well -----------------------------------------------------------------------

def wall_block(name, x0, y0, x1, y1, height, seed):
    """One sandstone block of a wall, from the paving up to `height`, pushed about; its
    hidden bottom removed. No collision: wall() gives each run of blocks one box."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(x1 - x0, y1 - y0, height), verts=bm.verts)
    roughen(bm, 0.04, seed)                                    # no bevel: 10 triangles a block, not 44
    rng = random.Random(seed)
    turn = Matrix.Rotation(math.radians(rng.uniform(-2.5, 2.5)), 4, "Z")
    bmesh.ops.transform(bm, matrix=Matrix.Translation(((x0 + x1) / 2, (y0 + y1) / 2, PAVING_TOP + height / 2 - 0.04))
                        @ turn, verts=bm.verts)
    bm.normal_update()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.z < -0.9], context="FACES")
    return level.add_object(name, bm, MATERIALS["stone"])


def wall(name, start, end, heights, seed):
    """A straight wall from `start` to `end` (along x or along y), in blocks of the given heights; a
    height of 0 leaves a gap. Each unbroken run of blocks is one box in the collision mesh, as tall as its
    tallest block (a box a block would take too many triangles where walls meet)."""
    (xa, ya), (xb, yb) = start, end
    n = len(heights)

    def span(u0, u1):
        if ya == yb:      # along x
            return (xa + (xb - xa) * u0, ya - WALL / 2), (xa + (xb - xa) * u1, ya + WALL / 2)
        return (xa - WALL / 2, ya + (yb - ya) * u0), (xa + WALL / 2, ya + (yb - ya) * u1)

    run = None                                             # (first block, tallest) of the run being walked
    for k, h in enumerate(heights + [0]):
        if h > 0:
            (x0, y0), (x1, y1) = span(k / n, (k + 1) / n)
            inset = 0.03
            wall_block("%s%d" % (name, k), min(x0, x1) + (inset if ya == yb else 0), min(y0, y1) + (0 if ya == yb else inset),
                       max(x0, x1) - (inset if ya == yb else 0), max(y0, y1) - (0 if ya == yb else inset), h, seed + k)
            run = (run[0] if run else k, max(h, run[1] if run else 0))
        elif run:
            (x0, y0), (x1, y1) = span(run[0] / n, k / n)
            level.collide_box((min(x0, x1), min(y0, y1), 0), (max(x0, x1), max(y0, y1), PAVING_TOP + run[1]))
            run = None


EDGE = SQUARE - 0.25                                   # the walls stand just inside the paving's edge
wall("Back", (-EDGE, EDGE), (EDGE, EDGE), [0.85, 1.0, 0.7, 0.0, 0.0, 0.9, 1.05, 0.6], seed=100)
wall("Left", (-EDGE, -1.2), (-EDGE, EDGE - 0.4), [0.5, 0.95, 0.8, 1.0], seed=120)
wall("Right", (EDGE, -1.2), (EDGE, EDGE - 0.4), [0.9, 0.0, 0.75, 1.0], seed=140)

# Columns at the walls' ends and corners (none beside the back wall's gap: their collision boxes on top of
# the walls' would pass the engine's 48 triangles near a body there).
for i, (x, y, h, r) in enumerate([(-EDGE, -1.45, 2.0, 0.36), (EDGE, -1.45, 2.4, 0.38), (-EDGE, EDGE, 2.8, 0.42),
                                  (EDGE, EDGE, 2.2, 0.40)]):
    column(level, x, y, PAVING_TOP, h, r, seed=10 + i, tilt=2.0)


def well():
    """An eight-sided ring of stone round glowing water: the outer wall, a rim on top, the inner wall
    down to the water. One box in the collision mesh (the bodies only go round it)."""
    bm = bmesh.new()
    sides = 8
    rings = []
    for r, z in ((WELL_RADIUS, PAVING_TOP - 0.04), (WELL_RADIUS, WELL_HEIGHT), (WELL_RADIUS - 0.16, WELL_HEIGHT),
                 (WELL_RADIUS - 0.16, WELL_HEIGHT - 0.22)):
        rings.append([bm.verts.new((r * math.cos(2 * math.pi * (k + 0.5) / sides),
                                    r * math.sin(2 * math.pi * (k + 0.5) / sides), z)) for k in range(sides)])
    wants = (lambda mid: Vector((mid.x, mid.y, 0)), lambda mid: Vector((0, 0, 1)), lambda mid: Vector((-mid.x, -mid.y, 0)))
    for (lower, upper), want in zip(zip(rings, rings[1:]), wants):
        for k in range(sides):
            j = (k + 1) % sides
            mid = (lower[k].co + upper[j].co) / 2
            face_towards(bm, (lower[k], lower[j], upper[j], upper[k]), want(mid))
    roughen(bm, 0.02, 7)
    stone_faces = list(bm.faces)
    water = face_towards(bm, rings[3], Vector((0, 0, 1)))
    split_materials(bm, [(0, stone_faces), (1, [water])])
    r = WELL_RADIUS
    level.collide_box((-r, -r, 0), (r, r, WELL_HEIGHT))
    return level.add_object("Well", bm, MATERIALS["stone"], MATERIALS["water"])


well()


# --- Outside the walls: crystals, boulders, leaves, floating rocks -----------------------------------

for i, (x, y) in enumerate([(-5.2, 1.4), (4.7, 1.0), (2.6, 4.7), (-4.9, -2.4)]):
    crystal_cluster(level, x, y, seed=60 + i)
for i, (x, y, s) in enumerate([(-4.9, -1.0, 0.5), (0.3, 5.2, 0.55)]):
    boulder(level, x, y, s, seed=40 + i)
for i, (x, y) in enumerate([(-4.4, 4.2), (4.8, -1.5), (1.6, 5.4)]):
    leaf_clump(level, x, y, seed=50 + i)
for i, (x, y, z, r) in enumerate([(3.4, 6.2, 3.4, 0.8), (-5.0, 5.0, 4.2, 1.0)]):
    floating_rock(level, x, y, z, r, seed=70 + i)


# --- One object, its texture shared out -------------------------------------------------------------

counts = {}
for o in level.parts:
    kind = o.name.rstrip("0123456789")
    counts[kind] = counts.get(kind, 0) + level_bake.triangles(o)
print("courtyard: triangles by part: %s" % ", ".join("%s %d" % kv for kv in sorted(counts.items())))
courtyard = level_bake.join_and_unwrap(level.parts, "Courtyard")
WEIGHT_OF = {"Grass": "top", "Paving": "top", "Rock": "rock", "Stone": "stone", "Leaf": "leaf",
             "Crystal": "crystal", "Water": "crystal"}
level_bake.share_texture(courtyard, lambda name, poly: UV_WEIGHT[WEIGHT_OF.get(name) or
                                                                  ("under" if poly.center.z < -1.5 else "cliff")])
triangles = level_bake.triangles(courtyard)
print("courtyard: %d triangles" % triangles)
if triangles > 1100:
    raise SystemExit("courtyard: %d triangles, over the 1100 left beside the player, lanterns and sky" % triangles)


# --- Cards: grass tufts on the island and vines down the outside of the walls ------------------------

TUFT_IMAGE = level_cards.draw_image(here, "tuft", 64, 64, level_cards.tuft_picture(PALETTE["tuft"]))
VINE_IMAGE = level_cards.draw_image(here, "vine", 32, 128, level_cards.vine_picture(PALETTE["vine"]))


def cards(count=30, seed=3):
    rng = random.Random(seed)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    placed = tries = 0
    while placed < count and tries < 4000:
        tries += 1
        x, y = rng.uniform(-5.6, 5.6), rng.uniform(-5.6, 5.6)
        if math.hypot(x, y) > ISLAND_RADIUS - 0.6 or on_square(x, y, 0.25) or \
                noise.noise(Vector((x, y, 0)) * 0.7) < -0.15:
            continue
        z = ground_height_at(x, y)
        if z is None or z > 0.15:                                  # on a boulder or a crystal: no
            continue
        size = rng.uniform(0.8, 1.2)
        w, h = 0.36 * size, 0.3 * size
        turn = rng.uniform(0, math.pi)
        for a in (turn, turn + math.pi / 2):
            dx, dy = math.cos(a) * w / 2, math.sin(a) * w / 2
            z0 = (ground_height_at(x - dx, y - dy) or z) + 0.01
            z1 = (ground_height_at(x + dx, y + dy) or z) + 0.01
            level_cards.card(bm, uv, [(x - dx, y - dy, z0), (x + dx, y + dy, z1), (x + dx, y + dy, z1 + h),
                                      (x - dx, y - dy, z0 + h)], 0)
        placed += 1
    # Vines hanging down the outside of the back and side walls, 4 cm off the stone.
    for x, y, nx, ny in [(-2.2, EDGE, 0, 1), (2.6, EDGE, 0, 1), (-EDGE, 1.3, -1, 0), (EDGE, 2.4, 1, 0)]:
        cx, cy = x + nx * (WALL / 2 + 0.04), y + ny * (WALL / 2 + 0.04)
        ax, ay = 0.2 * abs(ny), 0.2 * abs(nx)
        top_, bottom = PAVING_TOP + 0.7, PAVING_TOP + 0.02
        level_cards.card(bm, uv, [(cx - ax, cy - ay, bottom), (cx + ax, cy + ay, bottom), (cx + ax, cy + ay, top_),
                                  (cx - ax, cy - ay, top_)], 1)
    mesh = bpy.data.meshes.new("Cards")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(level_cards.cutout_material("TuftBake", TUFT_IMAGE))
    mesh.materials.append(level_cards.cutout_material("VineBake", VINE_IMAGE))
    obj = bpy.data.objects.new("Cards", mesh)
    bpy.context.scene.collection.objects.link(obj)
    print("courtyard: %d tufts" % placed)
    return obj


cards_obj = cards()


# --- The bake, the preview, the models the game gets -----------------------------------------------

baked = level_bake.bake_level(courtyard, list(MATERIALS.values()), MOOD, TEXTURE_SIZE, SAMPLES,
                              os.path.join(here, STEM + "_baked.png"))
level_cards.bake_card_light(cards_obj, 1.0, "courtyard")

# The starting view: the player at the courtyard's open front, the camera 4 m behind and above, looking
# along +y, tilted 22 degrees down.
level_bake.preview_render(os.path.join(here, STEM + "_cycles.png"), (0.0, -2.2, 0.5), 22, 4.0)

level_bake.show_baked(courtyard, baked, "Courtyard")
cards_obj.data.materials.clear()
cards_obj.data.materials.append(level_cards.card_material("Tufts", TUFT_IMAGE))
cards_obj.data.materials.append(level_cards.card_material("Vines", VINE_IMAGE))

solid = level_bake.collision_object(level, "Courtyard")
level_bake.check_collision(solid, ISLAND_RADIUS, "courtyard")

level_bake.export_glb((courtyard, solid), out)
level_bake.export_glb((cards_obj,), os.path.join(here, "cards.glb"))
print("courtyard: wrote %s (%d triangles, cards %d)" % (out, triangles, level_bake.triangles(cards_obj)))
