# The frozen pond seen from above, for both screens: one unit is 16 pixels, the top screen is y 0 to 12
# and the bottom one y -12 to 0. The paddles and the puck stand in the same light.
#
#   blender --background --python pond_blender.py -- WHAT OUT.png [SCALE] [SAMPLES]
#
# WHAT is one of:
#   table     the empty pond, as the host sees it
#   turned    the same pond from the other player's side. The camera and the sun turn, so the shadows
#             fall the same way on the screen, and one set of sprites fits both pictures.
#   red, blue, puck    one piece alone on a transparent 64x64-pixel picture (4 units a side)
#   all       the pond with the pieces on it, to look at
import bpy, math, random, sys
from mathutils import Matrix, Vector, noise

args = sys.argv[sys.argv.index("--") + 1:]
WHAT, OUT = args[0], args[1]
SCALE = int(args[2]) if len(args) > 2 else 2
SAMPLES = int(args[3]) if len(args) > 3 else 96
PIECE = WHAT in ("red", "blue", "puck")
random.seed(7)

HALF_X, HALF_Y, CORNER = 6.75, 10.9, 2.6   # the ice; the walls the puck bounces off
GOAL = 2.6                                 # half a goal's width

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# --- Materials -------------------------------------------------------------------

def material(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, m.node_tree, m.node_tree.nodes["Principled BSDF"]

def node(t, kind, **inputs):
    n = t.nodes.new(kind)
    for k, v in inputs.items():
        n.inputs[k.replace("_", " ")].default_value = v
    return n

def ramp(t, source, stops):
    r = t.nodes.new("ShaderNodeValToRGB")
    e = r.color_ramp.elements
    while len(e) < len(stops):
        e.new(0.5)
    for i, (pos, c) in enumerate(stops):
        e[i].position = pos
        e[i].color = (*c, 1) if len(c) == 3 else c
    t.links.new(source, r.inputs[0])
    return r.outputs[0]

def mix(t, fac, a, b, blend="MIX"):
    m = t.nodes.new("ShaderNodeMix")
    m.data_type, m.blend_type = "RGBA", blend
    for socket, v in ((m.inputs[0], fac), (m.inputs[6], a), (m.inputs[7], b)):
        if hasattr(v, "links"):
            t.links.new(v, socket)
        elif isinstance(v, tuple):
            socket.default_value = (*v, 1)
        else:
            socket.default_value = v
    return m.outputs[2]

def flat(name, color, rough=0.7, metal=0.0):
    m, t, b = material(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    return m

def snow_material():
    m, t, b = material("snow")
    pos = t.nodes.new("ShaderNodeNewGeometry").outputs["Position"]
    n = node(t, "ShaderNodeTexNoise", Scale=5.0, Detail=6.0)
    t.links.new(pos, n.inputs["Vector"])
    t.links.new(ramp(t, n.outputs[0], [(0.3, (0.74, 0.82, 0.93)), (0.7, (0.95, 0.96, 0.98))]), b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.6
    b.inputs["Subsurface Weight"].default_value = 0.25
    b.inputs["Subsurface Radius"].default_value = (0.25, 0.35, 0.5)
    bump = node(t, "ShaderNodeBump", Strength=0.25, Distance=0.08)
    t.links.new(n.outputs[0], bump.inputs["Height"])
    t.links.new(bump.outputs[0], b.inputs["Normal"])
    return m

def ice_material():
    m, t, b = material("ice")
    pos = t.nodes.new("ShaderNodeNewGeometry").outputs["Position"]
    warp = node(t, "ShaderNodeTexNoise", Scale=0.7, Detail=4.0)
    t.links.new(pos, warp.inputs["Vector"])
    warped = t.nodes.new("ShaderNodeVectorMath")
    warped.operation = "MULTIPLY_ADD"
    t.links.new(warp.outputs["Color"], warped.inputs[0])
    warped.inputs[1].default_value = (1.8, 1.8, 0)
    t.links.new(pos, warped.inputs[2])
    # Deep water, darker and lighter in large clouds.
    deep = node(t, "ShaderNodeTexNoise", Scale=0.32, Detail=5.0, Roughness=0.6)
    t.links.new(pos, deep.inputs["Vector"])
    color = ramp(t, deep.outputs[0], [(0.30, (0.006, 0.040, 0.075)), (0.52, (0.014, 0.085, 0.130)), (0.74, (0.05, 0.19, 0.24))])
    # Cracks at two sizes, with a haze beside the large ones.
    for scale, stops, strength in ((0.15, [(0.0, (1, 1, 1)), (0.006, (0.40, 0.40, 0.40)), (0.045, (0, 0, 0))], 0.42),
                                   (0.5, [(0.0, (1, 1, 1)), (0.012, (0, 0, 0))], 0.13)):
        v = node(t, "ShaderNodeTexVoronoi", Scale=scale)
        v.feature = "DISTANCE_TO_EDGE"
        t.links.new(warped.outputs[0], v.inputs["Vector"])
        crack = ramp(t, v.outputs["Distance"], stops)
        fac = t.nodes.new("ShaderNodeMath")
        fac.operation = "MULTIPLY"
        t.links.new(crack, fac.inputs[0])
        fac.inputs[1].default_value = strength
        color = mix(t, fac.outputs[0], color, (0.62, 0.82, 0.88))
    # Frozen bubbles, in patches.
    bubbles = node(t, "ShaderNodeTexVoronoi", Scale=2.6)
    t.links.new(pos, bubbles.inputs["Vector"])
    dots = ramp(t, bubbles.outputs["Distance"], [(0.10, (1, 1, 1)), (0.17, (0, 0, 0))])
    patch = node(t, "ShaderNodeTexNoise", Scale=0.5)
    t.links.new(pos, patch.inputs["Vector"])
    where = ramp(t, patch.outputs[0], [(0.52, (0, 0, 0)), (0.64, (0.5, 0.5, 0.5))])
    color = mix(t, mix(t, 1.0, dots, where, "MULTIPLY"), color, (0.55, 0.78, 0.85))
    # Snow dust blown over it.
    dust = node(t, "ShaderNodeTexNoise", Scale=1.3, Detail=8.0, Roughness=0.7)
    t.links.new(warped.outputs[0], dust.inputs["Vector"])
    color = mix(t, ramp(t, dust.outputs[0], [(0.56, (0, 0, 0)), (0.80, (0.26, 0.26, 0.26))]), color, (0.70, 0.84, 0.92))
    t.links.new(color, b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.22
    b.inputs["IOR"].default_value = 1.31
    return m

def wood_material(name, light, dark, rings=9.0, offset=0.0):
    m, t, b = material(name)
    pos = t.nodes.new("ShaderNodeTexCoord").outputs["Object"]
    w = node(t, "ShaderNodeTexWave", Scale=rings / 6, Distortion=2.2, Detail=3.0, Detail_Scale=1.2, Phase_Offset=offset)
    w.wave_type = "RINGS"
    w.rings_direction = "Z"
    t.links.new(pos, w.inputs["Vector"])
    t.links.new(ramp(t, w.outputs[0], [(0.15, dark), (0.75, light)]), b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.42
    return m

def grain_material(name, light, dark):
    m, t, b = material(name)
    pos = t.nodes.new("ShaderNodeTexCoord").outputs["Object"]
    w = node(t, "ShaderNodeTexWave", Scale=1.6, Distortion=5.0, Detail=3.0)
    t.links.new(pos, w.inputs["Vector"])
    t.links.new(ramp(t, w.outputs[0], [(0.1, dark), (0.8, light)]), b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.45
    return m

SNOW, ICE = snow_material(), ice_material()
BARK = flat("bark", (0.13, 0.07, 0.04), 0.95)
PINE = flat("pine", (0.025, 0.10, 0.07), 0.8)
STONE = flat("stone", (0.17, 0.18, 0.21), 0.85)
IRON = flat("iron", (0.03, 0.03, 0.035), 0.4, 0.8)
RED, BLUE = flat("red", (0.55, 0.035, 0.025), 0.35), flat("blue", (0.03, 0.12, 0.48), 0.35)
FELT = flat("felt", (0.80, 0.74, 0.62), 0.95)
GLOW, glow_tree, glow = material("glow")
glow.inputs["Emission Color"].default_value = (1.0, 0.50, 0.12, 1)
glow.inputs["Emission Strength"].default_value = 9.0

# --- Shapes ----------------------------------------------------------------------

def mesh(name, verts, faces, mats, smooth=True, indices=None):
    d = bpy.data.meshes.new(name)
    d.from_pydata(verts, [], faces)
    for m in mats:
        d.materials.append(m)
    if indices:
        d.polygons.foreach_set("material_index", indices)
    d.polygons.foreach_set("use_smooth", [smooth] * len(faces))
    o = bpy.data.objects.new(name, d)
    scene.collection.objects.link(o)
    return o

def lathe(name, profile, steps=64, wobble=0.0):
    """profile: (radius, z, material) from the outside bottom to the middle of the top."""
    mats = []
    for *_, m in profile:
        if m not in mats:
            mats.append(m)
    verts, faces, indices = [], [], []
    for r, z, _ in profile:
        for i in range(steps):
            a = math.tau * i / steps
            k = 1 + wobble * noise.noise(Vector((math.cos(a) * 1.7, math.sin(a) * 1.7, 3.1)))
            verts.append((r * k * math.cos(a), r * k * math.sin(a), z))
    for j in range(len(profile) - 1):
        for i in range(steps):
            n = (i + 1) % steps
            faces.append((j * steps + i, j * steps + n, (j + 1) * steps + n, (j + 1) * steps + i))
            indices.append(mats.index(profile[j + 1][2]))
    return mesh(name, verts, faces, mats, True, indices)

def smoothstep(a, b, x):
    k = min(max((x - a) / (b - a), 0), 1)
    return k * k * (3 - 2 * k)

def outside(x, y):
    """How far (x, y) is past the ice's edge; the goals are gaps in it."""
    qx, qy = abs(x) - HALF_X + CORNER, abs(y) - HALF_Y + CORNER
    d = math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - CORNER
    if abs(x) < GOAL and y * y > (HALF_Y - 1) ** 2:
        d = min(d, max(abs(x) - GOAL, abs(y) - HALF_Y - 0.55))
    return d

def snow_height(x, y):
    d = outside(x, y) + 0.10 * noise.noise(Vector((x * 0.9, y * 0.9, 0)))
    if d < -0.25:
        return -0.3
    rise = smoothstep(-0.12, 0.75, d)
    lumps = 0.30 * noise.noise(Vector((x * 0.8, y * 0.8, 5))) + 0.10 * noise.noise(Vector((x * 2.7, y * 2.7, 9)))
    return -0.12 + rise * (0.85 + lumps) + 0.25 * smoothstep(0.7, 2.4, d)

step = 0.05
cols, rows = int(20 / step), int(28 / step)
verts = [(-10 + c * step, -14 + r * step, snow_height(-10 + c * step, -14 + r * step)) for r in range(rows) for c in range(cols)]
faces = [(r * cols + c, r * cols + c + 1, (r + 1) * cols + c + 1, (r + 1) * cols + c)
         for r in range(rows - 1) for c in range(cols - 1)
         if max(verts[r * cols + c][2], verts[(r + 1) * cols + c + 1][2]) > -0.29]
mesh("snow", verts, faces, [SNOW])
mesh("ice", [(-10, -14, 0), (10, -14, 0), (10, 14, 0), (-10, 14, 0)], [(0, 1, 2, 3)], [ICE])

def ribbon(points, width, mat, z=0.004):
    """A flat stripe along points, thinner at its ends."""
    verts, faces = [], []
    for i, p in enumerate(points):
        a, b = points[max(i - 1, 0)], points[min(i + 1, len(points) - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        l = math.hypot(dx, dy) or 1
        w = width * (0.25 + 0.75 * math.sin(math.pi * min(max(i / (len(points) - 1), 0.02), 0.98)) ** 0.5) / 2
        verts += [(p[0] - dy / l * w, p[1] + dx / l * w, z), (p[0] + dy / l * w, p[1] - dx / l * w, z)]
        if i:
            faces.append((2 * i - 2, 2 * i - 1, 2 * i + 1, 2 * i))
    return mesh("ribbon", verts, faces, [mat], False)

def see_through(name, color, most, scale):
    """Paint or frost worn away in places."""
    m, t, b = material(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = 0.6
    pos = t.nodes.new("ShaderNodeNewGeometry").outputs["Position"]
    n = node(t, "ShaderNodeTexNoise", Scale=scale, Detail=6.0, Roughness=0.7)
    t.links.new(pos, n.inputs["Vector"])
    t.links.new(ramp(t, n.outputs[0], [(0.36, (0, 0, 0)), (0.60, (most,) * 3)]), b.inputs["Alpha"])
    return m

SKATE = see_through("skate marks", (0.80, 0.93, 0.97), 0.55, 1.2)
PAINT = see_through("line paint", (0.50, 0.06, 0.05), 0.78, 3.0)
for i in range(95):
    x, y = random.uniform(-6.2, 6.2), random.uniform(-10.4, 10.4)
    r, a, turn = random.uniform(1.5, 9), random.uniform(0, math.tau), random.choice((-1, 1)) * random.uniform(0.25, 0.9)
    pts = [(x + r * (math.cos(a + turn * k / 24) - math.cos(a)), y + r * (math.sin(a + turn * k / 24) - math.sin(a))) for k in range(25)]
    if all(outside(*p) < -0.2 for p in pts):
        ribbon(pts, random.uniform(0.025, 0.06), SKATE)

ribbon([(-GOAL, -HALF_Y), (0, -HALF_Y), (GOAL, -HALF_Y)], 0.14, PAINT, 0.006)
ribbon([(-GOAL, HALF_Y), (0, HALF_Y), (GOAL, HALF_Y)], 0.14, PAINT, 0.006)

def circle(cx, cy, r, a0, a1, width):
    ribbon([(cx + r * math.cos(a0 + (a1 - a0) * k / 72), cy + r * math.sin(a0 + (a1 - a0) * k / 72)) for k in range(73)], width, PAINT, 0.006)

circle(0, 0, 2.6, -0.1, math.tau + 0.1, 0.17)
for y in (-0.16, 0.16): # each screen shows its side of the centre line
    ribbon([(-7 + 14 * k / 20, y) for k in range(21)], 0.24, PAINT, 0.006)
circle(0, -HALF_Y, GOAL + 0.7, 0, math.pi, 0.17)
circle(0, HALF_Y, GOAL + 0.7, math.pi, math.tau, 0.17)

def tree(x, y, size, turn):
    """A pine from above: tiers of narrow branches, each with snow lying along it."""
    for tier in range(7):
        k = tier / 7
        branches = 17 - 2 * tier
        reach, z = size * (1 - k), size * (0.3 + 1.6 * k)
        green, white = ([], []), ([], [])
        for i in range(branches):
            a = math.tau * (i + random.uniform(-0.25, 0.25)) / branches + turn + tier * 0.7
            length = reach * random.uniform(0.82, 1.08)
            for (verts, faces), wide, long, lift in ((green, 0.62, 1.0, 0.0), (white, 0.40, 0.90, 0.05 * size)):
                w = wide * math.tau * length / branches
                along = lambda f, side, up: (math.cos(a) * length * f - math.sin(a) * side,
                                             math.sin(a) * length * f + math.cos(a) * side, z + lift + up - 0.45 * length * f)
                n = len(verts)
                verts += [along(0, 0, 0.1), along(0.55 * long, w / 2, -0.05), along(0.8 * long, w / 3, -0.05), along(long, 0, 0),
                          along(0.8 * long, -w / 3, -0.05), along(0.55 * long, -w / 2, -0.05), along(0.6 * long, 0, 0.05)]
                faces += [(n, n + 6, n + 1), (n + 1, n + 6, n + 2), (n + 2, n + 6, n + 3), (n + 3, n + 6, n + 4), (n + 4, n + 6, n + 5), (n + 5, n + 6, n)]
        for (verts, faces), mat in ((green, PINE), (white, SNOW)):
            mesh("pine", verts, faces, [mat], False).location = (x, y, 0.6)

for x, y, size in ((-8.0, 11.7, 2.3), (7.9, 12.1, 2.5), (-8.6, 7.6, 1.8), (8.7, 5.0, 1.7), (-8.5, 1.9, 1.6),
                   (8.5, -2.6, 1.8), (-8.7, -4.2, 1.9), (8.1, -11.9, 2.4), (-7.9, -12.1, 2.3), (8.8, -7.6, 1.6)):
    tree(x, y, size, random.uniform(0, 6))

for x, y, r in ((-7.35, 4.7, 0.42), (-7.5, 4.05, 0.28), (7.4, 1.4, 0.45), (7.45, -5.5, 0.36), (-7.4, -8.2, 0.44), (7.3, 8.5, 0.40), (7.55, 7.9, 0.25)):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=r, location=(x, y, 0.75))
    o = bpy.context.object
    for v in o.data.vertices:
        v.co *= 1 + 0.35 * noise.noise(v.co * 2.6 / r * 0.4 + Vector((x, y, 0)))
    o.data.materials.append(STONE)
    o.data.materials.append(SNOW)
    for p in o.data.polygons:
        p.material_index = 1 if p.normal.z > 0.80 else 0

def lantern(x, y):
    """A goal post: a lit lantern on a stump."""
    stump = wood_material("stump", (0.62, 0.42, 0.24), (0.36, 0.20, 0.10), 16)
    o = lathe("stump", [(0.52, 0.0, BARK), (0.50, 0.62, BARK), (0.45, 0.66, BARK), (0.44, 0.66, stump), (0.0, 0.67, stump)], 40, 0.12)
    o.location = (x, y, 0)
    for size, z, h, mat in ((0.25, 0.70, 0.06, IRON), (0.24, 0.98, 0.50, GLOW), (0.12, 1.27, 0.06, IRON)):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z), rotation=(0, 0, 0.5))
        bpy.context.object.scale = (size * 2, size * 2, h)
        bpy.context.object.data.materials.append(mat)
    for i in range(4):
        a = 0.5 + math.pi / 4 + i * math.pi / 2
        bpy.ops.mesh.primitive_cylinder_add(radius=0.03, depth=0.55, location=(x + 0.36 * math.cos(a), y + 0.36 * math.sin(a), 0.98))
        bpy.context.object.data.materials.append(IRON)
    for dx, dy in ((0.75, 0), (-0.75, 0), (0, 0.75 if y < 0 else -0.75)): # beside it, or its own roof hides the light
        light = bpy.data.objects.new("lantern", bpy.data.lights.new("lantern", "POINT"))
        light.data.energy, light.data.color, light.data.shadow_soft_size = 75, (1.0, 0.48, 0.14), 0.25
        light.location = (x + dx, y + dy, 1.0)
        scene.collection.objects.link(light)

for y in (HALF_Y + 0.15, -HALF_Y - 0.15):
    lantern(-GOAL - 0.45, y)
    lantern(GOAL + 0.45, y)

def paddle(x, y, band, turn):
    top = wood_material("turned wood", (0.70, 0.42, 0.20), (0.56, 0.31, 0.14), 7)
    o = lathe("paddle", [(1.16, 0.02, FELT), (1.22, 0.08, FELT), (1.22, 0.20, FELT), (1.21, 0.22, band), (1.21, 0.42, band),
                         (1.13, 0.52, band), (0.98, 0.52, band), (0.95, 0.42, top), (0.62, 0.36, top), (0.46, 0.44, top),
                         (0.38, 0.65, top), (0.40, 0.80, top), (0.50, 0.90, band), (0.55, 1.05, band), (0.52, 1.20, band), (0.40, 1.33, band), (0.22, 1.40, band), (0.0, 1.42, band)])
    o.location, o.rotation_euler = (x, y, 0), (0, 0, turn)

def puck(x, y):
    rings = wood_material("log slice", (0.93, 0.76, 0.50), (0.66, 0.42, 0.20), 17, 1.0)
    o = lathe("puck", [(0.70, 0.01, BARK), (0.74, 0.05, BARK), (0.74, 0.26, BARK), (0.70, 0.31, BARK), (0.63, 0.32, rings), (0.0, 0.32, rings)], 48, 0.07)
    o.location, o.rotation_euler = (x, y, 0), (0, 0, 0.7)

if WHAT == "all":
    paddle(1.7, -7.0, RED, 0.4)
    paddle(-1.6, 6.6, BLUE, 1.9)
    puck(-1.9, -2.7)
if PIECE:
    for o in list(scene.collection.objects): # the pond and its lanterns
        bpy.data.objects.remove(o)
    if WHAT == "puck":
        puck(0, 0)
    else:
        paddle(0, 0, RED if WHAT == "red" else BLUE, 0.4)

# --- Light, camera, picture -------------------------------------------------------

sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy, sun.data.color, sun.data.angle = 3.4, (1.0, 0.70, 0.44), math.radians(2.5)
TURN = math.pi if WHAT == "turned" else 0
sun.rotation_euler = (math.radians(36), math.radians(-46), 0)
sun.rotation_euler = (Matrix.Rotation(TURN, 3, "Z") @ sun.rotation_euler.to_matrix()).to_euler()
scene.collection.objects.link(sun)
world = bpy.data.worlds.new("sky")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.27, 0.40, 0.85, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.62
scene.world = world

camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
camera.data.type, camera.data.ortho_scale = "ORTHO", 4 if PIECE else 24
camera.location, camera.rotation_euler = (0, 0, 30), (0, 0, TURN)
scene.collection.objects.link(camera)
scene.camera = camera
r = scene.render
r.engine = "CYCLES"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
r.resolution_x, r.resolution_y = (64 * SCALE, 64 * SCALE) if PIECE else (256 * SCALE, 384 * SCALE)
r.film_transparent = PIECE
r.filepath = OUT
r.threads_mode, r.threads = "FIXED", 8
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"
bpy.ops.render.render(write_still=True)
