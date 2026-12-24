"""Makes the falling-catch tutorial's art: models built and lit here, rendered by Blender's Cycles and
reduced to the DS's colours. Blender 4.4, from this folder:

    blender --background --factory-startup --python make_art.py [-- draft] [backgrounds | sprites]

Writes the same PNGs into this folder's art/ and the starter's (../falling_catch_start/art/), so the
two never differ. The backgrounds are one picture cut in two, 256 x 192 with at most 255 colours each;
the sprites are lit like the cavern, with up to 63 colours each.
"""
import math
import os
import random
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
from art_shapes import (CAMERA, at, ball, boulder, box, coin, coins, cone, crown, flame_material, gem, lava_material,  # noqa: E402
                        light, loft, material, sheet, smoke_material, tube)

OUTPUTS = [os.path.join(HERE, "art"), os.path.join(HERE, "..", "falling_catch_start", "art")]
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "draft" in ARGS
OVERSAMPLE = 2 if DRAFT else 3       # rendered pixels to a DS pixel, each way

GOLD = [(0.80, 0.36, 0.03), (1.0, 0.55, 0.06), (1.0, 0.72, 0.15)]


# --- rendering and reducing --------------------------------------------------------------------
def fresh_scene(shade, strength):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 20 if DRAFT else 64
    scene.cycles.use_denoising = True
    scene.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("Shade")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (*shade, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = strength
    return scene


def render(scene, width, height):
    """The scene's camera's picture as (height, width, 4) numbers in 0..1, top row first."""
    scene.render.resolution_x, scene.render.resolution_y = width * OVERSAMPLE, height * OVERSAMPLE
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    path = os.path.join(tempfile.gettempdir(), "falling_catch_render_%d.png" % os.getpid())
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(path)
    image.alpha_mode = "CHANNEL_PACKED"
    pixels = np.array(image.pixels[:], dtype=np.float32).reshape(height * OVERSAMPLE, width * OVERSAMPLE, 4)[::-1]
    os.remove(path)
    weighted = pixels.copy()
    weighted[..., :3] *= pixels[..., 3:]
    small = weighted.reshape(height, OVERSAMPLE, width, OVERSAMPLE, 4).mean(axis=(1, 3))
    small[..., :3] /= np.maximum(small[..., 3:], 1e-4)
    return small


def pick_colours(pixels, count):
    """k-means over (n, 3) colours in 0..1: at most `count` colours the DS can show (5 bits a channel)."""
    rand = np.random.default_rng(1)
    centres = [pixels.mean(axis=0)]
    nearest = ((pixels - centres[0]) ** 2).sum(axis=1)
    for _ in range(count - 1):       # each new centre where the picture is served worst
        if nearest.max() < 1e-6:
            break
        c = pixels[rand.choice(len(pixels), p=nearest / nearest.sum())]
        centres.append(c)
        nearest = np.minimum(nearest, ((pixels - c) ** 2).sum(axis=1))
    centres = np.array(centres)
    for _ in range(12):
        owner = closest(pixels, centres)
        for k in range(len(centres)):
            if (owner == k).any():
                centres[k] = pixels[owner == k].mean(axis=0)
    return np.unique(np.round(centres * 31) / 31, axis=0)


def closest(pixels, centres):
    """The index of each pixel's nearest centre."""
    return ((centres ** 2).sum(axis=1) - 2 * pixels @ centres.T).argmin(axis=1)


def write_png(name, rgba):
    height, width = rgba.shape[:2]
    image = bpy.data.images.new(name, width, height, alpha=True)
    image.alpha_mode = "CHANNEL_PACKED"
    image.pixels = rgba[::-1].astype(np.float32).ravel().tolist()
    image.file_format = "PNG"
    for folder in OUTPUTS:
        os.makedirs(folder, exist_ok=True)
        image.filepath_raw = os.path.join(folder, name + ".png")
        image.save()
    colours = len(np.unique(np.round(rgba[rgba[..., 3] > 0][:, :3] * 255), axis=0))
    print("ART: %s.png %dx%d, %d colours" % (name, width, height, colours))


def write_background(name, rgb):
    # A 4x4 ordered dither of one DS colour step hides the bands in soft glows.
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 0.47
    height, width = rgb.shape[:2]
    spread = np.clip(rgb + np.tile(bayer, (height // 4, width // 4))[..., None] * 0.7 / 31, 0, 1)
    colours = pick_colours(rgb.reshape(-1, 3).astype(np.float64), 255)
    out = np.ones((height, width, 4))
    out[..., :3] = colours[closest(spread.reshape(-1, 3), colours)].reshape(height, width, 3)
    write_png(name, out)


def write_sprite(name, rgba):
    """Hard edges, and round the shape a one-pixel edge in a darker shade of what it borders, so the
    sprite stands clear of the background without a drawn outline. Over 15 colours the build stores
    it at 256 colours, which the soft shading needs."""
    solid = rgba[..., 3] > 0.5
    colour, count = np.zeros(rgba.shape[:2] + (3,)), np.zeros(rgba.shape[:2])
    for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
        moved = np.roll(solid, step, axis)
        edge = (slice(None),) * axis + (0 if step == 1 else -1,)
        moved[edge] = False
        colour += np.roll(rgba[..., :3], step, axis) * moved[..., None]
        count += moved
    rim = (count > 0) & ~solid
    out = np.zeros(rgba.shape)
    out[solid, :3] = rgba[solid][:, :3]
    out[rim, :3] = colour[rim] / count[rim][:, None] * 0.42
    shown = solid | rim
    colours = pick_colours(out[shown][:, :3], 63)
    out[shown, :3] = colours[closest(out[shown][:, :3], colours)]
    out[shown, 3] = 1
    write_png(name, out)


# --- the backgrounds: a dragon on its hoard above, the mine below --------------------------------
def dragon(gold):
    skin = material("skin", [(0.36, 0.018, 0.022), (0.50, 0.030, 0.026), (0.62, 0.055, 0.030)], 1.6, 0.55, shine=0.3, haze=False)
    plate = material("plate", [(0.80, 0.42, 0.13)], haze=False, rough=0.6)
    plate_dark = material("plate dark", [(0.56, 0.24, 0.07)], haze=False, rough=0.6)
    horn = material("horn", [(0.86, 0.70, 0.42)], haze=False, rough=0.5, shine=0.3)
    web = material("web", [(0.24, 0.035, 0.12), (0.33, 0.05, 0.13)], 0.9, haze=False)
    dark = material("dark", [(0.03, 0.005, 0.01)], haze=False)
    eye = material("eye", [(1.0, 0.72, 0.05)], haze=False, glow=1.6)
    body = [skin, plate, plate_dark]

    def limb(points, belly=None, **kw):
        return tube([(*at(px, py, d), r / 32) for px, py, d, r in points], body, belly, **kw)

    def spines(line, first, last, size, every=5):
        for i in range(first, min(last, len(line) - 1), every):
            x, y, z, r = line[i]
            along = (Vector(line[i + 1][:3]) - Vector(line[i][:3])).normalized()
            out = Vector((-along.z, 0, along.x))
            out = out if out.z > 0 or abs(along.z) > 0.7 else -out
            root = Vector((x, y, z)) + out * r * 0.85
            cone(root, root + out * size * (0.5 + r) - along * size * 0.35, size * 0.42, horn, 5)

    _, back = limb([(58, 126, 1, 13), (82, 112, 1, 25), (116, 108, 0.5, 27), (146, 110, -0.5, 24), (160, 100, -1, 18)])
    spines(back, 6, 24, 0.34, 4)
    _, neck = limb([(142, 112, -0.6, 23), (158, 98, -0.9, 18), (158, 80, -0.6, 14), (150, 64, -0.6, 12), (160, 52, -1.0, 12)],
                   belly=Vector((1, -0.75, -0.25)))
    spines(neck, 6, 26, 0.30, 5)
    # The tail comes round in front of the hoard and hangs over the ledge.
    limb([(66, 124, 1, 15), (46, 134, -0.6, 12), (52, 148, -3.2, 9), (78, 152, -4.0, 7.5), (100, 157, -4.7, 6), (107, 168, -4.9, 4.4), (100, 177, -5.0, 3)])
    cone(at(102, 175, -5.0), at(88, 187, -5.1), 0.24, horn, 4)
    # Haunch, hind foot, foreleg.
    ball(at(84, 122, -1.0), (0.72, 0.55, 0.66), skin)
    for path in ([(88, 134, -1.6, 9), (100, 142, -2.4, 7.5), (114, 144, -3.0, 6.5)],
                 [(146, 118, -1.6, 11), (152, 132, -2.2, 8), (168, 141, -3.0, 7), (176, 142, -3.2, 6)]):
        limb(path)
        px, py, d, r = path[-1]
        for k in (-1, 0, 1):
            root = at(px + 3, py + 1 + k * 1.6, d - 0.05 + k * -0.12)
            cone(root, root + Vector((0.26, -0.10 + k * 0.03, -0.09)), 0.075, horn, 6, smooth=True)

    def wing(shoulder, elbow, tips):
        a, b = at(*shoulder), at(*elbow)
        tube([(*a, 0.20), (*((a + b) / 2 + Vector((-0.08, 0, 0.05))), 0.15), (*b, 0.13)], [skin])
        cone(b, b + Vector((0.05, 0, 0.42)), 0.11, horn, 6)
        ends = [at(*tip) for tip in tips]
        for e in ends:
            tube([(*b, 0.12), (*((b + e) / 2 + Vector((0, -0.1, 0.16))), 0.08), (*e, 0.025)], [skin], sides=8)
        for e, f in zip(ends, ends[1:] + [a]):      # the skin between two fingers, its edge hollowed
            def web_point(u, v, e=e, f=f):
                edge = e.lerp(f, u)
                hollow = 1 - 0.26 * math.sin(math.pi * u)
                p = b.lerp(edge, v * hollow)
                return p + Vector((0, 0.12, 0.16 * 4 * v * (1 - v) * (1 - math.sin(math.pi * u))))
            sheet(8, 6, web_point, web, smooth=True)

    wing((128, 98, 1.2), (92, 38, 2.0), [(26, 46, 2.6), (22, 80, 2.4), (44, 108, 2.0)])
    wing((156, 96, 2.0), (206, 34, 3.2), [(250, 56, 3.6), (252, 88, 3.4), (228, 112, 3.0)])

    # The head, in pixels: nose along +x, up +z; then turned towards the viewer.
    m = (Matrix.Translation(at(172, 54, -1.7)) @ Matrix.Rotation(math.radians(-38), 4, "Z")
         @ Matrix.Rotation(math.radians(9), 4, "Y") @ Matrix.Scale(1.12 / 32, 4))
    size = 1.12 / 32
    loft([(-17, 2, 5, 5), (-12, 3, 12, 11), (-3, 3, 14, 12.5), (6, 1.5, 12, 9.5), (14, 0, 9.5, 6.8),
          (23, 0, 9.5, 6.4), (30, -0.5, 7.5, 5), (32.5, -1, 3.5, 2.5)], skin, m)
    loft([(-12, -8, 7, 4), (-2, -10, 10, 4.5), (12, -9.6, 8.2, 3.4), (24, -8.6, 7.2, 3), (29, -8, 3, 1.5)], plate, m)
    loft([(-2, -6.6, 11, 1.2), (12, -6.4, 9, 1.2), (28, -5.8, 7.4, 1.0)], dark, m)
    for side in (-1, 1):
        put = lambda x, y, z: m @ Vector((x, y * side, z))
        ball(put(5.5, 9.6, 6.0), [4.6 * size] * 3, eye)
        ball(put(8.0, 13.0, 6.0), (0.9 * size, 1.3 * size, 3.4 * size), dark)
        tube([(*put(-5, 11, 10.5), 2.2 * size), (*put(4, 12, 11.4), 3.4 * size), (*put(13, 9, 7.4), 1.5 * size)], [skin])
        tube([(*put(-9, 7, 11), 4.6 * size), (*put(-20, 11, 17), 3.7 * size), (*put(-31, 14, 17), 2.2 * size),
              (*put(-39, 14, 23), 0.3 * size)], [horn])
        for x, z, long in ((-12, 1, 12), (-10, -6, 9)):
            cone(put(x, 11, z), put(x - long, 11 + long * 0.75, z + 1), 3.0 * size, horn, 6, smooth=True)
        ball(put(28.5, 5.0, 3.6), [1.7 * size] * 3, dark)
        ball(put(26.5, 5.4, 4.0), [2.9 * size] * 3, skin)
        for x in (27, 22.5, 18, 13.5):
            y = 7.4 if x > 25 else 9.0
            cone(put(x, y, -4.6), put(x, y, -9.6 if x == 27 else -8.2), 1.4 * size, horn, 5, smooth=True)
    for x in (24, -8):
        cone(m @ Vector((x, 0, 5.5 if x > 0 else 13)), m @ Vector((x - 4, 0, 12 if x > 0 else 21)), 2.4 * size, horn, 6)


    smoke = smoke_material(0.38)
    for path in ([(205, 53, -3.4, 1.5), (212, 47, -3.4, 2.6), (211, 39, -3.4, 3.6), (217, 30, -3.4, 4.2), (214, 20, -3.4, 1.5)],
                 [(197, 52, -2.6, 1.2), (199, 45, -2.6, 2.0), (195, 38, -2.6, 2.6), (199, 30, -2.6, 0.8)]):
        tube([(*at(px, py, d), r / 32) for px, py, d, r in path], [smoke])


def treasure(place, count, gold, jewels, seed, radius=0.17):
    """Coins, and a gem now and then, scattered over place(u, v) (points of a heap)."""
    rand = random.Random(seed)
    places = []
    for i in range(count):
        p = place(rand.random(), rand.random())
        turn = (Matrix.Rotation(rand.uniform(0, math.tau), 4, "Z") @ Matrix.Rotation(rand.uniform(-0.9, 0.9), 4, "X"))
        if i % 41 == 0:
            gem(p + Vector((0, 0, 0.1)), radius * 1.3, rand.choice(jewels), turn)
        else:
            places.append((p + Vector((0, 0, 0.03)), radius * rand.uniform(0.85, 1.15), turn))
    coins(places, gold)


def cavern():
    scene = fresh_scene((0.10, 0.36, 0.48), 0.42)
    rock = material("rock", [(0.030, 0.075, 0.100), (0.045, 0.110, 0.135), (0.070, 0.155, 0.175)], 0.7)
    far_rock = material("far rock", [(0.040, 0.110, 0.140), (0.060, 0.150, 0.180)], 0.4)
    ground = material("ground", [(0.060, 0.070, 0.090), (0.095, 0.100, 0.115), (0.13, 0.13, 0.14)], 1.2)
    wood = material("wood", [(0.17, 0.075, 0.032), (0.24, 0.110, 0.045), (0.31, 0.150, 0.065)], 2.2, stretch=(0.35, 1, 3.5))
    post = material("post", [(0.15, 0.065, 0.028), (0.21, 0.095, 0.040), (0.27, 0.130, 0.055)], 2.2, stretch=(3.5, 1, 0.35))
    iron = material("iron", [(0.30, 0.33, 0.38)], rough=0.4, shine=0.6)
    gold = material("gold", GOLD, 2.5, 0.35, 0.25, 0.6, haze=False)
    jewels = [material("ruby", [(0.75, 0.02, 0.06)], rough=0.2, shine=0.6, haze=False, glow=0.1),
              material("emerald", [(0.02, 0.62, 0.25)], rough=0.2, shine=0.6, haze=False, glow=0.25),
              material("sapphire", [(0.03, 0.20, 0.75)], rough=0.2, shine=0.6, haze=False, glow=0.1)]
    crystals = [material("cyan crystal", [(0.04, 0.50, 0.66)], rough=0.3, shine=0.6, haze=False, glow=0.35),
                material("violet crystal", [(0.42, 0.12, 0.75)], rough=0.3, shine=0.6, haze=False, glow=0.35)]
    rand = random.Random(4)

    # The far wall, hollowed in the middle, and the mine's nearer one under the ledge.
    def far_wall(u, v):
        edge = abs(u - 0.5) * 2
        return at(-20 + 296 * u, -20 + 270 * v, 17 - 7 * edge ** 2 + rand.uniform(-1.3, 1.3))
    sheet(22, 18, far_wall, far_rock)
    sheet(20, 9, lambda u, v: at(-20 + 296 * u, 205 + 150 * v, 8.2 + rand.uniform(-0.7, 0.7)), rock)

    # Lavafalls: one down the left past the hinge into the river, one far back on the right.
    fall = lava_material((2.6, 1.0, 0.45))
    sheet(6, 24, lambda u, v: at(20 + 19 * u + 2.5 * math.sin(v * 17 + u), -10 + 372 * v, 6.0 - 0.5 * math.sin(u * math.pi)), fall, True)
    sheet(4, 12, lambda u, v: at(196 + 9 * u + 1.5 * math.sin(v * 9), -10 + 190 * v, 11.0), fall, True)

    # The ceiling: hanging rock along the top.
    for i in range(17):
        px, long = -6 + i * 17, rand.uniform(14, 34) + 16 * abs(i / 8 - 1) ** 2
        d = rand.uniform(0, 5)
        cone(at(px, -14, d), at(px + rand.uniform(-4, 4), long, d), rand.uniform(0.42, 0.75), rock, 6)
        boulder(at(px, -6, d + 0.5), (0.7, 0.7, 0.5), rock, i)

    # The ledge, its edge broken, and boulders framing both sides.
    middle = at(152, 170, 0)
    box(Vector((middle.x + 0.6, 1.4, at(0, 150, -4).z - 1.0)), (4.0, 5.2, 1.0), rock, jitter=0.16, cuts=9, seed=2)
    for i in range(12):
        boulder(at(56 + i * 18, 172 + rand.uniform(-5, 8), -3.6 + rand.uniform(-0.2, 0.3)), (0.55, 0.5, rand.uniform(0.5, 0.85)), rock, 30 + i)
    for px, py, d, w, h, s in ((-4, 118, 3, 0.8, 1.6, 1), (0, 60, 4, 0.7, 1.7, 2), (258, 128, -1, 0.7, 1.0, 3),
                               (4, 180, 1, 0.8, 1.2, 4), (262, 60, 4, 0.7, 1.8, 5)):
        boulder(at(px, py, d), (w, 0.9, h), rock, s)

    # The hoard.
    floor = at(0, 150, -4).z
    def heap(u, v):
        x, y = -2.9 + 6.6 * u, -3.7 + 7.0 * v
        height = 1.15 * max(0, 1 - ((x - 0.3) / 3.4) ** 2) * min(1, 0.12 + v * 1.7)
        return Vector((x, y, floor + height + 0.07 * math.sin(x * 5) * math.cos(y * 4)))
    sheet(30, 24, heap, gold, True)
    treasure(heap, 420 if DRAFT else 1100, gold, jewels, 8)
    crown(at(206, 126, -2.9), 0.44, gold, jewels[0], Matrix.Rotation(0.35, 4, "Y"))
    gem(at(178, 146, -3.9), 0.28, jewels[1], Matrix.Rotation(0.5, 4, "X"))
    gem(at(140, 147, -3.9), 0.25, jewels[2], Matrix.Rotation(-0.6, 4, "Y"))
    dragon(gold)

    # The mine: ground, the lava river across it, crystals, a timber frame, the track.
    low = at(0, 440, 0).z
    river = lava_material((0.35, 1.1, 1.0), -0.07)
    sheet(2, 2, lambda u, v: Vector((-9 + 18 * u, 2.6 + 4.5 * v, low - 0.05)), river)
    def bank(u, v):
        y = -5 + 9.2 * v
        edge = 0.35 * math.sin(u * 23) + 0.2 * math.sin(u * 51)
        return Vector((-7 + 14 * u, y + edge * v, low + 0.12 + rand.uniform(-0.08, 0.10) - (0.4 if v > 0.95 else 0)))
    sheet(40, 18, bank, ground)
    for i in range(16):
        boulder(at(-6 + i * 18 + rand.uniform(-4, 4), 334 + rand.uniform(-2, 4), 7.0), (0.6, 0.5, rand.uniform(0.3, 0.7)), rock, 60 + i)
    for i in range(9):
        boulder(at(rand.uniform(0, 256), 366 + rand.uniform(-3, 8), 3.2), (rand.uniform(0.2, 0.45), 0.3, rand.uniform(0.15, 0.35)), ground, 80 + i)
    def cluster(px, py, d, mat, size, seed):
        r = random.Random(seed)
        root = at(px, py, d)
        for k in range(5):           # the tallest in the middle, the others leaning out round it
            side = (0, -1, 1, -2, 2)[k]
            lean = Vector((side * 0.30 + r.uniform(-0.06, 0.06), r.uniform(-0.3, 0.0), 1)).normalized()
            tall = size * (1.0 - abs(side) * 0.24 + r.uniform(-0.05, 0.05))
            foot = root + Vector((side * size * 0.13, -0.05 * abs(side), 0))
            cone(foot - lean * 0.2, foot + lean * tall * 0.78, size * 0.085, mat, 6, size * 0.125)
            cone(foot + lean * tall * 0.78, foot + lean * tall, size * 0.125, mat, 6)
        light("POINT", root + Vector((0, -0.6, 0.6)), tuple(mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value)[:3], 22 * size, 0.3)
    cluster(212, 384, 1.6, crystals[0], 1.5, 1)
    cluster(62, 380, 2.0, crystals[1], 1.1, 2)
    cluster(234, 396, 0.6, crystals[1], 0.8, 5)
    cluster(150, 326, 6.6, crystals[0], 0.9, 3)
    for px in (6, 250):
        box(at(px, 340, -0.2), (0.30, 0.30, 3.1), post, jitter=0.03, cuts=3, seed=px)
        box(at(px + (17 if px < 99 else -17), 292, -0.2), (0.13, 0.16, 0.85), wood, turn=(0, 0.8 if px < 99 else -0.8, 0), jitter=0.02, seed=px)
    box(at(128, 266, -0.4), (4.3, 0.34, 0.36), wood, jitter=0.03, cuts=5, seed=3)
    for px in (24, 232):
        box(at(px, 266, -0.8), (0.12, 0.1, 0.42), iron)
    rail = at(0, 424, 0).z
    for i in range(15):
        box(Vector((-4.5 + i * 0.64, 0.35, rail - 0.22)), (0.17, 0.95, 0.09), wood, jitter=0.03, seed=i)
    for y in (-0.15, 0.95):
        box(Vector((0, y, rail - 0.07)), (6, 0.06, 0.08), iron)
    treasure(lambda u, v: at(8 + 240 * u, 434 + 8 * v, -1.0 - v), 22, gold, jewels, 21, 0.13)

    # Light: warm from the upper left, orange from the lava behind, teal in the shade.
    light("AREA", Vector((-6, -13, 13)), (1.0, 0.80, 0.56), 2100, 3, at(140, 110, 0))
    light("AREA", at(30, 100, 4), (1.0, 0.36, 0.06), 420, 2, at(120, 100, 0))
    light("AREA", at(214, 40, 9), (1.0, 0.40, 0.08), 500, 2, at(160, 100, 0))
    light("AREA", at(128, 350, 4), (1.0, 0.34, 0.05), 260, 4, at(128, 300, 6))
    light("AREA", at(110, 290, -7), (1.0, 0.74, 0.46), 330, 2, at(128, 430, 0))

    camera = bpy.data.cameras.new("Camera")
    camera.sensor_fit = "VERTICAL"
    camera.angle = 2 * math.atan(7 / -CAMERA.y)
    camera.shift_y = -CAMERA.z / 14   # level, but looking at the middle of the picture
    camera.clip_end = 200
    eye = bpy.data.objects.new("Camera", camera)
    eye.location = CAMERA
    eye.rotation_euler = (math.radians(90), 0, 0)
    scene.collection.objects.link(eye)
    scene.camera = eye
    picture = render(scene, 256, 448)[..., :3]
    write_background("top", picture[:192])
    write_background("bottom", picture[256:])


# --- the sprites -------------------------------------------------------------------------------
def sprite_scene(width, height, tilt):
    """A scene seen from the front and `tilt` degrees above; one unit is one pixel, the middle is 0.
    Its light is the cavern's: warm from the upper left, orange from the lava behind, teal shade."""
    scene = fresh_scene((0.10, 0.36, 0.48), 0.55)
    scene.render.film_transparent = True
    camera = bpy.data.cameras.new("Camera")
    camera.type = "ORTHO"
    camera.ortho_scale = max(width, height)
    camera.clip_end = 500
    eye = bpy.data.objects.new("Camera", camera)
    eye.location = Matrix.Rotation(math.radians(-tilt), 3, "X") @ Vector((0, -200, 0))
    eye.rotation_euler = (math.radians(90 - tilt), 0, 0)
    scene.collection.objects.link(eye)
    scene.camera = eye
    middle = Vector((0, 0, 0))
    light("SUN", Vector((-60, -90, 90)), (1.0, 0.80, 0.56), 4.2, towards=middle)
    light("SUN", Vector((90, 50, -20)), (1.0, 0.36, 0.06), 2.5, towards=middle)
    return scene


def sprite_gold():
    return material("gold", GOLD, 0.10, 0.35, 0.25, 0.6, haze=False)    # the hoard's


def ring(centre, radius, thick, mat, turn):
    tube([(*(centre + turn @ Vector((radius * math.cos(a), radius * math.sin(a), 0))), thick)
          for a in (k * math.tau / 24 for k in range(25))], [mat], steps=1, sides=8)


def treasure_sprite():
    """Coin, gem, crown: three 32 x 32 frames in a row."""
    scene = sprite_scene(96, 32, 18)
    gold = sprite_gold()
    ruby = material("ruby", [(0.75, 0.02, 0.06)], rough=0.2, shine=0.6, haze=False, glow=0.1)
    emerald = [material("emerald %d" % i, [c], rough=0.2, shine=0.6, haze=False, glow=0.1)
               for i, c in enumerate([(0.01, 0.42, 0.18), (0.02, 0.62, 0.25), (0.05, 0.74, 0.34)])]
    face = Matrix.Rotation(math.radians(30), 4, "Z") @ Matrix.Rotation(math.radians(82), 4, "X")
    centre, out = Vector((-32, 0, 0)), face @ Vector((0, 0, 1))
    coin(centre, 10.6, gold, face)                          # a raised rim and a stamped diamond
    ring(centre + out * 1.7, 9.4, 1.3, gold, face)
    gem(centre + out * 1.2, 5.0, gold, face)
    gem(Vector((0, 0, 2.5)), 11.5, emerald,
        Matrix.Rotation(math.radians(4), 4, "X") @ Matrix.Rotation(math.radians(22.5), 4, "Z"))
    upright = Matrix.Rotation(math.radians(-90), 4, "Z")    # one point to the front
    crown(Vector((32, 0, -1.5)), 9.4, gold, ruby, upright)
    ring(Vector((32, 0, -6.8)), 7.9, 1.3, gold, Matrix())
    write_sprite("treasure", render(scene, 96, 32))


def fireball_sprite():
    scene = sprite_scene(32, 32, 0)
    stone = material("stone", [(0.060, 0.055, 0.070), (0.095, 0.080, 0.095), (0.14, 0.115, 0.12)], 0.14, haze=False)
    fire = flame_material()
    for px, lean, tall, wide, y in ((0, 1.5, 17, 9.4, 6), (-5.5, -2.5, 10, 5.0, 3), (5.8, 2.0, 11.5, 4.6, 3), (-1.0, -1.5, 9.5, 4.0, -1)):
        tube([(px * 0.7, y, -7, wide * 0.8), (px, y, -2, wide), (px + lean, y, tall * 0.45, wide * 0.55),
              (px - lean * 0.3, y, tall * 0.8, wide * 0.22), (px + lean * 0.4, y, tall - 1, 0.1)], [fire], sides=14)
    boulder(Vector((0, -6, -5.5)), (8.2, 7, 7.8), stone, 3, rough=0.2)
    ember = material("ember", [(1.0, 0.36, 0.03)], haze=False, glow=1.0)
    for path in ([(-6, 0), (-2, -3), (0, -8), (3, -11)], [(-2, -3), (3, -1), (6, -4)], [(1, 2), (3, -1)]):
        tube([(x, -13, z, 0.7) for x, z in path], [ember], sides=6)
    write_sprite("fireball", render(scene, 32, 32))


def cart_sprite():
    scene = sprite_scene(48, 32, 16)
    wood = material("wood", [(0.17, 0.075, 0.032), (0.24, 0.110, 0.045), (0.31, 0.150, 0.065)], 0.16,
                    haze=False, stretch=(0.35, 1, 3.5))
    iron = material("iron", [(0.30, 0.33, 0.38)], rough=0.4, shine=0.6, haze=False)
    dark = material("dark iron", [(0.09, 0.10, 0.14)], haze=False)
    gold = sprite_gold()
    # Planks leaning outwards to the top, an iron rim and corner straps, two wheels.
    for i in range(3):
        box(Vector((0, 0, -6.5 + i * 5.0)), (15.5 + i * 2.3, 6 + i * 0.6, 2.2), wood, jitter=0.25, cuts=2, seed=i)
    for y in (-7.2, 7.2):
        box(Vector((0, y, 7.2)), (22.2, 1.0, 1.3), iron)
    for side in (-1, 1):
        box(Vector((side * 21.2, 0, 7.2)), (1.0, 7.2, 1.3), iron)
        box(Vector((side * 15.2, -7.0, -1)), (1.2, 0.8, 8), iron, turn=(0, side * 0.42, 0))
        wheel = Matrix.Rotation(math.radians(90), 4, "X")
        coin(Vector((side * 9.5, -7.5, -9.6)), 4.8, iron, wheel)
        coin(Vector((side * 9.5, -8.6, -9.6)), 3.2, dark, wheel)
        ball(Vector((side * 9.5, -9.4, -9.6)), (1.4, 1.0, 1.4), iron)
    box(Vector((0, 0, -9.2)), (16.5, 5.5, 1.0), dark)
    ball(Vector((0, 0, 5.0)), (18, 6, 4.0), gold)
    rand = random.Random(6)
    places = []
    for i in range(46):                                     # coins, as on the hoard
        x = rand.uniform(-18, 18)
        places.append((Vector((x, rand.uniform(-5, 5), 6.2 + 3.4 * (1 - (x / 19) ** 2))), rand.uniform(2.2, 2.9),
                       Matrix.Rotation(rand.uniform(0, math.tau), 4, "Z") @ Matrix.Rotation(rand.uniform(-0.9, 0.9), 4, "X")))
    coins(places, gold)
    gem(Vector((9, -4, 9.0)), 2.6, material("ruby", [(0.75, 0.02, 0.06)], rough=0.2, shine=0.6, haze=False, glow=0.1))
    write_sprite("cart", render(scene, 48, 32))


if "sprites" not in ARGS:
    cavern()
if "backgrounds" not in ARGS:
    treasure_sprite()
    fireball_sprite()
    cart_sprite()
