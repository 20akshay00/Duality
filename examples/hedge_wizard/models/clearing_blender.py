# Makes models/clearing.glb (3D-20 R1, examples/hedge_wizard): a small clearing in the game's cartoony look, a
# diorama about 10 m across with its light baked by Cycles into one 512 x 512 texture, shown unlit on the DS.
# The worked example of a level script: the shared pieces, materials and bake steps are in level_shapes.py,
# style_materials.py, level_cards.py and level_bake.py; what is here is only this clearing's layout.
#
# The parts: a round grass island whose edge is a jagged lip of grass overhanging an earth cliff (the island
# floats over a valley: the sky panorama, sky_blender.py); a raised grass tier at the back left with the
# same lip, reached by three stone steps; faceted rock columns, grass on their tops, in clusters; a few
# boulders; clumps of big leaves; an earth path from the front to the steps.
#
# Two moods from one script, the same shapes: "day" (the default: clearing.glb) and "mystic", an
# otherworldly night (clearing_mystic.glb): violet shade under a pale moon, teal grass, glowing crystal
# clusters whose light the bake spreads over the ground round them, rune veins glowing in the rock and
# rock islands floating above the clearing. The mood is the argument after the output file.
#
# Also written: cards.glb (grass tufts and hanging vines), and for comparing by eye clearing_baked.png (the
# texture) and clearing_cycles.png (Cycles' own picture from the starting view, 256 x 192).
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
from mathutils import Vector, noise

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# noqa: E402 below: the shared modules sit beside this script.
import level_bake  # noqa: E402
import level_cards  # noqa: E402
from level_shapes import (Level, boulder, column, crystal_cluster, face_towards, floating_rock,  # noqa: E402
                          ground_height_at, inside, jagged_edge, leaf_clump, outline_normals, split_materials,
                          stone_step)
from shader_nodes import math_node, noise_node, ramp_node, separate  # noqa: E402
from style_materials import PALETTES, UV_WEIGHT, level_materials  # noqa: E402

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
PALETTE = PALETTES[MOOD]


# The path: from the island's front edge to the foot of the steps (x about -1.1, y -1.0), curving.
def path_centre_x(y):
    return -1.1 + 0.08 * (y + 1.0) ** 2


def on_path(x, y):
    return -5.5 < y < -0.8 and abs(x - path_centre_x(y)) < 0.6


def path_mask(t, coord):
    """The path in the grass material: 1 on it, its edge wobbling, fading in from the island's front."""
    x, y, _ = separate(t, coord)
    centre = math_node(t, "ADD", math_node(t, "MULTIPLY", math_node(t, "POWER", math_node(t, "ADD", y, 1.0), 2.0), 0.08), -1.1)
    off = math_node(t, "ABSOLUTE", math_node(t, "SUBTRACT", x, centre))
    wobble = math_node(t, "MULTIPLY", math_node(t, "SUBTRACT", noise_node(t, coord, 1.4), 0.5), 0.5)
    across = ramp_node(t, math_node(t, "ADD", off, wobble), 0.5, 0.42)
    along = ramp_node(t, y, -0.7, -0.95)
    return math_node(t, "MULTIPLY", across, along)


MATERIALS = level_materials(MOOD, path_mask)
level = Level(MATERIALS)


# --- The ground: the island and the tier -----------------------------------------------------------

# The tier at the back left: its outline (counter-clockwise seen from above); the edge from point 9 to
# point 0 is its straight front, where the steps meet it.
TIER = [(-0.1, 0.5), (0.7, 1.2), (1.0, 2.4), (0.4, 3.6), (-0.8, 4.2), (-2.2, 4.0), (-3.2, 3.0), (-3.3, 1.7),
        (-2.6, 0.9), (-2.1, 0.5)]
TIER_TOP = 1.2
ISLAND_RADIUS = 5.0


def ground_z(x, y):
    return 0.08 * noise.noise(Vector((x, y, 0)) * 0.5)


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
    solid = {k: level.collision.verts.new(v.co) for k, v in grid.items()}
    for i in range(cells):
        for j in range(cells):
            corners = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            under_tier = all(inside(TIER, grid[c].co.x, grid[c].co.y) for c in corners)
            if under_tier:
                continue                         # hidden under the tier: neither drawn nor solid
            face_towards(bm, [grid[c] for c in corners], Vector((0, 0, 1)))
            level.collision.faces.new([solid[c] for c in corners])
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
    level.collide_faces([v.co for v in top] + [middle.co],
                        [(i, (i + 1) % len(top), len(top)) for i in range(len(top))])
    grass, cliff, _ = jagged_edge(bm, top, outline_normals(TIER), reach=0.15, cliff_to=-0.05,
                                  skip_teeth=(len(TIER) - 1,), seed=2)
    # The tier's sides in the collision mesh: plain walls from the ground to its top.
    for (x0, y0), (x1, y1) in zip(TIER, TIER[1:] + TIER[:1]):
        level.collide_faces([(x0, y0, -0.1), (x1, y1, -0.1), (x1, y1, TIER_TOP), (x0, y0, TIER_TOP)], [(0, 1, 2, 3)])
    return bm, grass, cliff


bm, grass, cliff, under = island()
top = [f for f in bm.faces if f not in set(grass) | set(cliff) | set(under)]
split_materials(bm, [(0, top + grass), (1, cliff + under)])
level.add_object("Island", bm, MATERIALS["grass"], MATERIALS["cliff"])

bm, grass, cliff = tier()
top = [f for f in bm.faces if f not in set(grass) | set(cliff)]
split_materials(bm, [(0, top + grass), (1, cliff)])
level.add_object("Tier", bm, MATERIALS["grass"], MATERIALS["cliff"])


# --- Rock, steps, boulders, leaves -----------------------------------------------------------------

COLUMNS = [  # x, y, base, height, radius
    (0.3, 3.3, TIER_TOP, 2.4, 0.5), (-0.6, 3.75, TIER_TOP, 3.4, 0.55), (0.75, 2.5, TIER_TOP, 1.6, 0.42),
    (3.2, 0.9, 0.0, 2.8, 0.55), (3.7, -0.2, 0.0, 1.9, 0.48), (2.55, 1.75, 0.0, 1.3, 0.42),
    (1.7, -1.9, 0.0, 0.45, 0.45), (2.5, -1.1, 0.0, 0.9, 0.42), (-3.5, -1.6, 0.0, 2.0, 0.5),
]
for i, (x, y, z0, h, r) in enumerate(COLUMNS):
    column(level, x, y, z0, h, r, seed=10 + i)

# Three steps of 0.3 m up to the tier's 1.2 m; they collide as one ramp (39 degrees; a body climbs up to 45).
for i in range(3):
    stone_step(level, "Step%d" % i, -1.65, -0.55, -1.0 + 0.5 * i, 0.65, 0.3 * (i + 1), turn=(-3, 4, -2)[i],
               seed=30 + i)
level.collide_ramp(-1.65, -0.55, -1.0, 0.5, TIER_TOP)

for i, (x, y, s) in enumerate([(-0.1, -1.7, 0.42), (-3.0, 0.1, 0.55), (1.0, -3.5, 0.5)]):
    boulder(level, x, y, s, seed=40 + i)

for i, (x, y) in enumerate([(2.7, 0.2), (-2.3, -0.6), (1.05, 1.95), (-3.3, -0.7), (3.0, -1.6), (-1.95, 0.1),
                            (-0.3, 4.4)]):
    leaf_clump(level, x, y, seed=50 + i)

if MYSTIC:
    for i, (x, y) in enumerate([(1.9, 0.3), (-2.9, -0.2), (-2.3, 3.0), (2.2, -3.0), (-1.9, -3.2)]):
        crystal_cluster(level, x, y, seed=60 + i)
    for i, (x, y, z, r) in enumerate([(2.6, 4.8, 3.6, 0.8), (-3.9, 3.8, 4.4, 1.0), (4.6, -1.9, 2.6, 0.6)]):
        floating_rock(level, x, y, z, r, seed=70 + i)


# --- One object, its texture shared out -------------------------------------------------------------

clearing = level_bake.join_and_unwrap(level.parts, "Clearing")
WEIGHT_OF = {"Grass": "top", "Rock": "rock", "Stone": "stone", "Leaf": "leaf", "Crystal": "crystal"}
# The cliff's weight by height: the island's underside is below 1.5 m down.
level_bake.share_texture(clearing, lambda name, poly: UV_WEIGHT[WEIGHT_OF.get(name) or
                                                                ("under" if poly.center.z < -1.5 else "cliff")])
triangles = level_bake.triangles(clearing)
print("clearing: %d triangles" % triangles)


# --- Cards: grass tufts and hanging vines ----------------------------------------------------------

TUFT_IMAGE = level_cards.draw_image(here, "tuft" + SUFFIX, 64, 64, level_cards.tuft_picture(PALETTE["tuft"]))
VINE_IMAGE = level_cards.draw_image(here, "vine" + SUFFIX, 32, 128, level_cards.vine_picture(PALETTE["vine"]))


def cards(count=34, seed=3):
    """Tufts in clumps on the grass (none on the path or on stone), crossed pairs of cards; vines down the
    tier's sides that face the start, flat against the cliff."""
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
            level_cards.card(bm, uv, [(x - dx, y - dy, z0), (x + dx, y + dy, z1), (x + dx, y + dy, z1 + h),
                                      (x - dx, y - dy, z0 + h)], 0)
        placed += 1
    # Vines 5 cm out from the cliff.
    normals = outline_normals(TIER)
    for i in (0, 1, 6, 7, 8):
        (x0, y0), (x1, y1) = TIER[i], TIER[(i + 1) % len(TIER)]
        out_ = (normals[i] + normals[(i + 1) % len(TIER)]).normalized()
        cx, cy = (x0 + x1) / 2 + out_.x * 0.12, (y0 + y1) / 2 + out_.y * 0.12
        along = Vector((x1 - x0, y1 - y0)).normalized() * 0.2
        top_, bottom = TIER_TOP - 0.12, TIER_TOP - 1.05
        level_cards.card(bm, uv, [(cx - along.x, cy - along.y, bottom), (cx + along.x, cy + along.y, bottom),
                                  (cx + along.x, cy + along.y, top_), (cx - along.x, cy - along.y, top_)], 1)
    mesh = bpy.data.meshes.new("Cards")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(level_cards.cutout_material("TuftBake", TUFT_IMAGE))
    mesh.materials.append(level_cards.cutout_material("VineBake", VINE_IMAGE))
    obj = bpy.data.objects.new("Cards", mesh)
    bpy.context.scene.collection.objects.link(obj)
    print("clearing: %d tufts" % placed)
    return obj


cards_obj = cards()


# --- The bake, the preview, the models the game gets -----------------------------------------------

baked = level_bake.bake_level(clearing, list(MATERIALS.values()), MOOD, TEXTURE_SIZE, SAMPLES,
                              os.path.join(here, STEM + "_baked.png"))
# The night is dim: its card light needs no scaling down.
level_cards.bake_card_light(cards_obj, 1.0 if MYSTIC else 0.5, "clearing")

# The starting view (scenes/play.scene.json: the camera 3.6 m behind and above the wizard at the island's
# front, looking along +y, tilted 24 degrees down).
level_bake.preview_render(os.path.join(here, STEM + "_cycles.png"), (0.3, -2.8, 0.6), 24, 3.6)

level_bake.show_baked(clearing, baked, "Clearing")
cards_obj.data.materials.clear()
cards_obj.data.materials.append(level_cards.card_material("Tufts", TUFT_IMAGE))
cards_obj.data.materials.append(level_cards.card_material("Vines", VINE_IMAGE))

solid = level_bake.collision_object(level, "Clearing")
level_bake.check_collision(solid, ISLAND_RADIUS, "clearing")

level_bake.export_glb((clearing, solid), out)
level_bake.export_glb((cards_obj,), os.path.join(here, "cards%s.glb" % SUFFIX))
print("clearing: wrote %s (%d triangles, cards %d)" % (out, triangles, level_bake.triangles(cards_obj)))
