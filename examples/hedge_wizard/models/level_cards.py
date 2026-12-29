# Cut-out cards: small pictures drawn here texel by texel (grass tufts, hanging vines), on flat or crossed
# quads. During the level's bake they stand in the scene with a cut-out material, so their shadows fall into
# the level's texture; afterwards their own light is baked into their vertex colours (bake_card_light),
# which the DS multiplies with the picture. Exported as a model of their own (one texture each, Palette16).

import math
import os
import random

import bpy


def draw_image(folder, name, width, height, draw):
    """A transparent image filled by draw(plot), plot(x, y, rgb) (y up), saved as folder/name.png."""
    img = bpy.data.images.new(name, width, height, alpha=True)
    px = [0.0] * (width * height * 4)

    def plot(xx, yy, colour):
        if 0 <= xx < width and 0 <= yy < height:
            i = (yy * width + xx) * 4
            px[i:i + 4] = [*colour, 1.0]
    draw(plot)
    img.pixels = px
    img.filepath_raw = os.path.join(folder, name + ".png")
    img.file_format = "PNG"
    img.save()
    return img


def tuft_picture(colours):
    """64 x 64: seven thick blades from the bottom edge, curving, colours[0] at the root to colours[1] at
    the tip (style_materials.PALETTES' "tuft")."""
    def draw(plot):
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
                colour = tuple(r + (q - r) * f for r, q in zip(*colours))   # root to tip
                for xx in range(int(cx - w), int(cx + w) + 1):
                    plot(xx, yy, colour)
    return draw


def vine_picture(colours):
    """32 x 128: a vine hanging from the top, a wavy stem (colours[0]) and pairs of round leaves,
    colours[1] at the top to colours[2] at the bottom (PALETTES' "vine")."""
    def draw(plot):
        for yy in range(128):
            f = yy / 127
            cx = 16 + 5 * math.sin(yy * 0.11)
            for xx in range(int(cx - 1), int(cx + 2)):
                plot(xx, yy, colours[0])
            if yy % 14 == 7:
                for side in (-1, 1):
                    lx, ly = cx + side * 6, yy
                    for dx in range(-5, 6):
                        for dy in range(-4, 5):
                            if (dx / 5) ** 2 + (dy / 4) ** 2 <= 1:
                                top, bottom = colours[1:]
                                plot(int(lx + dx), int(ly + dy), tuple(a + (b - a) * f for a, b in zip(top, bottom)))
    return draw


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
    """One quad showing a whole picture: corners bottom-left, bottom-right, top-right, top-left; `slot` is
    the material (which picture)."""
    f = bm.faces.new([bm.verts.new(c) for c in corners])
    f.material_index = slot
    for loop, t in zip(f.loops, [(0, 0), (1, 0), (1, 1), (0, 1)]):
        loop[uv].uv = t


def bake_card_light(cards_obj, light_scale, label):
    """After the level's bake (same scene and light): bakes the light alone (no colour pass) into the
    cards' vertex colours, scaled by `light_scale` so full sun stays under 1 (the DS's colours stop there;
    draw the pictures bright to make up for it). A plain leaf material for this bake, without the cut-out:
    a vertex sits at a card's corner, where the picture is see-through, and Cycles would find no surface
    there to light. The cards' own materials are put back afterwards."""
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
    for _ in card_materials:
        cards_obj.data.materials.append(leaf)
    colours = cards_obj.data.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    cards_obj.data.color_attributes.active_color = colours
    bpy.ops.object.select_all(action="DESELECT")
    cards_obj.select_set(True)
    bpy.context.view_layer.objects.active = cards_obj
    bpy.context.scene.render.bake.use_pass_color = False
    bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"}, target="VERTEX_COLORS")
    for c in colours.data:
        r, g, b, _ = c.color
        c.color = (min(1.0, r * light_scale), min(1.0, g * light_scale), min(1.0, b * light_scale), 1.0)
    lights = sorted(c.color[1] for c in colours.data)
    print("%s: card light %.2f .. %.2f, median %.2f (green, after scaling)" % (label, lights[0], lights[-1],
                                                                            lights[len(lights) // 2]))
    cards_obj.data.materials.clear()
    for m in card_materials:
        cards_obj.data.materials.append(m)


def card_material(name, image):
    """What the game gets: double-sided (a card is seen from both sides), the picture times the baked
    light in the vertex colours."""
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
