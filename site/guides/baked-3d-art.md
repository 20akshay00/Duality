# 3D art that looks good on a DS

A level lit by the DS alone looks flat. The 3D hardware has four lights, and each shines from one direction on
everything alike. A lamp can't brighten the wall beside it, the sun casts no shadows, and no light bounces from
a green lawn onto a white column.

All of that can be worked out beforehand on a PC and stored in the level's texture, which is called **baking**.
Blender's renderer, Cycles, finds the light that reaches every texel (a pixel of a texture), multiplies it by the
surface's colour, and writes down the result. The DS then draws the texture with no lighting at all, and the level
looks as good as its texture memory allows.

![Left, Cycles' picture from the game's starting view; right, the game's top screen as it starts, on the PC host](media/clearing-cycles-and-game.png)

Baked light doesn't move, so it suits what stands still. The wizard walking through the clearing is lit by the
DS, with a {doc}`DirectionalLight3D <../reference/directionallight3d>`, and casts its shadow with a
{doc}`ShadowVolume3D <../reference/shadowvolume3d>`. A light that changes, such as a spell lighting a dark room,
needs a second bake of the room swapped in. The bake also leaves out glossy reflections, because they depend on
where the eye is. What's left looks the same from every direction, so the camera can go anywhere.

We'll follow `examples/hedge_wizard`, a cartoony clearing on a floating island. Its art is made by Python scripts that
Blender runs without a window, and you need to know your way around Blender a little. If you'd rather build a
level by hand, the bake settings below work the same from Blender's menus. A second example,
`examples/hilltop`, is a realistic ruin made the same way. The timings come from melonDS, a DS emulator.

## The budget for one area

The DS draws at most 2048 polygons and 6144 vertices a frame, and its textures share the video memory with 2D
([chapter 8 of the course](../onboarding/3d.md) explains both). The wizard's `play` scene spends them like this:

| Per frame | Polygons | Texture memory |
|---|---|---|
| The clearing | 824 | 96 KB, Compressed4x4 |
| Grass tufts and vines | 73 | 4 KB, Palette16 |
| The sky dome | 128 | 96 KB, Compressed4x4 |
| The wizard | 160 | 16 KB, Palette256 |
| The brambles | 6 | 2 KB |

That leaves about 850 polygons for spell effects and anything else. Plan on 1000 to 1500 polygons for a
level. A glTF export turns every quad into two triangles, and the converter joins pairs back into quads
where it can, so the clearing's 998 triangles cost 824 polygons. The build prints each model's count.

Compressed4x4 is the texture format for baked art. It stores about 3 bits a texel and still allows many colours
in each 4 by 4 block, so a 512 by 512 texture takes 96 KB (64 KB of texels and 32 KB of block indices). The
hardware is particular about where it lives. Texture memory comes in up to four slots of 128 KB, and the
project's [VRAM recipe](../onboarding/vram.md#recipes) decides how many there are. The texels must sit in slot 0
or 2, and the indices in slot 1. The wizard uses `"3DBigTextures"`, which gives slots 0 and 1, 256 KB in all.
Slot 0 then holds exactly two 512 by 512 Compressed4x4 textures (the clearing and the sky), and everything in
another format shares the 64 KB left in slot 1. The build adds this up for every scene. A texture that doesn't
fit stops it with "3D texture memory full" and a list of what took the room.

## A level from a script

The clearing comes from `models/clearing_blender.py`. To run it, open a terminal in the `models/` folder:

```{code-block} text
:caption: in examples/hedge_wizard/models

"C:/Program Files/Blender Foundation/Blender 4.4/blender.exe" --background --factory-startup \
    --python clearing_blender.py -- clearing.glb
```

The bake takes about 15 seconds. The script prints its counts as `clearing: ...` lines and stops if the
level breaks a budget. Commit the script, the `.glb` it writes and its reference pictures, so building
the game never needs Blender and every change to the level is a reviewable change to numbers.

To make a new level, copy `clearing_blender.py` and change its layout. The pieces come from a kit of
modules beside it, listed in `examples/hedge_wizard/AGENTS.md`: `level_shapes.py` has columns, steps,
boulders, leaf clumps and the jagged grass lip round an outline; `level_bake.py` joins, unwraps, bakes
and exports, in that order. A piece a second level could use goes into the kit.

A few habits keep the polygon count down and the level good to look at:

- Bevel blocks and push them about with noise (`roughen`). Edges then catch the light and nothing is a
  perfect box. A bevel with one segment costs about 44 triangles a block and looks almost as good once
  baked as two segments at 100.
- Delete faces nobody sees, such as the bottoms of blocks lying on the ground.
- Join the level into one object with one material and one texture. Separate objects pay off only for
  culling in a larger level.
- Leaves seen from both sides need a second copy facing the other way. A single-sided leaf vanishes
  when it points at the camera.
- Set `use_backface_culling = True` on solid models, or the export is double-sided and the DS draws
  their back faces too.

The texture is unwrapped with Blender's smart UV project (60 degrees) and an island margin of 0.02. At
512 texels that keeps islands at least 8 texels apart, so no 4 by 4 Compressed4x4 block spans two of
them and bleeds one surface's colour into another. Then `share_texture` gives the texels to what the
camera sees most. It scales each face's islands by a weight before packing them again (walked-on grass
1, cliffs 0.6, leaves 0.35, the island's underside 0.2).

The level's import settings sit beside it in `models/clearing.import.json`:

```{code-block} json
:caption: examples/hedge_wizard/models/clearing.import.json

{ "maxTextureSize": 512, "format3d": "Compressed4x4" }
```

Without them the converter halves the texture to its default of 256 and picks a format itself. A small
texture in the same model that mustn't be Compressed4x4 gets its own entry, by its image's name in
Blender: `"textures": { "tuft": { "format3d": "Palette16", "maxTextureSize": 64 } }`. In a scene the
model is used by its file name, as an instance: `{ "name": "Clearing", "instance": "clearing" }`. Name
the scene and the model differently, since a scene called `clearing` instancing the model `clearing` is
an error.

## Baking the light

`level_bake.py` bakes type `COMBINED` with direct and indirect diffuse light, and with glossy,
transmission and emission off. The margin is 8 texels, and 256 samples is plenty. The material the
model exports for the game is the baked image wired straight into the material output. Blender's glTF
exporter writes that as `KHR_materials_unlit`, which the converter reads as Unshaded.

Set the view transform to Standard. A bake writes its values as they are, and nothing past 1.0 survives
in the PNG, so a bright colour under a strong sun clips to white. The wizard's rule is that the
strongest channel of any colour stays at 0.5 or below, with the sun at energy 2.4. Hilltop keeps
its stone at 0.3 to 0.5 under a sun of 2.6.

The sun and the shade live in one file, `models/lighting.py`, which every bake and the sky's panorama
share, so they all agree on where the sun is. The scene's DirectionalLight3D must match it as well, or
the wizard is lit from a different side than the ground it stands on. The clearing's sun sits at
azimuth 125 and elevation 42, and the scene's light has `"rotation": [-42, -145, 0]`.

For the cartoony look, `lighting.add_bake_light` uses a warm sun (colour 1.0, 0.80, 0.55) and an even
teal world colour for the shade, so shadows are a chosen colour instead of a realistic pale blue. Most
of the detail costs no polygons, because it's in the materials and goes into the bake:

- Big flat patches of colour come from colour ramps set to Constant over large-scale noise (scale 0.3
  to 1.5). Fine noise reads as grain at the DS's size.
- Faces whose normal points up (z over 0.75) take the grass colours, so one material gives
  grass-capped columns and boulders.
- Glows are emission. The crystals in the night mood light the ground round them in the bake, and thin
  Voronoi edges glow as runes in the rock. Those lines must be 1 or 2 texels wide, or they read as a web
  of cracks.

![The clearing's baked texture](media/clearing-baked.png)

A second mood comes from the same script with another word after the file name:
`clearing_blender.py -- clearing_mystic.glb mystic` bakes the night version for the `mystic` scene. A
mood is an entry in `style_materials.py`'s `PALETTES` and its light in `lighting.py`.

## Collision

Never collide with the drawn mesh. The engine takes at most 48 collision triangles near one body and
stops the game past that ("more than 48 triangles near one body"), and a bevelled level passes it
within a step. `level_bake.py`'s `collision_object` builds a separate plain mesh from boxes and ramps
and exports it as `clearing-colonly`. The `-colonly` ending makes it collision only, never drawn
(`-col` would draw it too).

Leave out faces nothing touches, and make a flight of steps one ramp of 4 triangles. A body climbs
slopes up to 45 degrees, and the walk up a ramp is smoother than up the steps' edges. The converter
files triangles in columns on the ground plane, and a body gets every triangle in the columns it
touches at any height, so stacked geometry adds up. `check_collision` sweeps the level and stops the
script past 48; Hilltop's ruin peaks at 45.

Don't fence the island's rim with an invisible wall. The camera's
{doc}`SpringArm3D <../reference/springarm3d>` hits it near the edge and pulls the camera in. Let the
player fall off and put it back.

## A character

`models/wizard_blender.py` makes the wizard: 250 triangles, ten bones and one 128 by 128 texture. Every
part follows one bone with weight 1, because that's how the DS draws a skinned mesh. Build each part as
a ring of 4 to 8 faces, give it its bone, and let smooth shading hide the facets. A held prop gets a bone
of its own (the staff is a child of the hand's arm), or raising the hand swings the staff's top
backwards.

The light moves with a character, so its bake holds only its colour and the shade a sky gives: a white
world of strength 1, no sun, bake type `DIFFUSE`. The model exports a lit material, and the scene's
DirectionalLight3D lights it, so it walks into the level's shade. Its texture stays out of
Compressed4x4, since slot 0 is full. A 128 by 128 Palette256 texture takes 16 KB in slot 1, and the
character's import settings have no `format3d`.

Small details have to read at DS size. The face is two dark eye texels and a blush in the skin's
material, and the stars on the robe are dots in the cloth's material. Before building the game, look at
the contact sheet the script renders of every action's key poses. A rotation the wrong way shows at
once there.

![The wizard's poses, rendered by its script](media/wizard-poses.png)

In the scene a ShadowVolume3D under the wizard casts its shadow. The wizard's material has the
shadow's polygon ID (`materials/wizard/Wizard.material.json`), so the shadow doesn't darken the wizard
as well. The walk plays at the speed the wizard moves, with
{doc}`AnimationPlayer <../reference/animationplayer>`'s `speedScale` set to that speed divided by the
distance one cycle covers, so the feet don't slide.

## Grass cards

A tuft is two crossed vertical cards showing a 64 by 64 picture with see-through texels, drawn by
`level_cards.py`. The converter stores it as Palette16 with colour 0 transparent, 4 KB. The cards'
light is baked into their vertex colours, and the DS multiplies the picture by them. Scale that light so
full sun stays under 1, and draw the picture brighter to make up for it.

Two things bake black. A card's corner vertex sits where the picture is see-through, and Cycles finds
nothing there to light, so `bake_card_light` swaps in a plain material for that bake. A corner below the
uneven ground bakes black too, so each bottom corner is placed 1 cm above the ground under it. During
the level's main bake the cards keep their cut-out material, so their shadows fall into the grass with
the right shape.

## The sky

The sky is a dome of 128 polygons around the camera. A 2D background layer can't hold it. A full turn
of the camera spans about 1440 pixels of sky, and clouds and hills have no repeats to share the 8 by 8
tiles an image layer is made of. The dome goes under a {doc}`Sky3D <../reference/sky3d>` node, which
follows the camera's position but never its turn, and draws it behind everything else, so it needn't
fit inside the camera's far plane.

![The sky's panorama](media/sky-panorama.png)

`models/sky_blender.py` renders the panorama from where the player stands, at the texture's own size of
1024 by 256. A render at another size is rounded to powers of two by the converter, and the first try
at 2048 by 740 came out 192 KB. Everything in the panorama has to be far away, because the dome moves
with the camera and anything near would slide. So the land falls away from the island's edge. Two
details fix visible faults. The dome's texture coordinates stay half a texel inside the image, because a
coordinate of exactly 0 or 1 on a repeating texture reads the opposite edge and showed blue sky below
the land. A cone closes the dome underneath, or a camera tilted down sees the clear colour through the
hole.

The scene's {doc}`ScreenEnvironment <../reference/screenenvironment>` fogs the level's far side from 7
to 34 m, in the sky's horizon colour. The sky's material sets `"fog": false`, or the dome is fogged at
full strength.

## Checking it

Each script saves Cycles' picture from the game's starting view at the DS's 256 by 192, such as
`clearing_cycles.png`. Look at it before building, and compare it with the game's own picture.
`build pc` and a replay save the game's screens with no window:

```{code-block} text
:caption: in examples/hedge_wizard

build pc
build\pc\hedge_wizard.exe --mute --input replays\walk_to_the_tier.txt --frames 120 --capture 2,60 shots
```

The PC host draws what the DS would, but it doesn't measure the DS's time. For that,
`build REPLAY=replays/burn_and_keep_casting.txt` makes a ROM that plays the replay and shows the worst
second's frame times at the end. In melonDS the wizard's worst second has no dropped frames, its
slowest frame taking 12.7 ms. Effects cost more than the level. The spell's fire and the brambles'
flare burning together dropped 19 frames in a second until the flare's rates were halved, about 2 ms
saved.

Some things haven't been measured yet. Whether Compressed4x4's 4 by 4 blocks show on a real DS, and how
the scene runs on a DSi, are still open; the numbers above are melonDS's.

## Try it

Open `examples/hedge_wizard`, run `build`, then `run` to play it in melonDS. Walk to the thicket at the foot of the
steps, burn it with A, and climb onto the tier (B jumps, L and R turn the camera). Then change a number in
`models/style_materials.py`, such as a grass colour, run the clearing's script again and rebuild. The {doc}`3D
rendering internals <../internals/rendering-3d>` explain what the engine does with the model once it's built.
