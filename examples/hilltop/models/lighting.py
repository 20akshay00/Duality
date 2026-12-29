# The look test's light, shared by ruin_blender.py (the bake) and sky_blender.py (the panorama), so the
# sky shows its glow where the shadows say the sun is.
#
# The sun's place: SUN_ELEVATION above the horizon, at SUN_AZIMUTH measured from Blender's +x towards +y.
# 161.4 degrees puts it at the back left of the starting view (scenes/look.scene.json), so shadows fall
# towards the viewer.

import math

import bpy

SUN_ELEVATION = 30.0
SUN_AZIMUTH = 161.4


def add_sun_and_sky(scene, sky_strength=0.35, sun_energy=2.6, sun_disc=False):
    """A Nishita sky and a sun lamp in the same place. Returns the sky texture node."""
    world = bpy.data.worlds.new("Sky")
    scene.world = world
    world.use_nodes = True
    sky = world.node_tree.nodes.new("ShaderNodeTexSky")
    sky.sky_type = "NISHITA"
    sky.sun_elevation = math.radians(SUN_ELEVATION)
    # Measured (2026-12-10, Blender 4.4): rotation 0 puts Nishita's sun at +y, 90 at +x.
    sky.sun_rotation = math.radians(90.0 - SUN_AZIMUTH)
    sky.sun_disc = sun_disc
    # Less dust than Blender's 1.0: a smaller glow round the sun, which would otherwise clip to a large white
    # patch in the panorama (the view transform is Standard, so nothing past 1.0 survives).
    sky.dust_density = 0.3
    background = world.node_tree.nodes["Background"]
    background.inputs["Strength"].default_value = sky_strength
    world.node_tree.links.new(sky.outputs["Color"], background.inputs["Color"])

    sun_data = bpy.data.lights.new("Sun", "SUN")
    sun_data.energy = sun_energy
    sun_data.color = (1.0, 0.88, 0.72)
    sun_data.angle = math.radians(2.5)                # soft-edged shadows
    sun = bpy.data.objects.new("Sun", sun_data)
    # A sun lamp shines along its -z: tilt it down from the zenith by 90 - elevation, then turn it so the
    # light travels away from the azimuth.
    sun.rotation_euler = (math.radians(90.0 - SUN_ELEVATION), 0, math.radians(SUN_AZIMUTH + 90.0))
    scene.collection.objects.link(sun)
    return sky
