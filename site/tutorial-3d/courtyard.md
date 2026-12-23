# The courtyard

A DS has one 3D engine. It draws its picture into background layer 0 of the main 2D engine, so on
the DS, 3D is one layer among the 2D ones, on one screen. Before the courtyard can show, the project
has to say so, and give the 3D engine video memory for its textures.

## The project's VRAM recipe and screen plan

The DS's video memory comes in nine banks, and a *VRAM recipe* says which bank does what (the
course's [chapter on video memory](../onboarding/vram.md) explains the banks). The courtyard's
texture and the sky's are 96 KB each, stored as Compressed4x4, a texture format with many colours
at about 3 bits a texel. The recipe called `3D` gives textures 128 KB, which can't hold both.
`3DBigTextures` gives them 256 KB.

Open Project > Project settings, go to the Screen plan tab, and pick `3DBigTextures` as the VRAM
recipe. Below it is the *screen plan*, what each of the four background layers does. Set BG0 to 3D,
which is where the 3D picture goes, and BG2 and BG3 to Off. The top screen shows only 3D, and a
layer that is off takes no memory. The settings are saved in `project.json`.

## A scene for the top screen

Make a new scene with Ctrl+N and click 3D scene for its root, a {doc}`Node3D <../reference/node3d>`.
Rename it `Courtyard`. A 3D scene works in metres, with y up and the camera looking down -z, as in
Godot.

Falling Catch's scene covered both screens. This game has a separate scene on each screen, so the
courtyard takes only the top one. Click the scene button in the canvas toolbar (it says Both
screens) and choose Top screen.

## The level, the sky and the light

Drag `courtyard.glb` from the FileSystem panel onto `Courtyard` in the Scene panel. The editor adds the
model as an instance, a node that brings the model's meshes with it. Rename it `Level`. Drag
`cards.glb` onto `Courtyard` too, for the grass tufts and the vines on the walls.

The courtyard's light was worked out in Blender and stored in its texture, shadows and the well's
glow included, so the DS draws it unlit. That's why it looks lit without a light in the scene. A
moving thing such as the lamplighter can't be baked, so the scene needs a light for it. Add a
{doc}`DirectionalLight3D <../reference/directionallight3d>` called `Moon`, with the `rotation` (-42,
-145, 0) and the `lightColor` #a8b8ff. That is where the moon was in the bake, so the lamplighter is
lit from the same side as the walls.

The sky is a dome round the camera that never comes nearer. Add a {doc}`Sky3D <../reference/sky3d>`
called `Sky`, and drag `sky_mystic.glb` onto it. A Sky3D draws its children behind every other 3D
thing, with its origin wherever the camera is, so the dome never comes nearer as the camera moves.

A {doc}`ScreenEnvironment <../reference/screenenvironment>` sets what is around the whole scene. Add
one with these properties:

| Property | Value | What it does |
|---|---|---|
| `ambientLightColor` | #6a5aa0 | the violet shade on the sides the moon doesn't reach |
| `clearColor` | #3a2a68 | the colour behind everything |
| `antialiasing` | on | smooths the edges of polygons |
| `fogEnabled` | on | fades what is far into the fog colour |
| `fogLightColor` | #3a2a68 | the fog's colour, the same as the clear colour |
| `fogDepthBegin`, `fogDepthEnd` | 6, 30 | where the fog starts and where it is complete, in metres |

Last, add a {doc}`Particles3D <../reference/particles3d>` called `Motes` at (0, 1.2, 0), with the
`effect` `motes_mystic`, for specks of light drifting over the courtyard.

## The materials

A model brings its own materials, and a file in `materials/` replaces one of them by name. The
starter has three folders, one per model. `materials/sky_mystic/Sky.material.json` replaces the
material `Sky` of the model `sky_mystic`:

```json
{ "albedoTexture": "sky_mystic/sky_mystic_panorama", "shadingMode": "Unshaded", "fog": false }
```

The sky is drawn unshaded, because its picture already has its light, and outside the fog, which
would otherwise cover the whole dome. `materials/lantern/Glow.material.json` gives the lantern's
panes an `emission`, a colour that light can't dim, so they glow in the shade. The lamplighter's
material comes up in the next chapter, with its shadow.

## A camera to look

Nothing shows until a camera does. Add a {doc}`Camera3D <../reference/camera3d>` with the
`position` (0, 2, 6.5), the `rotation` (-20, 0, 0) and `current` on. Set its `zFar` to 30, as far
as the fog goes, because the 3D engine stops drawing past it.

Press F5, call the scene `play` and use it as the start scene. The courtyard appears on the top
screen with the sky round it, and the bottom screen stays empty for now. Press F4 to open the
resource monitor. The courtyard takes about 730 of the 2048 polygons the DS draws in a frame, and
the sky 128. The courtyard's guide, [3D art that looks good on a DS](../guides/baked-3d-art.md),
explains where those numbers come from.
