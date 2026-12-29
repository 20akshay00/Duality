# Baked 3D art for DS games

How to make 3D levels for a Duality game with Blender scripts and light baked by Cycles, Blender's path
tracer, and what that costs on the DS. Everything here was found while building `examples/hilltop`
(3D-20, December 2026). Its scripts are the working reference: `models/ruin_blender.py` (a level piece),
`models/sky_blender.py` (a sky dome), `models/lighting.py` (the light both share).

Seen so far on the PC host only. The DS's frame time, the look of Compressed4x4 on hardware and the DSi
are still to be checked (see the end).

## The approach

The DS lights a vertex only from up to four directional lights. It has no lamps that light what is near
them, no shadows from the sun and no light bounced between surfaces. A baked level gets all of these from
Cycles instead. The script renders, for every texel of a texture, the light arriving at that spot times
the surface's colour, and the DS draws the texture unlit. The look is then limited by texture memory,
not by the DS's lighting.

Baked light doesn't move. A character or a moving platform is lit by the scene's directional lights
and casts its shadow with a `ShadowVolume3D` (3D-18). A light that changes, such as a spell lighting a
dark room, needs a second bake of the room swapped in.

The camera can go anywhere. The bake leaves out glossy reflections, because they depend on where the eye
is; everything left looks the same from every direction.

## Budgets

| | DS limit | The look test |
|---|---|---|
| Polygons a frame | 2048 | ruin 1326, sky dome 128, tufts 144: 1598 |
| Vertices a frame | 6144 | 3428 |
| Texture memory, recipe `3D` | 128 KB, no Compressed4x4 | |
| Texture memory, recipe `3DBigTextures` | 256 KB | 196 KB |
| Texture memory, recipe `3DAllVram` | 512 KB | |

A game also needs polygons for its character, enemies and effects: plan about 1300-1500 for the level
and 300-400 for spell effects (3D-21). A glTF export turns every quad into two triangles, and the DS
counts each as a polygon.

Compressed4x4 is the best format for baked textures: about 3 bits a texel with many colours per 4x4
block. A 512 x 512 texture takes 96 KB (64 KB of texels and 32 KB of block indices). Its texels must sit
in texture slot 0 or 2 and its indices in slot 1. With `3DBigTextures` (slots 0 and 1) that allows
128 KB of Compressed4x4 texels in all: the look test's two 96 KB textures fill slot 0 exactly. Other
formats go in the 64 KB left in slot 1. A texture that doesn't fit stops the game when the scene loads
("3D texture memory full"); the build doesn't check yet.

## Making the models

- Write every model as a Blender script run headless, so a model is reproducible and reviewable:
  `blender --background --factory-startup --python X.py -- out.glb`. Commit the script, the `.glb` and
  the reference pictures, so building the game never needs Blender. Blender 4.4 is at
  `C:\Program Files\Blender Foundation\Blender 4.4`.
- Blocks read as stone when they are bevelled and pushed about by noise (`roughen` in
  `ruin_blender.py`): edges catch the light and nothing is a perfect box. A bevel with one segment costs
  about 44 triangles a block, two segments about 100. One segment looks almost as good once baked.
- Delete faces nobody sees, such as the bottoms of blocks lying on the ground (`drop_hidden_bottom`).
- Join a level piece into one object with one material and one texture. Separate objects are only worth
  it for culling in a larger level.
- Shade flat. Smooth normals don't matter for an unlit model, and flat shading avoids surprises.
- Unwrap with smart UV project (60 degrees) and an island margin of 0.02 at 512 texels. That keeps
  islands at least 8 texels apart, so no 4x4 Compressed4x4 block spans two of them. Lightmap pack, which
  gives every face its own island, makes far more seams.
- Detail that costs no polygons goes into the bake through the materials: noise for colour, Voronoi
  cracks, bump maps, moss by height and by faces that look up, a path drawn with maths on the object's
  coordinates, pebbles from a Voronoi pattern. Object coordinates of a joined object are world
  coordinates when every part was built in place.
- Keep the bake materials rough with no specular (`Roughness` 1, `Specular IOR Level` 0).
- The model's material for the game is an image texture wired straight into the material output.
  Blender's glTF exporter then writes `KHR_materials_unlit`, which the converter reads as Unshaded. A
  texture times a vertex colour (a Mix node set to Multiply with a Color Attribute) exports as unlit too,
  with `export_vertex_color="MATERIAL"`.
- Set `use_backface_culling = True` on solid models, or the export is double-sided and the DS draws back
  faces too. Leave it off for cards seen from both sides.
- Name the scene and the model differently: a scene called `ruin` instancing the model `ruin` is an
  error.
- Import settings, `models/NAME.import.json`: `maxTextureSize` (512 or 1024 for baked textures; the
  default 256 halves them) and `format3d` (`"Compressed4x4"`), which apply to every texture of the
  model. A small texture that must not be Compressed4x4 gets its own under `"textures"`, by its image's
  name in Blender: `"textures": { "tuft": { "format3d": "Palette16", "maxTextureSize": 64 } }`.

## Baking the light

- Bake type `COMBINED` with direct and indirect diffuse light, glossy, transmission and emission off,
  margin 8 texels. 256 samples on the CPU take about 30 seconds for a 512 x 512 texture.
- Set the view transform to Standard. A bake writes its values as they are; nothing past 1.0 survives
  in the PNG. Keep albedos around 0.3-0.5 and the sun at about 2.6, or lit faces clip to white.
- Put the sun and the sky in one shared file (`lighting.py`), so every bake and the sky panorama agree on
  where the sun is.
- Blender's Nishita sky places its sun by `sun_rotation`, measured on 4.4: rotation 0 puts the sun at
  +y, 90 degrees at +x. For a sun at azimuth `a` (from +x towards +y), set `sun_rotation = 90 - a`. The
  sun lamp then needs rotation `(90 - elevation, 0, a + 90)` in degrees.
- Leave Nishita's sun disc off when a sun lamp lights the scene: the disc is a light source too, and
  together they light everything twice.
- Nishita's dust density sets the glow round the sun. At Blender's default of 1.0 the glow clips to a
  large white patch; 0.3 keeps it smaller.
- Save a Cycles render from the game's starting view beside the model (`ruin_cycles.png`), to compare
  with the DS's picture by eye.

## Collision

- Never use the drawn mesh for collision. The engine takes at most 48 collision triangles near one
  body and stops the game past that ("more than 48 triangles near one body"). The look test's bevelled
  ruin passed it within one step.
- Build a separate plain mesh beside the drawn one and export it as "NAME-colonly" (collision only,
  never drawn; "-col" would draw it too). In `ruin_blender.py`: a box per block without bevels, one box
  per column, the same ground grid, nothing for parts out of reach. 260 triangles against 1324 drawn.
- Leave out faces nothing touches: bottoms of boxes on the ground, ground squares under a solid block.
- Make a flight of steps one ramp (4 triangles). A body climbs slopes up to 45 degrees, and the walk up
  is smooth.
- The converter files triangles in columns on the ground plane, 0.5 to 8 m wide by its own choice (the
  build prints it: the look test got 1.0 m). A body gets every triangle in the columns it touches, at
  any height, so stacked geometry adds up. `most_triangles_near_a_body` in `ruin_blender.py` sweeps the
  level at 0.5 and 1.0 m columns and stops the script past 48; the look test peaks at 45.

## Characters

`examples/hilltop/models/wizard_blender.py` makes the player: 248 triangles, ten bones, four actions,
one 128 x 128 texture.

- Every part follows one bone with weight 1, as the DS draws a skinned mesh (examples/features_3d's
  `walker_blender.py` set the pattern). Build each part as a few-sided ring of faces (4 to 8 sides) and
  give it its bone; smooth shading hides the facets.
- Light moves with a character, so bake only its colour and the shade a sky gives (ambient occlusion):
  a white world of strength 1, no sun, bake type `DIFFUSE` with direct, indirect and colour. Export a
  lit material (Principled with the texture as base colour) and light it in the scene with a
  `DirectionalLight3D` from the baked sun's direction, so it walks into the level's shade.
- Keep its texture out of Compressed4x4: slot 0 is full with the level's textures, and a 128 x 128
  Palette256 (16 KB) goes in slot 1. A character has no `format3d` in its import settings.
- Small things that read at DS size: the face as two dark eye texels and a blush in the skin's material,
  stars and trim as bands and dots in the cloth's material. Hands as 4-sided points (4 triangles each).
- Give a held prop its own bone (the staff, child of the hand's arm). Bound to the arm, it can't point
  forwards while the hand does: raising the hand forwards swings the top of a staff held in it backwards.
- For bones that point straight up or down with no roll, every pose rotation's x axis is Blender's +x:
  turn(a) about x swings a hanging bone backwards for a > 0 and tips an upward bone forwards; z swings
  a hanging arm sideways; y twists along the bone. `wizard_blender.py` prints the axes to confirm.
- Render a contact sheet of every action's key poses (`wizard_poses.png`, side on, Workbench) and look
  at it before building the game: wrong-way rotations show at once. Switch the armature's NLA tracks off
  while rendering it (`animation_data.use_nla = False`), or they override the poses set by the script.
- What makes a walk read as alive: a bounce twice a step, hips swaying towards the standing leg and
  twisting with the stride, the body twisting against them, the knee bending as the leg swings through,
  and loose parts (hat, robe) swinging a moment behind. In the game, ease the speed (a quarter of the way
  to the wanted speed each frame) and turn towards the walking direction a few degrees a frame; instant
  speed and facing look stiff whatever the animation.
- A cast reads better with a wind-up played once (the staff swung up, then thrust) before the held
  loop, and the effect starting at the thrust.
- What makes a character feel polished, beyond its animation: a shadow under it (a `ShadowVolume3D`,
  with the character's material on the shadow's polygon ID so it isn't darkened itself), the DS's edge
  antialiasing on, a calm camera, dust and a squash on landing, forgiving jumps, footsteps and other
  sounds. The look test's `play` scene has each.
- The camera: with controls relative to the camera, a camera that turns on its own (swinging in behind
  the player) keeps changing what "left" means, and the two chase each other in circles. Aiming ahead by
  the player's movement from frame to frame turns collision noise into jitter. What worked: follow across
  the ground at about 0.15 of the gap a frame, up and down at 0.05 (jumps don't bob the picture), turn
  only on L / R with the turning speed eased.
- Footsteps belong to the animation, not to distance walked: play the walk at the speed the character
  moves (`AnimationPlayer::speedScale` = speed / the distance one cycle covers), so the feet don't slide,
  and play a step as each foot comes down in the cycle.
- Sounds can be made by a script too (`examples/hilltop/sounds/make_sounds.py`: filtered noise, slides,
  crackles; mono 22,050 Hz WAV), so a game needs no third-party audio for its effects.
- Budget: about 250 triangles for the player beside a 1300-triangle level leaves about 300 for
  particles and anything else before the DS's 2048.

## Cut-out cards (grass tufts)

- A tuft is two crossed vertical cards showing a small picture with see-through texels (64 x 64,
  drawn by the script). The converter picks Palette16 with colour 0 transparent: 4 KB.
- Bake a card's light into its vertex colours (`target="VERTEX_COLORS"`, type `DIFFUSE` with the
  colour pass off, so the colours hold light only); the DS multiplies the picture by them. Scale the
  light so full sun stays under 1 (`TUFT_LIGHT` 0.55) and draw the picture bright to make up for it.
- For that bake, give the cards a plain material without the cut-out. A vertex sits at a card's corner,
  where the picture is see-through, and Cycles finds nothing there to light: every colour came out 0.
- Put each bottom corner 1 cm above the ground under that corner (cast a ray down per corner). A corner
  under the uneven ground also bakes black.
- Keep the cut-out material on the cards during the level's main bake, so their shadows fall into the
  grass texture with the right shape.
- Place cards by casting rays down onto the joined level: skip spots on stones and on the path, and
  thin them with noise so they clump.

## The sky

- Use a dome around the camera, not a 2D background layer. A full turn of a 50-degree camera spans about
  1440 pixels of sky; an image layer holds 1023 distinct 8 x 8 tiles and a bitmap layer 256 x 256
  pixels, and clouds and hills have no repeats to share tiles. The dome is 128 polygons.
- Put the dome under a `Sky3D` node: it follows the camera's position but never its turn, and it is drawn
  behind everything else whatever its size, so it needn't fit inside the camera's far plane.
- Render the panorama with an equirectangular camera from where the player stands, over elevations
  -40 to +90 degrees. Looking along +y with the horizon level (camera rotation 90, 0, 0), the image's
  middle column is +y and x grows towards +x.
- Render it at the texture's own size (1024 x 256), squeezed vertically. The converter rounds each side
  to a power of two, so 2048 x 740 became 1024 x 512 and 192 KB.
- Keep the dome's texture coordinates half a texel inside the image. A coordinate of exactly 0 or 1 on
  a repeating texture reads the opposite edge: the DS showed blue sky below the land.
- Close the dome underneath with a cone to the point straight down, showing the panorama's lowest row,
  or a camera tilted down sees the clear colour through the hole.
- Make the land in the panorama fall away from the level's edge (a hilltop over a valley). Everything in
  the panorama must be far away, because the dome moves with the camera and near things would slide.
- Haze the far land in its material (mix towards a sky colour by the camera's distance). A scattering
  volume in the world is endless and absorbs the sunlight: the first panorama came out nearly black.
- At 1024 texels for 360 degrees the panorama has about 2.8 texels a degree, against the screen's 4
  pixels a degree. Far hills look soft, which suits haze; land just below the ledge looks blocky.

## The cartoony look (examples/hedge_wizard)

The wizard game (3D-20 R1) uses the same pipeline for a vibrant, cartoony look. Its scripts:
`models/clearing_blender.py` (the level, built from a kit of shared modules), `models/wizard_blender.py`
(a big-headed wizard), `models/sky_blender.py`, `models/lighting.py`. The workflow for adding art in this
style, and the kit's functions: examples/hedge_wizard/AGENTS.md.

| Per frame | Polygons | Texture memory |
|---|---|---|
| Clearing (after the converter's quads) | 824 (998 triangles) | 96 KB, Compressed4x4 |
| Tufts and vines (cards) | 73 | 4 KB, Palette16 |
| Sky dome | 128 | 96 KB, Compressed4x4 |
| Wizard | 160 (250 triangles) | 16 KB, Palette256 |
| Brambles | 6 | 2 KB |
| Worst second on the DS (melonDS) | `replays/burn_and_keep_casting.txt`: 0 dropped, slowest 12.7 ms (render 8.4, propagate 2.2, process 1.2), 3D send 3.0 ms, at most 4.1 | |

- **Light:** a warm sun (colour 1.0, 0.80, 0.55; energy 2.4) and an even world colour of cool teal
  (0.38, 0.62, 0.80; strength 0.75) instead of Nishita's sky, so the shade is a chosen colour rather than a
  realistic pale blue (`lighting.add_bake_light`). The panorama keeps Nishita (`add_sun_and_sky`).
- **Colour in flat areas:** colour ramps set to CONSTANT over large-scale noise (scale 0.3-1.5) give the
  big patches of a painted look. Fine noise reads as grain at DS size. Keep the strongest channel at 0.5 or
  less, so the sun doesn't clip it.
- **Grass on top of rock** comes from the material: faces whose normal points up (z over 0.75) take the
  grass colours. One material gives grass-capped columns and boulders.
- **The jagged grass lip** is geometry: a band leaning out 15-18 cm and down 10 cm along the ground's
  outline, with two hanging triangles of grass per edge (`jagged_edge`), and the cliff tucked 8 cm in
  under it. About 4 triangles per edge, plus 4 for the cliff.
- **Big leaves** are diamonds folded along the middle (2 triangles), with a second copy facing the other
  way (BMesh allows one face per set of vertices: the back needs its own vertices). Single-sided leaves
  vanish when they point at the camera.
- **Share the texture by what the camera sees.** After the smart UV projection, scale each face's
  coordinates by a weight (grass 1, cliffs 0.6, the island's underside 0.2, leaves 0.35) and pack the
  islands again: packing keeps the sizes' proportions. Pick the weight by material and height, not by a
  face attribute set on each part: those read back as 0 after joining the parts.
- **The crystal glows** with its own material, no texture, its colour as emission (the converter reads
  glTF's emissive factor), and a small `Particles3D` halo on a `BoneAttachment3D` for the staff's bone.
- **Fog** (the `ScreenEnvironment`'s, 7 to 34 m, the sky's horizon colour) hazes the level's far side.
  The sky's material needs `"fog": false`, or the dome is fogged at full strength.
- **A second mood from the same script** (`clearing_blender.py -- clearing_mystic.glb mystic`, scene
  `mystic`): an otherworldly night. A pale blue moon where the sun was (energy 1.3), deep violet shade
  (strength 0.55), teal grass, and emission doing much of the lighting: crystal clusters (strength 4)
  light the ground round them in the bake, and thin Voronoi edges glow as rune veins in the rock. With
  the bake's emit pass on, the glows also go into the texture at full colour. A Voronoi pattern's lines
  must be 1-2 texels wide (distance 0.006-0.016 at this scale), or they read as a web of cracks. The
  sky: a gradient world with stars (one Voronoi cell in three, about a texel across at 1024 for 360
  degrees), an aurora from noise stretched along the azimuth, and a planet lit by the moon. The crystals
  and floating rocks bring the level to 1019 polygons.
- **Two fires at once cost about 2 ms.** The spell's fire and the brambles' flare together dropped 19 frames
  in a second (render 10.4 ms). Halving the flare's rates (embers 30, glow 10, smoke 5 a second) brought
  render to 8.4 ms and no drops.
- **Emit a spell from the prop.** Put the effect under a `BoneAttachment3D` for the staff's bone and turn
  it so its -z (the way it sprays) runs along the bone's +y (`"rotation": [90, 0, 0]`). Placed on the
  body, the fire came from in front of the wizard, not from the staff.
- **No fence round a floating island.** An invisible collision wall at the rim stopped the camera's
  `SpringArm3D` near the edge, which pulled the camera in (owner). Let the player fall and put it back.
- Script pitfalls: `bpy.ops.mesh.delete_loose()` clears the selection, and a smart UV projection after it
  unwraps nothing (every coordinate 0, a black bake). Select everything again. Adding a BMesh layer
  makes the face objects held before it stale ("BMFace has been removed").

## Still to check on the DS

- The frame time of the look test (Select shows it).
- Whether Compressed4x4's 4 x 4 blocks show on hardware, against `ruin_baked.png`.
- The DSi.
- A build-time check of texture memory per recipe, so "3D texture memory full" is a build error.
