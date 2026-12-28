# 3D rendering

The DS has one 3D engine. Its geometry engine takes commands (matrices, lights, materials, vertices)
through a queue, transforms and lights the vertices, and stores the frame's polygons. Its rendering
engine then draws those polygons line by line, during the next frame, into the main 2D engine's BG0
layer. Duality builds each frame's commands on the CPU into one list, the `GeometryList`, and sends
the whole list by direct memory access (DMA) at the end of the frame. The 3D nodes
work in metres with y up, and all their maths is fixed point (`fx12`, 1/4096 of a metre).

## The command list

`GeometryList` (`platform/three_d/geometry_list.h`) holds one frame's commands packed as the
hardware reads them: up to four command codes in one word, followed by the parameters of each. A
mesh's commands are not copied in. The list records a call to the mesh's packed block in the ROM
data and goes out as segments in order, each sent by its own DMA. The list has its own buffer of
`DL_GEOMETRY_WORDS` (8192 by default) in the `SceneStage`, and frame memory is not used because it
is reset at every pass.

On the DS, `present()` starts the list's DMA just before it waits for the vertical blank (VBlank),
while the CPU has nothing else to do. DMA channel 3 carries both the list and every copy into video
memory (VRAM), so each copy waits for the list first. A send that is still running when VBlank
starts shows its picture a frame late, and `platform::geometrySendTicks()` reports how long the send
took. The PC host reads the same words into its own model of the geometry and rendering engines
(`platform/pc/ds_display/geometry_engine.*`), which follows GBATEK's rules and truncates where the
hardware truncates.

A list ends by swapping the picture buffers, which halts the geometry engine until the next VBlank. After
one late list the next waits behind that swap and is late too, and so is every list after it. When a list
has had time to finish before VBlank for four frames in a row, `present()` leaves one out
(`platform/three_d/late_swap.h`). The last picture stays for one more frame, and the lists after it are on
time. A scene whose frame and list together take longer than a frame keeps the overlap, because without it the
scene would show 30 pictures a second. With dual-screen 3D or SubViewports no list is left out, since their
pictures come in turn.

## What the renderer sends

`SceneStage::render()` runs the 3D renderer (`nodes/servers/renderer_3d.h`) on the main engine's
tree, after `process()` and propagation. Raw commands a game added through `tree()->geometry()` go
first, then the renderer's, then sprites drawn as quads. When the tree has a current `Camera3D`, the
renderer adds:

1. the viewport and the camera's projection;
2. the first four visible `DirectionalLight3D`s, turned into the camera's view on the CPU (a fifth
   is left out without a warning);
3. the sky, then solid meshes, opaque sprites and cutout particles, then shadow volumes, then
   see-through meshes, sprites and particles, farthest first;
4. for each mesh, its material's registers, its transform relative to the camera, its scale in a
   separate scale command (so normals keep length 1), and a call to the mesh's commands;
5. the screen's 3D registers from its `ScreenEnvironment`: clear colour, fog, edge colours,
   antialiasing, alpha test, and the toon table.

Meshes outside the camera's view are culled with box tests on the geometry engine
(`platform::runGeometryTests`), the renderer's one hardware call. The hardware drops polygons past
2048 and vertices past 6144 a frame. The build adds up each scene's polygons and vertices and warns
at 90 % of either limit.

**Work kept between frames.** A mesh's rotation and scale, split out of its global basis with three
square roots and nine divisions, are kept on the node (`RotationScaleCache`) and split again only when
its `transformStamp()` changes; the camera-relative product is made every frame. The fog table, about
100 64-bit divisions, is remembered for its last two inputs (`fog_table::fogForCached`). Every command
goes through `GeometryList::add` in ITCM, and particles write each quad's nine commands with one
`colouredQuad` call. `renderer_3d.cpp` and the particle code compile as ARM for their 64-bit products.
In the wizard's casting replay these took the worst second's render step from 8.6 to 4.8 ms (melonDS).

**Camera-relative transforms.** The renderer subtracts the camera's global position from each node's
global position first, which is exact in fixed point, and then applies the camera's inverse
rotation. Every value the hardware sees is then the size of the distance from the camera, however
far the scene is from the world origin.

## Materials and textures

A `StandardMaterial3D` maps onto the hardware's lighting in one of three ways:

- **Lambert**: the albedo is the diffuse colour. The hardware multiplies its ambient term by each
  light's colour, so the environment's ambient light is folded into the emission on the CPU instead.
- **Unshaded**: no lights. The albedo is sent as the vertex colour.
- **Toon** and **Highlight**: the light level picks an entry of the screen's toon table, which
  replaces or is added to the colour. A screen has one table, so Toon and Highlight materials on the
  same screen conflict, and the losers are drawn as Lambert.

Materials are resources, `materials/NAME.material.json`, and the meshes that use one share it. The
editor's Inspector edits the selected file: it changes only that key's text, so comments stay, and puts
the new values into the loaded material (`RuntimeMaterials::replace`) without converting every asset
again. A mesh's `layers` and a light's `lightCullMask` take their names from `meshLayers` in
`project.json`, a list apart from the collision layers'.

The 3D engine reads textures in seven formats (`platform/three_d/texel_format.h`), from 2 bits a texel
with 4 colours up to 16-bit direct colour, plus a compressed format of 4x4 blocks at about 3 bits a
texel. Texture memory is up to four 128 KB slots, whichever ones the VRAM recipe gives to 3D, and
`platform/three_d/texture_memory.h` keeps the books. A compressed texture needs its texels in slot 0
or 2 and its block indices at a fixed place in slot 1, so other textures stay out of slot 1 while
they fit elsewhere. The books are a fixed table of spans, and allocation fails without the heap when
it is full. The asset pipeline reduces art with too many colours for its format and reports it, and
pads sides that are not powers of two.

## Skeletons, sprites and particles

A skinned mesh is a packed block whose vertex groups each start by restoring a matrix from the
geometry engine's matrix stack. Each frame the renderer writes one matrix per bone into the stack,
interpolated between the animation's keys, so the DS never walks the bone hierarchy. Bone poses are
stored in model space, animations are resampled at 15 frames a second by default, a vertex follows
one bone, and a skeleton has at most 30 bones.

On the 3D screen, a 2D sprite becomes a textured quad whenever the hardware sprites would need a
workaround: a tint, its own translucency, a size past 64 pixels, a rotation when the 32 matrices
are taken, or a place past the 128th sprite. The quad's texture is made at run time from the 2D
form, so it costs no ROM space. `Sprite3D` stands pixel art in the world as one quad, and particles
are drawn as quads too, 384 per stage by default (`DL_PARTICLES`).

## Pictures on both screens

One 3D engine draws one picture a frame. The dual-screen recipe ("3DDual") gives the two engines'
scenes alternate frames. The top screen shows its picture live on its frames and a capture of it
on the others. The bottom screen's pictures are captured into a bank, and an HBlank DMA copies each
line into a one-line buffer that the sub engine's BG2 shows. Each screen gets 3D at 30 frames a
second and keeps its own 2D at 60. `SubViewport`s draw into textures the same way, on alternate
frames, and multipass draws one picture in two halves on two frames. Dual-screen 3D and
`SubViewport`s cannot be on together, and `SceneStage::threeDEngine()` says whose turn it is.

## Decisions

**One list, sent by DMA.** The CPU builds the whole frame's commands and the DMA sends them while
the CPU waits for VBlank. The PC host and the editor read the same list, so they show what the DS
draws. Writing commands to the geometry engine's registers from the CPU as the tree is walked was
rejected because the PC would then have nothing to emulate. The cost is the list's buffer and one
DMA channel shared with every VRAM copy.

**Our own skeletal player, using DSMA's method.** DSMA (a DS model animation library) writes the
geometry registers from the CPU and runs its own command list, so its commands would arrive out of
order with ours and the PC would never see them. Duality keeps its method (bone matrices in the
matrix stack, poses in model space) inside the `GeometryList`. DSMA is credited under "Referenced"
in CREDITS.md.

**Bases rebuilt every frame.** A node rebuilds its basis from position, Euler angles and scale each
frame and never accumulates turns. A fixed-point rotation is good to about 0.1 %, and accumulating
turns would add that error up frame after frame. Euler angles are integers in binary radians, in
YXZ order, and the editor shows degrees.

**Dual-screen 3D without swapping screens.** Each 2D engine keeps its screen and runs its own 2D at
60 frames a second while the 3D alternates. Swapping the engines' screens every frame, as Nitro
Engine does, was rejected because each screen's 2D would then be drawn on alternate frames too. The cost is
three background layers (main BG0 and BG2, sub BG2) and the DMA channel that line gradients of the
backdrop use.

## Folders

- `duality/nodes/3d/`: the 3D node types (camera, meshes, lights, skeletons, physics, sprites)
- `duality/nodes/servers/renderer_3d.*`: the 3D renderer; `raw_three_d_registers.h` beneath it
- `duality/render/3d/`: meshes, materials, skeleton data, fog, sprite quads, particles
- `duality/platform/three_d/`: the command list, texture formats, texture memory
- `duality/platform/vram_recipe.*`: the banks 3D gets
- `duality/platform/pc/ds_display/geometry_engine.*`: the PC's model of the 3D hardware
- `duality/asset_pipeline/models/`: glTF models into packed meshes
