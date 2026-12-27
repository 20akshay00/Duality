# The courtyard

Before anyone can walk round the courtyard, it has to appear on the screen. The DS has one 3D engine, and it needs
two things from us: a place among the screen's layers for its picture, and memory for the textures.

## The project's VRAM recipe and screen plan

Textures live in the DS's video memory, 656 KB in nine banks that 2D and 3D have to share. A **VRAM recipe** says
what each bank is for (the course's [chapter on video memory](../onboarding/vram.md) has the whole story). The
courtyard's texture and the sky's take 96 KB each. The recipe called `3D` gives textures 128 KB, too little for
both, so we'll use `3DBigTextures`, which gives them 256 KB.

A screen shows up to four background layers, BG0 to BG3, and the **screen plan** says what each one holds. The 3D
picture always goes in BG0.

1. Open Project > Project settings and go to the Screen plan tab.
2. Choose `3DBigTextures` as the VRAM recipe.
3. In the plan below it, set BG0 to 3D, and BG2 and BG3 to Off. The top screen shows only 3D, and a layer that is
   off takes no memory.

The settings are saved in `project.json`.

## A scene for the top screen

Falling Catch had one scene over both screens. This game has a scene for each, so the courtyard takes only the top
one:

1. Make a new scene with Ctrl+N and click 3D scene. The root is a {doc}`Node3D <../reference/node3d>`, a node with
   a place in 3D. Rename it `Courtyard`.
2. In the canvas toolbar, click the button that says Both screens and choose Top screen.

Positions in a 3D scene are in metres. x goes right, y goes up, and a camera that isn't turned looks along -z, so
things with a smaller z are further away.

## The level, the sky and the light

Start with the level:

1. Drag `courtyard.glb` from the FileSystem panel onto `Courtyard` in the Scene panel. The editor adds the model as
   an instance. Rename it `Level`.
2. Drag `cards.glb` onto `Courtyard` too, for the grass tufts and the vines on the walls.

The courtyard's light was worked out beforehand in Blender and stored in its texture, with the shadows and the
well's glow. That's called **baking**, and it's why the level looks lit in a scene with no light. The lamplighter
moves, so its light can't be baked, and it needs a real one:

3. Add a {doc}`DirectionalLight3D <../reference/directionallight3d>` called `Moon`, with the `rotation`
   (-42, -145, 0) and the `lightColor` `#a8b8ff`. That's where the moon was in the bake, so the lamplighter will be
   lit from the same side as the walls.

Then the sky:

4. Add a {doc}`Sky3D <../reference/sky3d>` called `Sky`, and drag `sky_mystic.glb` onto it.

The sky model is a dome. A Sky3D keeps its children centred on the camera and draws them behind everything else,
so however far the player walks, the sky never comes nearer.

The fog and the shade belong to the whole scene, and a
{doc}`ScreenEnvironment <../reference/screenenvironment>` sets them:

5. Add a ScreenEnvironment with these properties:

| Property | Value | What it does |
|---|---|---|
| `ambientLightColor` | `#6a5aa0` | the violet shade on the sides the moon doesn't reach |
| `clearColor` | `#3a2a68` | the colour behind everything |
| `antialiasing` | on | smooths the edges of polygons |
| `fogEnabled` | on | fades what is far into the fog colour |
| `fogLightColor` | `#3a2a68` | the fog's colour, the same as the clear colour |
| `fogDepthBegin`, `fogDepthEnd` | 6, 30 | where the fog starts and where it is complete, in metres |

6. For specks of light drifting over the courtyard, add a {doc}`Particles3D <../reference/particles3d>` called
   `Motes` at (0, 1.2, 0), with the `effect` `motes_mystic`.

## The materials

A **material** says how a surface is drawn: its texture, its colour, and how light and fog affect it. Models bring
their own, and a file in `materials/` can replace one by name. The starter has three such files, so there's nothing
to do here, but look at the sky's:

```{code-block} json
:caption: materials/sky_mystic/Sky.material.json

{ "albedoTexture": "sky_mystic/sky_mystic_panorama", "shadingMode": "Unshaded", "fog": false }
```

It replaces the material `Sky` of the model `sky_mystic`. The sky's picture already has its light, so it's drawn
unshaded. It's also left out of the fog, which would otherwise cover the whole dome. The lantern's file,
`materials/lantern/Glow.material.json`, gives the panes an `emission`, a colour that shows even in the dark. The
third is the lamplighter's, and the next chapter comes back to it.

## A camera to look

Nothing shows until there's a camera. Add a {doc}`Camera3D <../reference/camera3d>` with these properties:

| Property | Value | What it does |
|---|---|---|
| `position` | (0, 2, 6.5) | above and in front of the courtyard |
| `rotation` | (-20, 0, 0) | tilts it down a little |
| `fov` | 55 | how wide it sees, in degrees from the bottom of the picture to the top |
| `zNear`, `zFar` | 0.25, 30 | nothing nearer or further than this is drawn, in metres; the fog hides everything at 30 |
| `current` | on | this is the camera the screen shows |

Press F5, call the scene `play`, and press Use play. The courtyard appears on the top screen with the sky round it,
and the bottom screen stays empty for now.

![The top screen: the empty courtyard with its well, under a violet sky](images/courtyard.png){.ds-screens}

Press F4 in the game to open the resource monitor. The DS can draw 2048 polygons in a frame. The courtyard takes
about 730 of them and the sky 128, which leaves room for a lamplighter.
