# 3D decisions of finished pieces

Moved out of 3d-plan.md on 2026-12-05 so a session does not read them by default. Grouped by piece
(3D-14 first, then 3D-0 onward); grep for the piece or the name you build on. New decisions go in
3d-plan.md under their piece; move them here when the piece is done.

Made in 3D-19 (2026-12-06, owner chose each recommendation):
- **Moving shapes are spheres and capsules**; fixed shapes are any: sphere, box (turned with the node),
  capsule, convex hull, mesh triangles, world boundary (a plane). **Note:** Godot lets any shape move;
  moving boxes (and convex hulls) are left for later. They need vertex-face and edge-edge contacts
  between two polytopes, which the D2 primitive does not cover yet. A body whose shape can't move
  refuses `moveAndCollide` with a clear error.
- **One primitive, as in 2D**: every shape is a convex core grown by a radius (sphere = point + r,
  capsule = segment + r, box = 8 corners, triangle = 3 corners). Moving A against B is A's core (a point
  or a segment) against B's core grown by r_A + r_B, tested feature by feature: faces (offset planes,
  linear), edges (cylinders, quadratic), corners (spheres, quadratic); a segment adds axis-against-edge
  (linear) and corner-against-side (quadratic). Integer, deterministic, limits asserted. Not GJK.
- **Mesh collision from a model**: Godot's import hints, a glTF node named `...-col` (drawn and
  collides) or `...-colonly` (collides only). The converter builds an X/Z grid of cells listing
  triangles, PC-side, stored in the ROM; a query tests only the cells under its path.
- **Structure like 2D**: the shape is a property of the collision object (no CollisionShape3D child);
  a separate `PhysicsServer3D` (`SceneTree::physics3d()`) with the overlap pass for `Area3D`,
  `raycast`, `castShape`; nodes in `nodes/3d/physics/`, casts in `core/math/geometry/`; metres in fx12.
- **Two sessions.** 1: casts + tests, shapes but meshes, CollisionObject3D, Area3D, StaticBody3D,
  RayCast3D, PhysicsServer3D. 2: CharacterBody3D (moveAndSlide, floor), mesh shapes (converter + grid),
  editor drawing of shapes, the walking demo.
- **Mesh shapes, agreed in session 2**: a `CollisionShape3D::Mesh` value plus a `collisionMesh` property
  (a resource generated into the game's models.cpp, named like `mesh`: "level/Ground"). An imported
  `-col` node gives a MeshInstance3D with a StaticBody3D child of shape Mesh; `-colonly` gives only
  the StaticBody3D. The converter picks the grid's cell size (a power of two, 0.5 to 8 m, aiming at
  about 8 triangles a cell) and reports it.

Made in 3D-15 (2026-12-05, owner; checked in melonDS, on the PC and the DSi):
- **Dual-screen 3D without swapping the engines' screens** (instead of Nitro Engine's swap, R5-R7 as written;
  recipe `"3DDual"`, R9): each 2D engine keeps its screen and its own 2D at 60 fps; the 3D engine renders top
  and bottom scenes on alternate frames. Top: BG0 live on its frames (captured into bank B), BG2 shows that
  capture on the other frames. Bottom: its frames are captured into bank C (the CPU's); an HBlank DMA copies
  line n+1 of it into a one-line buffer in the sub's background memory at line n's HBlank, sub BG2 repeats that
  row (PD = 0); line 0 copied in VBlank. Costs: main BG0 + BG2, sub BG2, the backdrop's DMA channel (2; line
  effects stay on both screens, backdrop gradients go). Banks: A tex, B capture / main BG bitmap (0x06020000),
  C capture, D sub sprites, E main BG 64K, F main sprites 16K, G tex palettes, H + I sub BG.
- Proved first by a raw-libnds probe, `hardware_probes/dual_3d/`. Found: libnds's `MODE_5_3D` includes BG0's enable bit,
  so hiding BG0 needs `MODE_5_2D | ENABLE_3D`.
- The bottom screen shows each picture on the two frames after it is drawn (the DMA reads line n + 1, not yet
  captured on its own frames): exact lines over one frame less latency.
- With the recipe: sprites aren't drawn as quads; the raw 3D registers are shared by both trees; the main
  engine's plan must have its 3D layer (it powers the 3D engine). No visible shimmer on the DSi between the
  top's 18-bit live and 15-bit captured frames.

Made in 3D-14 (2026-12-05, the owner chose each):
- **Skeletal animation: our own player with DSMA's method, not DSMA's runtime.** DSMA writes the
  geometry registers from the CPU and calls its list itself; ours puts everything in the GeometryList
  (which the DS sends by DMA and the PC host and editor emulate), so its commands would arrive out of
  order and the PC would never see them. The method kept: a skinned surface is a packed block whose
  vertex groups each start with a matrix restore from stack slot 31-n+k; each frame the renderer
  writes, per bone, restore(mesh) + multiply 4x3 (bone, interpolated) + store(slot). Bone poses are
  model-space (no hierarchy walk on the DS), positions and quaternions blended linearly (nlerp,
  unnormalised, as DSMA). At most 30 bones per skeleton. DSMA is credited under "Referenced".
- **Godot's node layout**: model root > `Skeleton3D` > skinned `MeshInstance3D`s, `AnimationPlayer`
  beside the skeleton; `BoneAttachment3D` under the skeleton follows one bone.
- **Animations resampled at 15 fps** by default (import setting `animationFps`), 16-bit values,
  interpolated at run time.
- **One bone per vertex**: the heaviest weight is kept; one warning per model with a count.

Made in 3D-14 part 2 (2026-12-05, the owner chose all four recommendations):
- **Crossfade, Godot's way**: `play(name, blendTime)` (and `defaultBlendTime`) blends from the old animation,
  which keeps advancing, into the new one with a weight moving linearly; two pose blends per bone while fading.
- **BoneAttachment3D is placed by its skeleton's pose, never a frame late**, whatever the tree order; its
  position and rotation are overwritten (built as: the tree's transform pass, after every process(), places it
  from the skeleton's current pose).
- **Previews by a button**: an AnimationPlayer's Inspector lists its model's animations with Play / Stop,
  playing in the canvas (not saved, stopped by an edit); `autoplay` a drop-down; the model file's preview plays a
  chosen animation. `AnimationPlayer::advance(seconds)` is public, as Godot's.
- **Icons**: Skeleton3D, BoneAttachment3D and AnimationPlayer in the 3D family's coral.
- **Nodes added inside an instance, built now** (the owner's choice over a hand-written example or a converter
  option): an attachment's place is under the Skeleton3D of an instanced model. The converter already accepted a parent
  path into an instance; the editor now adds, moves, draws and names such nodes (Godot's editable children).

Made in 3D-0 (2026-11-29, approved by the owner "for now": recipes are cheap to change later):
- **A recipe is data; switching recipes is the work.** A fixed recipe is nine bank settings (mode + offset);
  everything that today names a bank (platform init, the palette copies, the echo, layoutVram's 128 KB, the
  sprite allocators, the PC emulator) must read the current assignment instead (3D-1). A game may define its
  own fixed recipe, validated against the hardware's rules (what each bank may be, overlapping addresses,
  textures without a palette bank) with a reason when it fails. The dual-screen recipes (R5-R7) remap banks
  every frame: built-in behaviour, not data, so not customisable as a table.
- **The bank recipes** R0-R8 (table in docs/learning/phase-log.md "Phase 19", drawn in docs/learning/3d.html section 5). R1 (3D one
  screen: A textures, E main sprites 64 KB, G texture palettes; the 3D screen loses Image layers and half its
  sprites) is the default 3D recipe; R5 (other screen from capture) the default dual one. 3D-1 builds R0-R3; R4 with
  3D-18; R5-R8 with 3D-15/16; R6 only if 3D-15 finds a hardware reason for it.
- **Mesh scaling**: the converter divides vertices by the smallest power of two that brings the largest coordinate
  under 8 and stores the exponent; the mesh's matrix scales back (exact).
- **The echo** is off whenever 3D is on (no spare A-D bank); motion blur for 3D is a capture trick (3D-16).
- **DMA**: every channel is in use today; 3D-4 picks the geometry FIFO's (likely 3, between VBlank copies); R7 takes
  the sub engine's line-table channel.

Made in 3D-1 (2026-11-29, owner):
- **The recipe's home**: project.json `"vramRecipe"` is the default, a scene file may name its own (the converter
  writes the resolved recipe into every scene, format v6). The main engine's scene decides (3D is drawn there);
  `SceneStage::setVramRecipe(recipe or nullptr, transition)` overrides it until the main engine's next scene.
- **Missing extended palettes are refused, not worked around**: no Image layers on a screen without BG extended
  palettes (layoutVram's reason), no 8bpp sprites on one without sprite extended palettes (Texture's panic).
- `3D` on the sub engine (the other screen of a Dual scene) counts as Off, so one plan serves both screens.

Made in 3D-2 (2026-11-29, confirmed by the owner):
- **Basis stored as columns** (Godot's script view); the hardware's row-vector matrix is the transpose, so `toGx()`
  sends our columns in order (no reordering, no cost).
- **CPU-side products round** (`Fixed::fromProductSum`) where the hardware truncates; 3D-5's geometry-engine model
  truncates like the hardware. Rotations are good to ~0.1 %, so 3D-7's nodes rebuild their basis from
  position / `EulerAngles` / scale instead of accumulating turns.
- **Euler angles are ints in binary radians** (like Node2D's rotation), order YXZ (Godot's default); degrees in the editor.
- Parameters are `zNear` / `zFar` and the frustum sides `NEAR_SIDE` ...: windows.h defines `near`, `far`, `NEAR`, `FAR`.
- **Camera-relative rendering (a rule for 3D-7):** the tree walk subtracts the camera's position from each node's
  global origin first (exact in fx12), then rotates: R^-1 (p - c), never R^-1 p - R^-1 c. Otherwise the rotation's
  ~0.1 % error scales with the distance from the world origin (0.5 m of jitter at 500 m) instead of from the camera.
  (3D-7 found this reason wrong: the same matrix's error cancels. The rule stays; see "Made in 3D-7".)
Made in 3D-3 (2026-11-29, owner):
- **4x4 encoder: ptexconv vendored** (Garhoogin, BSD-2-Clause) in third_party/ptexconv, with its colour reducer.
- **Too many colours for a 3D format: reduced**, with "reduced from N colours" in the asset report (2D stays strict).
- **Non-power-of-two 3D images are padded** with transparency (art top-left, art size recorded for 3D-8's UV
  scaling; the report warns that repeating shows the padding).
- **Upload into VRAM comes in 3D-4** with the cube; 3D-3 is the allocator, formats, data and report.
- (Made in the piece, for the owner to confirm:) the automatic format never picks Compressed4x4 or Direct: the default
  recipe (R1) has no slot 1, so >256 colours become a reduced Palette256; `"format3d"` asks for the others. Soft
  (translucent) edges choose A5I3 / A3I5 automatically. An image is `"use": "2d"` until 3D-8 marks textures by use.
- Rounding in `Fixed::operator*` itself (single products still truncate) is left for a separate change: it touches
  every 2D result by up to one step.

Made in 3D-4 (2026-11-30, owner):
- **DMA channel 3 is shared** by the copies into VRAM and the 3D list: the list is sent from just before VBlank (the
  CPU idle), present() waits for it before returning, every copy waits for it first. (DSi mode could move it to NDMA.)
- **The list has its own buffer** (`DL_GEOMETRY_WORDS`, 8192 words), in SceneStage, not frame memory (reset per pass,
  shared by both trees).
- **Counters as submitted** (before culling and clipping); exact ones from 3D-5's geometry engine.
- **3D behind all 2D** (BG0 priority 3) until 3D-8.
- (Made in the piece, for the owner to confirm:) the list is ended by the stage's render() with SWAP_BUFFERS (auto
  sort, Z-buffer; no API to change them yet: 3D-9's environment); the clear colour is transparent black; an unclosed
  primitive panics rather than reach the hardware; the textures' owner is `render/textures/textures_3d.h` (books re-set by the
  recipe generation); the cube's faces are counter-clockwise from outside (confirmed: the cube draws right).

Made in 3D-5 (2026-11-30; the owner accepted small differences from the DS: they are noted, not chased):
- **GBATEK is silent on several precision points**, so "the geometry engine exactly" means GBATEK's rules plus these
  documented choices. Where melonDS later shows a difference (3D-6's pixel comparison; RAM_COUNT read on the DS if
  counts are ever in doubt), it goes into docs/learning/3d.html 5d's "Known differences" list rather than being chased: matrix products = 64-bit sums shifted right by 12 (toward minus infinity); facing = sign
  of the (x, y, w) determinant of the first three vertices, zero area always drawn; planes near, far, left, right,
  bottom, top, new vertices linear in clip space and set on the plane; viewport width x2 - x1 + 1 (edges one past the
  last pixel), y counted from the top as 192 - y; depth (z * 0x4000 / w + 0x3FFF) * 0x200 clamped to 24 bits; a
  strip polygon stored unclipped after a stored, unclipped neighbour stores only its new vertices; lighting in 20.12,
  each term >> 17 (ambient >> 5), clamp 31, then 6-bit; shininess index = top 7 bits of level^2; texture coordinates
  one shift to 4 fraction bits (12 / 17 / 20), mode 2 from the normal before the directional matrix; the box test
  clips the box's faces.
- **The model lives with the display emulator** (`platform/pc/`, SDL-free, in the tests and the editor's build), runs
  only while the main plan gives BG0 the 3D role (as the DS powers the engine), and keeps its state across frames.
- **The monitor shows kept counts** (RAM_COUNT's), replacing 3D-4's submitted ones.
- DISP_1DOT_DEPTH has no API yet (the model defaults to 0x7FFF, nothing hidden); it comes with 3D-9's environment.

Made in 3D-6 (2026-11-30, approved by the owner):
- **Coverage by pixel centres with the top-left rule**, not the DS's own edge walking (undocumented; x-major edges);
  edge pixels may differ, noted when melonDS shows it. Wireframe = edges drawn as lines.
- **Interpolation**: perspective-correct by w reduced to 16 bits, 16-bit integer weights; Z linear on the screen.
- **Translucency rules** as GBATEK: opaque first; translucent sorted by lowest then highest y (manual: list order);
  same translucent polygon ID refused; blend (new (a + 1) + old (31 - a)) / 32, larger alpha kept; depth written only
  with POLYGON_ATTR bit 11. Depth "equal" margin 0x200 (undocumented) in both buffers.
- **3D over 2D** like a bitmap sprite: alpha < 31 blends with a second target at its own alpha ((a + 1) / 2 sixteenths).
- **The per-line limit** is a monitor counter ("3D busiest line", no threshold: the DS's limit depends on polygon
  sizes); a warning threshold waits for a measurement on a DS.
- `ThreeDState::alphaTestReference` added (ALPHA_TEST_REF on the DS); its API comes with 3D-9's environment.
- Toon / highlight drawn as modulation and shadow polygons skipped until 3D-10.
- **The melonDS check**: the cube held still (`run cube_still`, 30 and 45 degrees), a screenshot in
  tests/data/3d/cube_still_melonds.png (taken 2026-11-30 from melonDS 1.0 RC); 85 % of the pixels either side draws
  within 3 five-bit steps (measured 87.85 %). Sampling at pixel tops or left corners matched worse, so pixel centres stay.

Made in 3D-7 (2026-12-01; the first three by the owner, the rest in the piece, for the owner to confirm):
- **Meshes are resources**: a `Mesh` is a closed block of packed commands in the ROM (+ counts, `scaleShift`, bounds);
  `MeshInstance3D.mesh` names one. Built-ins (BoxMesh, PlaneMesh, SphereMesh, CylinderMesh) are generated by the compiler
  at Godot's default sizes, sized by the node's scale. 3D-11's glTF meshes take the same form.
- **A default light until 3D-9**: one white directional light from the upper left, fixed to the camera; white diffuse,
  grey ambient. Built-in meshes carry normals (no texture coordinates until 3D-9 / 3D-11).
- **examples/features_3d has two scenes**: `cube` (the nodes) and `raw` (the 3D-4 cube by raw commands); Start switches.
- No `Transform3D` property type: scene files hold position / rotation / scale, as Node2D's do.
- Node3D finds its 3D parent by walking up (parents propagate first); `InheritedState` stays 2D. Visibility is shared
  between 2D and 3D (Godot keeps them apart).
- Camera3D: `current` clears the other cameras already in the tree (a file's last marked wins); none marked, the first.
  Defaults `fov` 75, `zNear` 0.1, `zFar` 100 (not Godot's 0.05 / 4000: depth precision on the DS).
- Scale goes in `MTX_SCALE` (position matrix only) so normals keep length 1; the basis is split by column lengths
  (shear not represented).
- **The camera-relative rule's reason was wrong** (3D-2): with one 4.12 matrix in both terms, R^-1 p - R^-1 c differs
  from R^-1 (p - c) only by a truncated step per product; the rule is kept (free, small values), docs corrected (3d.html
  3b and 5f, archive/architecture.md).
- Editor icons for the 3D nodes: generated like the others (a 3D family colour).

Made in 3D-8 (2026-12-02; the first three by the owner, the rest proposed in the piece, for the owner to confirm):
- **A quad's texture is made at run time from the 2D form**: tiles rearranged into rows with the same palette indices
  (4bpp -> Palette16, 8bpp -> Palette256), uploaded with the 2D form when the main engine has 3D; no ROM cost, no
  import setting. Images larger than 64 px or `"use": "3d"` use their stored 3D form and are always quads.
- **Auto, on the 3D screen: a quad whenever OAM would need a workaround**: tinted, its own alpha, larger than 64 px,
  rotated with the 32 matrices taken, and every sprite past 128. Palette copies and bitmap sprites remain for the
  other screen (and screens without 3D). Per node `drawAs`: Auto / Sprite / Quad.
- **Overbright now, additive**: modulate channels go up to 2.0; up to 1 multiplies (vertex colour), the part above 1
  is added as a flat colour through highlight mode and a toon table entry indexed by the vertex's red (about 32
  looks per frame; red nudged up to two steps to separate them). Toon-shaded meshes on the same screen conflict.
  The PC renderer gets highlight mode and the toon table now (ahead of 3D-10).
- (Proposed:) sprites only (Sprite2D, TextureButton, TextureProgressBar) become quads; Labels and image layers stay.
  Quads are in front of every mesh; BG0's priority comes from the quads' z like a sprite's, conflicts counted.
  Per-quad alpha in POLYGON_ATTR, distinct polygon IDs for translucent quads, manual translucent sort while quads
  are drawn (list order = 2D order).
- (Made in the piece, for the owner to confirm:)
  - **Order** is a reason of its own: an Auto sprite behind a quad in the same priority band becomes a quad, because
    a hardware sprite at BG0's priority shows in front of every quad. Mosaic sprites and sprite windows stay hardware
    sprites under Auto (quads can't pixelate one by one).
  - **The view**: orthographic, 1 unit = 128 px (vertices reach 1024 px off screen, 1/32 px steps); corners worked
    out on the CPU from the 2D transform, origin rounded to whole pixels like a hardware sprite. The y offset is
    4097/4096: the geometry engine truncates and the viewport rounds down, so an edge on a pixel row landed a row
    low (a test caught the missing top row).
  - **Depth**: quads from z = -4000/4096 one step apart, front to back: in front of any mesh not within ~0.1 unit
    of a zNear-0.1 camera. Meshes are now added before the 2D renderer runs (it needs the list's room left);
    quads are written after them.
  - **Overbright, the formula in doubt**: GBATEK's highlight is texel x S + S (S the toon entry at the vertex red;
    vertex green and blue unused); melonDS (as remembered) multiplies by the vertex red and adds S. Built to the
    melonDS reading (the PC renderer too), so a boost multiplies by the tint's largest channel (grey) and adds the
    boost. The Swarm vignette's A flash settles it on melonDS and the DSi; if GBATEK is right, overbright needs
    another design.
  - The screen's tint (ScreenEnvironment) is folded into each quad's vertex colour (not into overbright ones).
  - Procedural textures' quads share one 3D copy of the shared sprite palette, written again by render::setPalette.
    Palette cycles don't turn on quads. A texture uploaded mid-scene may glitch the 3D picture for a frame (the
    bank is lent to the CPU), as 3D-4 noted for every upload.
  - Scene files: `"#rrggbb+rrggbb"` for overbright (the part above 1 after the +); binary: bit 15 of the colour word
    marks 2 more bytes, so no format bump. The editor's colour field goes to 2.0 (HDR).

Made in 3D-9 (2026-12-03; the first four by the owner, the rest in the piece, for the owner to confirm):
- **Materials are resources**: `materials/NAME.material.json` (Godot's keys), converted by dlscene into a generated
  materials.cpp; `MeshInstance3D.materialOverride` names one (`StandardMaterial3D *`, not const: changing a resource
  changes every mesh using it, Godot's rule; a script may point a mesh at its own). glTF surfaces (3D-11) take the same form.
- **Toon / Highlight keep their colour**: such meshes are lit white so the vertex red is the light level; the albedo comes
  from the texture, or from a solid-colour texture made for an untextured one (one shared 8x8 Palette4 block + an 8-byte
  palette per colour, up to 32). The table is set from the environment's bands (`toonShadowColor` / `toonLightColor` /
  `toonThreshold`; Highlight: `highlightColor` ramping in above `highlightThreshold`); the raw `ThreeDState::toonTable`
  stays reachable.
- **PC renderer: fog now**; edge marking and antialiasing are set on the DS and drawn on the PC in 3D-10.
- (Settled in the plan already:) the 3D look is on `ScreenEnvironment` (no WorldEnvironment).
- (Made in the piece:)
  - **No default light any more** (Godot's way): lit meshes without a DirectionalLight3D show only the ambient light. The
    cube and Swarm scenes got a light (the cube's rides on the camera, as the old default did).
  - **Ambient light is folded into emission**: the DS's ambient is multiplied by each light's colour, so the hardware
    ambient is 0 and `emission = material emission + albedo x ambientLightColor`, per mesh on the CPU.
  - **One toon table per screen**: Toon materials take it if any visible mesh is Toon, else Highlight ones; the rest draw
    as Lambert; overbright quads lose their brightening while meshes have it (counted as "Overbright left out").
  - **Lights**: the first four visible DirectionalLight3Ds in tree order; a fifth is left out (no configuration warning:
    those see one node at a time). Directions turned into the camera's view on the CPU, sent with the identity matrix.
    `lightCullMask` & the mesh's `layers` -> POLYGON_ATTR's light bits. `lightEnergy` 0..1 scales the colour.
  - **Texture coordinates**: meshes store Godot's 0..1 x 4096; each textured mesh loads a texture matrix (mode 1) scaling
    them by the texture's size (the art's, for padded stored forms) and uv1Scale / uv1Offset. Repeat comes from the
    material, not the upload.
  - **Fog in metres**: begin / end turned into FOG_OFFSET, shift and a table filled by distance (each boundary's depth
    turned back into metres), so fog is linear in metres with Z or W. Fog's depth is the depth's top 15 bits (z: z / w as
    stored; w: w >> 9). The clear plane is fogged only when the clear colour is opaque.
  - **Alpha scissor is one threshold per screen** (`alphaScissorThreshold` on the environment: ALPHA_TEST_REF), not per
    material as in Godot.
  - **Edge colours**: one `edgeColor` for all 8 groups; per group through `ThreeDState::edgeColors`.
  - Unshaded: lights off, the albedo set as the vertex colour (DIF_AMB bit 15) and as the emission.
  - Scene format 8 (the Material property type, 4 bytes: the name's hash).
  - **The command list fills fast**: texture coordinates grew the built-in meshes (sphere 2284 words for 128 polygons,
    cylinder 647); meshes are copied into the frame's list, so a few round meshes outgrow the default 8192 words. The cube
    example asks for 16384 until **3D-9b** (owner, 2026-12-03): call lists, meshes sent by DMA from where they are.

Made in 3D-9b (2026-12-03):
  - **The DS chains the segments by interrupt** (owner): each DMA has `DMA_IRQ_REQ`; the IRQ_DMA3 handler starts the
    next, so the CPU still sleeps in its VBlank wait, and a send past VBlank leaves the 2D on time.
  - Every mesh is a call (no "copy small meshes" threshold); `appendPacked` stays for raw users. Measure on the DS
    whether tiny meshes (a box: about 100 words) would be cheaper copied.
  - The call table is the caller's memory, like the words: 256 calls (3 KB) in SceneStage.
  - Sphere caps stay separate triangles (each pole vertex has its own texture coordinate); bands and the cylinder's
    side are quad strips. The box stays quads (normals per face).

Made in 3D-10 (2026-12-05; the first three by the owner, the rest in the piece, for the owner to confirm):
  - **Rear plane bitmap: the PC renderer and the raw level only.** `ThreeDState::rearPlaneOffset` (CLRIMAGE_OFFSET,
    written on the DS), `textures_3d::reserveRearPlane` (slots 2 and 3 whole, so `3DAllVram`; reserve before textures:
    the allocator tries slot 3 first) and `writeRearPlane` (rows: 1 KB of RAM, not 256 KB). No node property or recipe:
    with the capture pieces (3D-15/16) and R4 (3D-18).
  - **Shadow volumes: the PC renderer and the raw level only**; nodes or a material mode in 3D-18.
  - **melonDS references captured by me** (scratchpad script: melonDS muted and OSD off for the run, config restored;
    shown without activation, PrintWindow; the client area is the bitmap's top-left, menu 39 px). The method reproduced
    cube_still_melonds.png in 49140 of 49152 pixels.
  - **The raw registers** (`SceneTree::rawThreeD()` -> `RawThreeDRegisters`: a `ThreeDState` and a `GxSwap`): asked
    for during process(), they replace the environment's for that frame; values kept between frames, reset with the
    main engine's scene; `priority` stays the 2D renderer's; manual sorting is also on while quads are drawn.
  - **Order of the passes**: edge marking, fog, antialiasing (melonDS's; GBATEK gives none). Fog covers both layers.
  - **Edge flags**: a pixel of an opaque polygon (or wireframe) with a side neighbour not drawn by it. Marked when a
    side neighbour (off screen: the rear plane's ID and depth) has another ID and is further; drawn over translucent
    pixels. With AA a marked pixel is half covered (16 of 31).
  - **Antialiasing, approximate**: opaque polygons draw every pixel they touch with its covered area (the pixel square
    cut against the polygon, 5 bits); the covered pixel moves to a second layer; a pixel hidden by a partly covered one
    is tested against the layer beneath; the last pass mixes by coverage. Lines and wireframes not smoothed (the DS's
    missing-pixel glitch not modelled); translucent polygons not smoothed but blended into both layers. Only 166 of
    ~470 changed pixels coincide with melonDS (edge pixels sit a pixel apart), but both smooth outlines from outside
    and leave inner edges alone.
  - **Shadows**: the mask (ID 0) marks where it fails the depth test (melonDS's reading; GBATEK's wording suggests the
    opposite; the melonDS screenshot agrees with ours: 914 of 919 shadow pixels in place). Marks cleared when a mask
    follows another polygon, and per pixel when a shadow polygon reads them. Shadow polygons skip their own opaque ID
    and draw as translucent polygons (fog flag ANDed).
  - The rear-plane scene has no Labels: `3DAllVram` leaves too little background memory; its plan turns BG1 off.
  - `ScreenEnvironment.antialiasing`'s doc no longer says the PC doesn't show it.

Made in 3D-11 (2026-12-05; the first four by the owner, the rest in the piece, for the owner to confirm):
  - **Surfaces in one Mesh** (Godot's ArrayMesh): `Mesh` holds `MeshSurface`s (commands, counts, a material id);
    built-ins have one without a material; `materialOverride` replaces all. At most 8 surfaces (the converter refuses
    more): `MeshInstance3D` keeps a resolved material and a held texture per surface.
  - **Textures taken from the model**: PNG images (in the .glb, beside a .gltf, or data: URIs) baked as 3D-only textures
    "MODEL/IMAGE" into models.cpp; JPEG refused with a reason. (The "point a material at an art/ texture" setting
    wasn't needed: a replacing material file names any texture.)
  - **Strips via meshoptimizer** (vendored, MIT, stripifier only): its strips are read back as triangles and joined
    again by the DS's rule, so no strip carries a degenerate triangle; triangles no strip takes go in one list.
  - **Model materials imported, a file of the same name replaces them**: "MODEL/MATERIAL" StandardMaterial3Ds,
    generated into materials.cpp (the materials run reads the models' JSON), a materials/MODEL/MATERIAL.material.json
    wins.
  - (Made in the piece:)
  - **A model is a scene like a map**: models/NAME.glb -> scene NAME (root Node3D named after the file in PascalCase,
    a node per glTF node, names cleaned to letters/digits/_ and made unique); models in subfolders give meshes but no
    scene (scene names are identifiers). Meshes "MODEL/MESH", textures "MODEL/IMAGE".
  - **Surfaces find their material by id** (`MeshSurface::materialId`, a name hash): a material's texture is found by
    name on first `find`, so `MeshInstance3D` resolves its surfaces' materials when it enters the tree (and when a
    script changes `mesh`), not per frame.
  - **Vertex colours only with unlit materials**: a NORMAL command replaces the vertex colour, so a surface sends
    colours (and no normals) only if its glTF material is unlit; otherwise colours are dropped with a warning.
  - **Only changed state is sent**: NORMAL / TEXCOORD / COLOR only when they differ from the last vertex's.
  - **The import scale is baked** into vertices and positions (exact; an fx12 0.01 isn't). Z-up turns root nodes a
    quarter about x. glTF matrices are split into position / YXZ degrees / scale (a mirror becomes a negative x scale,
    with a warning).
  - **Colours linear -> sRGB** (glTF's factors are linear; the engine stores sRGB). Metal/roughness dropped; alpha kept
    only for BLEND; MASK's cutoff ignored (warning); KHR_texture_transform -> uv1Scale/uv1Offset (rotation ignored).
  - **Textures resampled to powers of two** (area average, alpha-weighted), at most `maxTextureSize` (default 256):
    coordinates are 0..1 over the image, so no padding shows when it repeats.
  - **Limits**: a surface or mesh past 2048 polygons / 6144 vertices is an error (one draw can't fit a frame); a model
    past them a warning; texture coordinates beyond +-8 an error (1.11.4 storage x 4096).
  - **Not converted yet** (warned): cameras, lights, skins (rest pose drawn), animations (3D-14), points and lines.
  - The cost line ("models/props.glb: 984 polygons, ...") is printed by the build when models.cpp changes.
  - The editor's `mapScene(s)` became `convertedScene(s)` (maps' and models' scenes). Model files in the FileSystem
    panel and drop-import of .glb/.gltf are left for 3D-13 (a .gltf brings its .bin and images).
  - examples/features_3d: garden -> models -> raw; models/props.glb made by a Blender script (Suzanne smooth, a two-material
    hut with a 64x64 PNG), materials/props/Clay.material.json replaces the model's Clay.

Made in 3D-13 (2026-12-05; the owner chose all four recommendations):
  - **Handles per tool, Godot-like**: W arrows + plane squares, E three rings + a view ring, R axis boxes + a centre
    box; Q only selects. T (the Local button) switches move / rotate between world and own axes; scale always own.
  - **Snapping: Godot's steps** (1 m, 15 degrees, 10 %), the Snap toggle shared with 2D, Ctrl inverts, steps
    editable in the toolbar. What the drag adds is snapped, not the result (Godot's way).
  - **A dropped model lands on the surface under the cursor** (the view's depth there), else on y = 0, else 5 m
    ahead; x and z on the grid when snapping.
  - **A turning preview in the Inspector** (the model's scene drawn by the view renderer) with the cost facts; the
    tree keeps a 16x16 icon.
  - (Made in the piece:) handles seen end on (an arrow under a fifth of its length on screen, a plane within about
    11 degrees of edge on) are left out; values rounded as the file writes them (mm, 0.01 degree in -180..180, fx12
    then 3 decimals); Euler angles back from a matrix take z = 0 at x = +-90; only the main selected node moves; the
    preview's scene lives on the sub engine and is unloaded when not shown (its textures borrow texture memory only
    then); drops under the selected 3D node (else the root), like 2D drops.

Made in 3D-18 (2026-12-06 to 2026-12-10; the owner agreed the parts, chose the polygon ID rule, outline colours
on materials and depth in metres):
- Agreed 2026-12-06: two parts. Part 1: shadow volumes, a `ShadowVolume3D` node (cylinder unless given a mesh)
  over a material flag `shadowVolume` (the raw level). The shadow's ID is the parent MeshInstance3D's first
  material's polygonId (1 if that is 0 or there is no mesh parent). Part 2: edge colours per group of 8 IDs on
  ScreenEnvironment and the rear-plane bitmap as a ScreenEnvironment property using recipe R4.
- Made in 3D-18 part 2 (2026-12-09, owner), replacing the plan above:
  - **Outline colours on the material**: `StandardMaterial3D::outlineColor` (alpha 0: the environment's
    edgeColor, polygonId as it is). The renderer gives each colour in the frame a group of 8 IDs, from group 7
    down; the ID is the group's with polygonId's low 3 bits; EDGE_COLOR is filled after the walk. Past 8
    colours, or a plain polygonId in a group a colour took: counted ("3D outline colours wrong" in the
    monitor). A ShadowVolume3D copies its caster's outlineColor so both get the same ID. Built, PC tests.
  - **Rear plane as a node**: `RearPlane3D` with a texture (PNG, direct colour) and an optional greyscale
    depth PNG (white far); without one, a constant depth property; scrollX / scrollY. Needs "3DAllVram"
    (R4, already a built-in recipe). Built 2026-12-09, PC tests. Depth in metres from the camera (owner):
    grey runs linearly from zNear (black) to zFar (white), and `depth` is in metres; the node writes the
    bitmaps again when zNear, zFar, the depth mode or fog changes. Depth maps take the import setting
    `"depthMap": true` (256 grey levels).
