# Makes models/tower.glb (3D-20, act 1): the inside of the observatory's clock tower, seen by a camera
# rising up its middle. An octagonal shaft, 4 m from the middle to each wall, 25 m high: the gear room
# with four hanging lanterns (0-7 m), a landing, the shaft with its clock dial and windows (7-17 m), a
# gallery, and the ribbed dome with an open oculus, moonlight falling slantwise through it. Only the
# faces seen from inside are made. The parts are separate objects (so separate MeshInstance3Ds) so that
# the DS skips whichever the camera can't see. The gears are separate models (gears_blender.py), lit
# by the scene's lights because they move.
#
# The lighting is baked: the DS lights a vertex only with directional lights (no lamps that light what
# is near them), so this script works out each vertex's colour here, from the lanterns, the dial, the
# windows and the moon, darkened where surfaces meet (ambient occlusion), and stores it in the model.
# Its materials are unlit, so the DS draws those colours as they are and blends them across each
# polygon; surfaces are cut into a grid of about 1.4 m so that a pool of light has vertices to sit on.
# Run with Blender 4.x from this folder:
#
#     blender --background --factory-startup --python tower_blender.py -- tower.glb
#
# Blender's z is up; the export turns it to the game's y (Blender's +y becomes the game's -z).

import math
import sys

import bmesh
import bpy
from mathutils import Vector

out = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)

APOTHEM = 4.0                                  # middle to each wall
CORNER = APOTHEM / math.cos(math.pi / 8)       # middle to each corner
GEAR_ROOM_TOP = 7.0
GALLERY = 17.0
DOME_BASE = 18.0
DOME_TOP = 25.0
OCULUS = 1.0                                   # radius of the opening at the top
HOLE = 2.2                                     # radius of the hole in the landing and gallery
FLOOR_THICK = 0.3
CELL = 1.4                                     # the grid's size, for the baked light


def corner(k, radius=CORNER):
    """Corner k of an octagon (between sides k and k + 1), its sides facing 0, 45, 90 ... degrees."""
    a = math.radians(45 * k + 22.5)
    return Vector((radius * math.cos(a), radius * math.sin(a), 0))


def side_frame(k):
    """Side k's middle direction (outwards) and its rightward direction as seen from the middle."""
    a = math.radians(45 * k)
    return Vector((math.cos(a), math.sin(a), 0)), Vector((math.sin(a), -math.cos(a), 0))


# --- The light ------------------------------------------------------------------------------------

# Surface colours (what the light is multiplied by), and the glowing ones (drawn as they are).
ALBEDO = {
    "Stone": Vector((0.62, 0.56, 0.50)),
    "Wood": Vector((0.60, 0.40, 0.24)),
    "Brass": Vector((0.95, 0.70, 0.32)),
    "Ink": Vector((0.10, 0.08, 0.07)),
    "Iron": Vector((0.20, 0.19, 0.18)),
}
GLOW = {
    "Window": Vector((0.42, 0.56, 0.95)),
    "Dial": Vector((1.00, 0.90, 0.62)),
    "Flame": Vector((1.00, 0.80, 0.45)),
}

# Lanterns: four in the gear room, hanging from the landing, and two in the shaft, from the gallery.
LANTERNS = [corner(k, CORNER - 1.0) + Vector((0, 0, 5.0)) for k in (0, 2, 4, 6)]
LANTERNS += [corner(k, CORNER - 1.0) + Vector((0, 0, 14.6)) for k in (1, 5)]
DIAL_CENTRE = side_frame(0)[0] * (APOTHEM - 0.02) + Vector((0, 0, 12))
WINDOW_SIDES = (2, 4, 6)
WINDOW_BOTTOM, WINDOW_TOP = 9.0, 14.5
# The moonbeam: from the oculus, slanting down to the gallery floor beside its hole, on the side the
# camera faces at the end of its climb (it turns 160 degrees: towards Blender's -y, a little -x).
BEAM_TOP = Vector((0, 0, DOME_TOP))
BEAM_FOOT = Vector((-1.0, -2.85, GALLERY))
BEAM_RADIUS = 0.9

WARM = Vector((1.00, 0.58, 0.26))
COOL = Vector((0.45, 0.58, 1.00))
AMBIENT = Vector((0.06, 0.06, 0.09))


def smooth(edge0, edge1, x):
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3 - 2 * t)


def lamp(p, n, at, colour, strength, reach):
    """A point light: brighter facing it, fading with distance out to `reach`."""
    v = at - p
    d = v.length
    if d < 1e-6:
        return Vector((0, 0, 0))
    facing = max(0.0, n.dot(v / d))
    facing = 0.25 + 0.75 * facing if facing > 0 else 0.0        # a little wrap: softer edges
    fade = strength / (1 + (d / 2.0) ** 2) * (1 - smooth(reach * 0.6, reach, d))
    return colour * (facing * fade)


def moonbeam(p, n):
    """Moonlight inside the slanting beam, on the faces it falls on."""
    axis = BEAM_FOOT - BEAM_TOP
    length = axis.length
    down = axis / length
    t = max(0.0, min(length + 0.5, (p - BEAM_TOP).dot(down)))
    off = (p - (BEAM_TOP + down * t)).length
    inside = 1 - smooth(BEAM_RADIUS * 0.6, BEAM_RADIUS * 1.6, off)
    return COOL * (1.6 * inside * max(0.0, n.dot(-down)))


def occlusion(p, n):
    """Darker where surfaces meet: walls near floors and ceilings and in corners, floors near walls."""
    to_wall = APOTHEM - max(p.dot(side_frame(k)[0]) for k in range(8))
    if abs(n.z) < 0.5:                                         # an upright surface
        levels = (0, GEAR_ROOM_TOP - FLOOR_THICK, GEAR_ROOM_TOP, GALLERY - FLOOR_THICK, GALLERY)
        gap = min(abs(p.z - h) for h in levels)
        to_corner = min((Vector((p.x, p.y, 0)) - corner(k)).length for k in range(8))
        return (0.40 + 0.60 * smooth(0, 1.4, gap)) * (0.55 + 0.45 * smooth(0.3, 1.2, to_corner))
    return 0.45 + 0.55 * smooth(0, 1.4, to_wall)


def light(p, n):
    c = AMBIENT.copy()
    for q in LANTERNS:
        c += lamp(p, n, q, WARM, 2.4, 9)
    out0 = side_frame(0)[0]
    c += lamp(p, n, DIAL_CENTRE - out0 * 0.8, Vector((1.0, 0.82, 0.5)), 2.0, 8)
    for k in WINDOW_SIDES:
        o = side_frame(k)[0]
        c += lamp(p, n, o * (APOTHEM - 0.6) + Vector((0, 0, 12)), COOL, 1.7, 8)
    c += lamp(p, n, Vector((0, 0, DOME_TOP - 0.5)), COOL, 1.4, 9)  # the sky's glow through the oculus
    c += moonbeam(p, n)
    return c * occlusion(p, n)


def baked(p, n, mat):
    if mat in GLOW:
        return GLOW[mat]
    c = ALBEDO[mat] * light(p, n)
    return Vector([min(1.0, x) for x in c])


# --- Building the parts ---------------------------------------------------------------------------

def unlit_material(name):
    """A material that shows the vertex colours unlit (glTF's KHR_materials_unlit)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nodes = m.node_tree.nodes
    nodes.clear()
    colour = nodes.new("ShaderNodeVertexColor")
    colour.layer_name = "Col"
    output = nodes.new("ShaderNodeOutputMaterial")
    m.node_tree.links.new(colour.outputs["Color"], output.inputs["Surface"])
    return m


MATERIALS = {name: unlit_material(name) for name in [*ALBEDO, *GLOW]}


class Part:
    """One object: faces added with the side they must face, each with a material."""

    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.slots = []

    def face(self, points, facing, mat):
        points = [Vector(p) for p in points]
        normal = (points[1] - points[0]).cross(points[2] - points[0])
        if normal.dot(Vector(facing)) < 0:
            points.reverse()
        f = self.bm.faces.new([self.bm.verts.new(p) for p in points])
        if mat not in self.slots:
            self.slots.append(mat)
        f.material_index = self.slots.index(mat)

    def grid(self, a, b, c, d, facing, mat, cell=CELL, across=None):
        """The quad a b c d (a to b along, b to c up) cut into about cell x cell pieces, or into
        `across` pieces along. Neighbours must cut a shared edge alike: a vertex in the middle of
        another polygon's edge leaves a crack (and edge marking outlines it)."""
        a, b, c, d = Vector(a), Vector(b), Vector(c), Vector(d)
        nu = across or max(1, round((b - a).length / cell))
        nv = max(1, round((d - a).length / cell))

        def at(u, v):
            bottom = a.lerp(b, u / nu)
            top = d.lerp(c, u / nu)
            return bottom.lerp(top, v / nv)

        for i in range(nu):
            for j in range(nv):
                self.face([at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)], facing, mat)

    def box(self, centre, half, mat):
        c, h = Vector(centre), Vector(half)
        for axis in range(3):
            for sign in (-1, 1):
                n = Vector((0, 0, 0))
                n[axis] = sign
                u, v = [i for i in range(3) if i != axis]
                pts = []
                for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    p = c.copy()
                    p[axis] += sign * h[axis]
                    p[u] += su * h[u]
                    p[v] += sv * h[v]
                    pts.append(p)
                self.face(pts, n, mat)

    def finish(self):
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=0.0001)
        self.bm.normal_update()
        mesh = bpy.data.meshes.new(self.name)
        for m in self.slots:
            mesh.materials.append(MATERIALS[m])
        self.bm.to_mesh(mesh)
        self.bm.free()
        # The baked light, one colour per face corner (faces of different materials share vertices).
        colours = mesh.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
        for poly in mesh.polygons:
            mat = self.slots[poly.material_index]
            for li in poly.loop_indices:
                p = mesh.vertices[mesh.loops[li].vertex_index].co
                colours.data[li].color = (*baked(p, poly.normal, mat), 1)
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)


def walls(part, z0, z1):
    """The eight walls between z0 and z1, facing in, with a pilaster at each corner."""
    for k in range(8):
        a, b = corner(k - 1), corner(k)
        inward = -(a + b)
        up0, up1 = Vector((0, 0, z0)), Vector((0, 0, z1))
        part.grid(a + up0, b + up0, b + up1, a + up1, inward, "Stone")
        # The pilaster: a narrow upright in the corner, its two faces turned towards the middle.
        c = corner(k)
        ang = math.radians(45 * k + 22.5)
        inset = Vector((-0.35 * math.cos(ang), -0.35 * math.sin(ang), 0))
        for turn in (-1, 1):
            t = ang + turn * math.radians(67.5)
            w = Vector((0.45 * math.cos(t), 0.45 * math.sin(t), 0))
            p0 = c + inset
            part.grid(p0 + up0, p0 + w + up0, p0 + w + up1, p0 + up1, -(p0 + w / 2),
                      "Stone" if turn < 0 else "Wood")


def octagon_ring(part, z, r0, r1, facing, mat):
    """The flat octagonal ring between radii r0 and r1 (corner radii) at height z."""
    for k in range(8):
        a0, b0 = corner(k - 1, r0), corner(k, r0)
        a1, b1 = corner(k - 1, r1), corner(k, r1)
        h = Vector((0, 0, z))
        if r0 == 0:
            m = (a1 + b1) / 2                                  # two pieces, as the rings round it
            part.face([h, a1 + h, m + h], facing, mat)
            part.face([h, m + h, b1 + h], facing, mat)
        else:
            part.grid(a0 + h, b0 + h, b1 + h, a1 + h, facing, mat, across=2)


def ring_floor(part, z, mat):
    """An octagonal floor round a hole: its top, its underside and the hole's edge."""
    for r0, r1 in ((HOLE, 3.3), (3.3, CORNER)):
        octagon_ring(part, z, r0, r1, (0, 0, 1), mat)
        octagon_ring(part, z - FLOOR_THICK, r0, r1, (0, 0, -1), mat)
    for k in range(8):
        a, b = corner(k - 1, HOLE), corner(k, HOLE)
        lo, hi = Vector((0, 0, z - FLOOR_THICK)), Vector((0, 0, z))
        part.face([a + lo, b + lo, b + hi, a + hi], -(a + b), "Brass")


# The gear room: its floor (with a brass ring under the climb), walls and the landing; the lanterns.
floor = Part("Floor")
octagon_ring(floor, 0, 0, 1.3, (0, 0, 1), "Wood")
octagon_ring(floor, 0.01, 1.3, 1.6, (0, 0, 1), "Brass")
octagon_ring(floor, 0, 1.6, 3.0, (0, 0, 1), "Wood")
octagon_ring(floor, 0, 3.0, CORNER, (0, 0, 1), "Wood")
floor.finish()

low = Part("GearRoomWalls")
walls(low, 0, GEAR_ROOM_TOP)
low.finish()

lanterns = Part("Lanterns")
for q in LANTERNS:
    lanterns.box(q, (0.16, 0.16, 0.22), "Flame")
    lanterns.box(q + Vector((0, 0, 0.27)), (0.2, 0.2, 0.05), "Iron")           # the cap
    chain_top = (GEAR_ROOM_TOP if q.z < GEAR_ROOM_TOP else GALLERY) - FLOOR_THICK
    mid_z = (q.z + 0.32 + chain_top) / 2
    lanterns.box(Vector((q.x, q.y, mid_z)), (0.02, 0.02, (chain_top - q.z - 0.32) / 2), "Iron")
lanterns.finish()

landing = Part("Landing")
ring_floor(landing, GEAR_ROOM_TOP, "Wood")
landing.finish()

# The shaft: walls, three pairs of tall windows (moonlit glass), and the clock dial on side 0.
mid = Part("ShaftWalls")
walls(mid, GEAR_ROOM_TOP, DOME_BASE)
for k in WINDOW_SIDES:
    out_dir, right = side_frame(k)
    base = out_dir * (APOTHEM - 0.01)
    for w in (-0.5, 0.5):                                      # two lancets side by side
        c = base + right * w
        hw = right * 0.3
        lo, hi = Vector((0, 0, WINDOW_BOTTOM)), Vector((0, 0, WINDOW_TOP))
        mid.face([c - hw + lo, c + hw + lo, c + hw + hi, c - hw + hi], -out_dir, "Window")
mid.finish()

dial = Part("ClockDial")
out_dir, right = side_frame(0)
up = Vector((0, 0, 1))
SEGMENTS = 16
for i in range(SEGMENTS):
    a0, a1 = 2 * math.pi * i / SEGMENTS, 2 * math.pi * (i + 1) / SEGMENTS
    d0 = right * math.cos(a0) + up * math.sin(a0)
    d1 = right * math.cos(a1) + up * math.sin(a1)
    dial.face([DIAL_CENTRE, DIAL_CENTRE + d0 * 1.8, DIAL_CENTRE + d1 * 1.8], -out_dir, "Dial")
    dial.face([DIAL_CENTRE + d0 * 1.8, DIAL_CENTRE + d0 * 2.0, DIAL_CENTRE + d1 * 2.0, DIAL_CENTRE + d1 * 1.8],
              -out_dir, "Brass")
for h in range(12):                                            # the hour marks
    a = 2 * math.pi * h / 12
    d = right * math.cos(a) + up * math.sin(a)
    s = right * -math.sin(a) + up * math.cos(a)
    c = DIAL_CENTRE - out_dir * 0.01
    w = 0.08 if h % 3 else 0.14
    dial.face([c + d * 1.45 - s * w, c + d * 1.75 - s * w, c + d * 1.75 + s * w, c + d * 1.45 + s * w],
              -out_dir, "Ink")
dial.finish()

gallery = Part("Gallery")
ring_floor(gallery, GALLERY, "Wood")
gallery.finish()

# The dome: six rings of panels from its base to the oculus, facing in and down, with a brass rib
# along each corner line.
dome = Part("Dome")
RINGS = 6


def dome_point(k, t, inset=0.0):
    """Corner line k at height fraction t (0: base, 1: oculus), `inset` metres towards the middle."""
    a = t * math.pi / 2
    radius = OCULUS + (CORNER - OCULUS) * math.cos(a) - inset
    return corner(k, radius) + Vector((0, 0, DOME_BASE + (DOME_TOP - DOME_BASE) * math.sin(a)))


for r in range(RINGS):
    t0, t1 = r / RINGS, (r + 1) / RINGS
    for k in range(8):
        pts = [dome_point(k - 1, t0), dome_point(k, t0), dome_point(k, t1), dome_point(k - 1, t1)]
        mid_pt = sum(pts, Vector()) / 4
        dome.grid(*pts, Vector((-mid_pt.x, -mid_pt.y, -0.3)), "Stone", cell=2.0, across=2)
        a, b = dome_point(k, t0, 0.12), dome_point(k, t1, 0.12)
        ang = math.radians(45 * k + 22.5)
        side = Vector((-math.sin(ang), math.cos(ang), 0)) * 0.12
        dome.face([a - side, a + side, b + side, b - side], (-a.x, -a.y, 0), "Brass")
dome.finish()

# The moonbeam itself: an open eight-sided tube from the oculus to the gallery floor, drawn
# see-through (materials/tower/Moonbeam.material.json). Its own material, unlit, no vertex colours.
beam_mat = bpy.data.materials.new("Moonbeam")
beam_mat.use_nodes = True
beam_mat.node_tree.nodes.clear()
rgb = beam_mat.node_tree.nodes.new("ShaderNodeRGB")
rgb.outputs[0].default_value = (0.6, 0.7, 1.0, 1)
beam_out = beam_mat.node_tree.nodes.new("ShaderNodeOutputMaterial")
beam_mat.node_tree.links.new(rgb.outputs[0], beam_out.inputs["Surface"])
bm = bmesh.new()
axis = (BEAM_FOOT - BEAM_TOP).normalized()
u = axis.orthogonal().normalized()
v = axis.cross(u)
for k in range(8):
    a0, a1 = 2 * math.pi * k / 8, 2 * math.pi * (k + 1) / 8
    r0 = (u * math.cos(a0) + v * math.sin(a0)) * BEAM_RADIUS
    r1 = (u * math.cos(a1) + v * math.sin(a1)) * BEAM_RADIUS
    bm.faces.new([bm.verts.new(p) for p in (BEAM_TOP + r0 * 0.8, BEAM_TOP + r1 * 0.8, BEAM_FOOT + r1, BEAM_FOOT + r0)])
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0001)
beam_mesh = bpy.data.meshes.new("Moonbeam")
beam_mesh.materials.append(beam_mat)
bm.to_mesh(beam_mesh)
bm.free()
bpy.context.scene.collection.objects.link(bpy.data.objects.new("Moonbeam", beam_mesh))

bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, export_materials="EXPORT",
                          export_vertex_color="MATERIAL")
