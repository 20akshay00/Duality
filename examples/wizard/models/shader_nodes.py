# Small helpers for building Blender shader node trees in a few lines, shared by the wizard game's
# scripts (style_materials.py and any new model). Each takes the node tree `t` and returns an output
# socket, so calls nest: steps_ramp(t, noise_node(t, coord, 0.35), stops).

import bpy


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
