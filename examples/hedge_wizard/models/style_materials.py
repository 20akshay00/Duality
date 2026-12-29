# The wizard game's level materials, in its cartoony look: big flat patches of colour (hard-stepped ramps
# over large noise), grass on every face that looks up, warm earth strata, cool lavender rock. One palette
# per mood; a new mood is a new entry in PALETTES. The bake (level_bake.py) turns them into one texture.
#
# Albedos stay at or under about 0.5 in their strongest channel: the warm sun at 2.4 on top of the fill
# would clip anything brighter to white (nothing past 1.0 survives in the PNG).

from shader_nodes import bump, math_node, mix_colour, new_material, noise_node, ramp_node, separate, steps_ramp

PALETTES = {
    "day": {
        "glow": False,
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
        "glow": True,                                                 # flowers, rune veins and crystals glow
        "grass": [(0.0, (0.04, 0.20, 0.26)), (0.42, (0.06, 0.28, 0.32)), (0.62, (0.10, 0.36, 0.36))],
        "flowers": ((1.0, 0.35, 0.90), (0.40, 1.0, 0.95)),
        "earth": ((0.20, 0.14, 0.30), (0.26, 0.18, 0.36)),
        "cliff": ((0.22, 0.14, 0.34), (0.17, 0.10, 0.28), (0.28, 0.18, 0.40)), "deep": (0.06, 0.04, 0.12),
        "rock": ((0.16, 0.14, 0.30), (0.20, 0.17, 0.36), (0.25, 0.21, 0.42)),
        "stone": ((0.30, 0.26, 0.42), (0.36, 0.30, 0.48)),
        "leaf": ((0.12, 0.10, 0.42), (0.30, 0.12, 0.50)),
        "tuft": ((0.05, 0.25, 0.35), (0.40, 1.0, 0.92)),
        "vine": ((0.25, 0.12, 0.40), (0.40, 0.25, 0.80), (0.60, 0.50, 1.0)),
    },
}
# The glows of the mystic mood: rune veins in the rock, and the crystals.
VEIN_COLOUR = (0.35, 1.0, 0.95)
CRYSTAL_COLOURS = ((0.35, 1.0, 0.95), (1.0, 0.35, 0.95))

# How much of the baked texture a part's faces get, relative to the grass the player walks on: less for
# what the camera sees rarely or from far ("under": a floating island's underside).
UV_WEIGHT = {"top": 1.0, "cliff": 0.6, "under": 0.2, "rock": 0.75, "stone": 0.85, "leaf": 0.35, "crystal": 0.3}


def grass_material(palette, path_mask=None):
    """Grass in big flat patches of three greens, a few flowers, and where `path_mask(t, coord)` (a
    socket, 0 to 1) says so, an earth path."""
    m, t, p, coord = new_material("Grass")
    patches = noise_node(t, coord, 0.35, 1.0)
    grass = steps_ramp(t, patches, palette["grass"])
    # Flowers: small dots where a Voronoi cell's centre is close, only in some patches; two colours.
    cells = t.nodes.new("ShaderNodeTexVoronoi")
    cells.inputs["Scale"].default_value = 6.0
    t.links.new(coord, cells.inputs["Vector"])
    dot = ramp_node(t, cells.outputs["Distance"], 0.07, 0.05)
    some = ramp_node(t, noise_node(t, coord, 0.9), 0.55, 0.6)
    flower_colour = mix_colour(t, ramp_node(t, cells.outputs["Color"], 0.45, 0.55), (*palette["flowers"][0], 1),
                               (*palette["flowers"][1], 1))
    flowers = math_node(t, "MULTIPLY", dot, some)
    grass = mix_colour(t, flowers, grass, flower_colour)
    if palette["glow"]:
        t.links.new(mix_colour(t, flowers, (0, 0, 0, 1), flower_colour), p.inputs["Emission Color"])
        p.inputs["Emission Strength"].default_value = 2.0
    if path_mask is not None:
        path = path_mask(t, coord)
        earth = steps_ramp(t, noise_node(t, coord, 2.5), [(0.0, palette["earth"][0]), (0.55, palette["earth"][1])])
        grass = mix_colour(t, path, grass, earth)
    t.links.new(grass, p.inputs["Base Color"])
    bump(t, p, noise_node(t, coord, 30.0), 0.35)
    return m


def cliff_material(palette):
    """Earth and rock under the grass: warm bands (strata) by height, wavering, darker further down."""
    m, t, p, coord = new_material("Cliff")
    _, _, z = separate(t, coord)
    waver = math_node(t, "MULTIPLY", math_node(t, "SUBTRACT", noise_node(t, coord, 0.8), 0.5), 0.5)
    strata = math_node(t, "FRACT", math_node(t, "MULTIPLY", math_node(t, "ADD", z, waver), 1.6))
    bands = steps_ramp(t, strata, [(0.0, palette["cliff"][0]), (0.35, palette["cliff"][1]),
                                   (0.7, palette["cliff"][2])])
    deep = ramp_node(t, z, -0.3, -2.5)
    t.links.new(mix_colour(t, math_node(t, "MULTIPLY", deep, 0.55), bands, (*palette["deep"], 1)),
                p.inputs["Base Color"])
    bump(t, p, strata, 0.25, 0.05)
    return m


def capped(t, p, coord, colour, palette):
    """Grass on faces that look up (column tops, boulders' backs): the island's greens."""
    geometry = t.nodes.new("ShaderNodeNewGeometry")
    _, _, up = separate(t, geometry.outputs["Normal"])
    cap = ramp_node(t, up, 0.72, 0.8)
    grass = steps_ramp(t, noise_node(t, coord, 0.35, 1.0), palette["grass"])
    t.links.new(mix_colour(t, cap, colour, grass), p.inputs["Base Color"])


def rock_material(palette):
    """The columns: cool lavender-grey stone, each facet a little different, lighter towards the top."""
    m, t, p, coord = new_material("Rock")
    _, _, z = separate(t, coord)
    rock = palette["rock"]
    facet = steps_ramp(t, noise_node(t, coord, 1.2, 0.0), [(0.0, rock[0]), (0.45, rock[1]), (0.6, rock[2])])
    lighter = mix_colour(t, ramp_node(t, z, 0.0, 3.5), (0.75, 0.75, 0.80, 1), (1.15, 1.1, 1.05, 1), blend="MIX")
    colour = mix_colour(t, 1.0, facet, lighter, blend="MULTIPLY")
    capped(t, p, coord, colour, palette)
    bump(t, p, noise_node(t, coord, 6.0), 0.3)
    if palette["glow"]:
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


def stone_material(palette):
    """Steps and boulders: warm sandstone in two tones, moss-green on their tops."""
    m, t, p, coord = new_material("Stone")
    tone = steps_ramp(t, noise_node(t, coord, 1.8), [(0.0, palette["stone"][0]), (0.5, palette["stone"][1])])
    capped(t, p, coord, tone, palette)
    bump(t, p, noise_node(t, coord, 9.0), 0.4)
    return m


def leaf_material(palette):
    m, t, p, coord = new_material("Leaf")
    t.links.new(steps_ramp(t, noise_node(t, coord, 1.5), [(0.0, palette["leaf"][0]), (0.5, palette["leaf"][1])]),
                p.inputs["Base Color"])
    return m


def crystal_material():
    """Glowing crystals: their colour as strong emission, so the bake spreads their light over the ground
    round them, and the texture shows them at full colour."""
    m, t, p, coord = new_material("Crystal")
    colours = mix_colour(t, ramp_node(t, noise_node(t, coord, 0.25, 0.0), 0.45, 0.55), (*CRYSTAL_COLOURS[0], 1),
                         (*CRYSTAL_COLOURS[1], 1))
    t.links.new(colours, p.inputs["Base Color"])
    t.links.new(colours, p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = 4.0
    return m


def level_materials(mood, path_mask=None):
    """Every level material of a mood, by short name: grass, cliff, rock, stone, leaf, and crystal where
    the mood glows. A level script hands this dict to level_shapes.Level."""
    palette = PALETTES[mood]
    materials = {"grass": grass_material(palette, path_mask), "cliff": cliff_material(palette),
                 "rock": rock_material(palette), "stone": stone_material(palette), "leaf": leaf_material(palette)}
    if palette["glow"]:
        materials["crystal"] = crystal_material()
    return materials
