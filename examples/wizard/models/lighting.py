# The wizard game's light, shared by clearing_blender.py (the bake) and sky_blender.py (the panorama), so
# the sky's glow is where the shadows say the sun is.
#
# The look is cartoony: a warm, golden sun (the key light) and a cool blue-green sky filling the shade, so
# lit faces lean orange and shaded ones teal (examples/looktest's light was neutral). The colours are
# strong on purpose; the bake writes them as they are (view transform Standard).
#
# The sun's place: SUN_ELEVATION above the horizon, at SUN_AZIMUTH from Blender's +x towards +y. 125
# degrees is behind and to the left of the starting view (which looks along Blender's +y), so shadows
# fall towards the viewer and lit tops show the warm colour.

import math

import bpy

SUN_ELEVATION = 42.0
SUN_AZIMUTH = 125.0
SUN_COLOUR = (1.0, 0.80, 0.55)
SHADE_COLOUR = (0.38, 0.62, 0.80)          # the sky's fill for the bake: cool, a little green


def add_sun(scene, energy):
    sun_data = bpy.data.lights.new("Sun", "SUN")
    sun_data.energy = energy
    sun_data.color = SUN_COLOUR
    sun_data.angle = math.radians(3.0)                  # soft-edged shadows
    sun = bpy.data.objects.new("Sun", sun_data)
    # A sun lamp shines along its -z: tilt it down from the zenith by 90 - elevation, then turn it so the
    # light travels away from the azimuth.
    sun.rotation_euler = (math.radians(90.0 - SUN_ELEVATION), 0, math.radians(SUN_AZIMUTH + 90.0))
    scene.collection.objects.link(sun)
    return sun


def add_bake_light(scene, sun_energy=2.4, fill=0.75):
    """For the level's bake: the sun and an even sky of SHADE_COLOUR. An even colour, not Nishita's sky,
    so the shade is the chosen teal rather than a realistic pale blue."""
    world = bpy.data.worlds.new("Shade")
    scene.world = world
    world.use_nodes = True
    background = world.node_tree.nodes["Background"]
    background.inputs["Color"].default_value = (*SHADE_COLOUR, 1)
    background.inputs["Strength"].default_value = fill
    return add_sun(scene, sun_energy)


def add_sun_and_sky(scene, sky_strength=0.28, sun_energy=2.4):
    """For the panorama: a Nishita sky and the sun lamp in the same place. Returns the sky texture node."""
    world = bpy.data.worlds.new("Sky")
    scene.world = world
    world.use_nodes = True
    sky = world.node_tree.nodes.new("ShaderNodeTexSky")
    sky.sky_type = "NISHITA"
    sky.sun_elevation = math.radians(SUN_ELEVATION)
    # Measured (2026-12-10, Blender 4.4): rotation 0 puts Nishita's sun at +y, 90 at +x.
    sky.sun_rotation = math.radians(90.0 - SUN_AZIMUTH)
    # No disc: the sun lamp lights the land already, and the disc would light it a second time.
    sky.sun_disc = False
    sky.dust_density = 0.2                              # a small glow round the sun, not a white patch
    sky.air_density = 1.3                               # a deeper blue overhead
    background = world.node_tree.nodes["Background"]
    background.inputs["Strength"].default_value = sky_strength
    world.node_tree.links.new(sky.outputs["Color"], background.inputs["Color"])
    add_sun(scene, sun_energy)
    return sky
