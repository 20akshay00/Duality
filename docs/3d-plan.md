# The 3D plan (agreed in outline 2026-11-29)

Full 3D games on the DS, with every trick of the hardware reachable: the same principle as 2D
(nodes -> a plan the game can override -> raw hardware state, emulated on the PC -> libnds).

**One piece per session.** To catch up, a session reads: this file's *Status* and *Decisions*, its
own piece, and only the files the piece names. At the end it updates *Status* (one line), records
new decisions here and in architecture.md, and waits for the owner's approval to commit.

## Status

| Piece | State |
|---|---|
| 3D-0 design + walkthrough | done (docs/3d.html, architecture.md "Phase 19"; recipes approved 2026-11-29) |
| 3D-1 the console's VRAM plan | done 2026-11-29: platform/vram_recipe.h (R0-R3 + a game's own), `3D` role, scene format v6, main engine's scene decides, `SceneStage::setVramRecipe` |
| 3D-2 fixed-point 3D maths | done 2026-11-29: core/math Vector3/4, EulerAngles, Basis, Quaternion, Transform3D, Projection, Plane, AABB, Frustum, GxMatrix (`toGx()`); inverse trig; docs/3d.html 3b |
| 3D-3 textures for 3D | done 2026-11-29: render/texel_format.h, Texture3DData on TextureData, TextureMemory (core/memory/span_allocator.h; 4x4 tied pairs), texture_3d_converter (+ ptexconv vendored), import settings `use` / `format3d`, asset report; docs/3d.html 5b. Upload: 3D-4 |
| 3D-4 geometry command lists | done 2026-11-30 (cube checked on melonDS by the owner): platform/gx_command.h, GeometryList (own buffer, `tree()->geometry()`), DMA channel 3 shared, `DisplayState::threeD`, 3D power + BG0 priority 3, render/textures_3d.h (upload), monitor counters, examples/cube; docs/3d.html 5c |
| 3D-5 PC geometry engine | done 2026-11-30: platform/pc/geometry_engine.h (`GeometryEngine`), polygon_clipper.h, polygon_list.h (`PolygonList`, what 3D-6 draws); `DisplayEmulator::runGeometry`; monitor counts as kept; docs/3d.html 5d |
| 3D-6 PC rendering engine | done 2026-11-30 (approved): platform/pc/rendering_engine.h (`RenderingEngine`, `ThreeDPixel`), texture_sampler.h (7 formats); BG0 in the display emulator; `ThreeDState::alphaTestReference`; monitor "3D busiest line"; examples/cube `cube_still` scene; docs/3d.html 5e. melonDS comparison: 87.85 % of the cube's pixels within tolerance, colours exact; differences on edges and texel boundaries noted in 5d |
| 3D-7 nodes | done 2026-12-01 (merged after 3D-6; DS checked by the owner 2026-12-05): nodes/3d (`Node3D`, `Camera3D`, `MeshInstance3D`), render/mesh.h + primitive_meshes.cpp (built-in meshes at compile time, platform/packed_command_writer.h), nodes/tree/renderer_3d.h, PropType Vector3 / EulerAngles / Mesh, scene format 7, examples/cube scenes `cube` + `raw`; docs/3d.html 5f |
| 3D-8 2D through 3D | committed ec660a1 (2026-12-02): render/sprite_quads.h (`SpriteQuads`), quad form on `Texture` (textures_3d::uploadSpriteTiles), `DrawAs` on Sprite2D / TextureButton / TextureProgressBar, renderer's Auto rule and `ThreeDState::priority`, overbright `Color::boost` + highlight / toon table (DS and PC), monitor quad counters and list, showcase `swarm` vignette; docs/3d.html 5g |
| 3D-9 lights, materials, environment | done 2026-12-03 (the owner checked it): render/standard_material_3d.h (`StandardMaterial3D`, named `MaterialEntry`s), duality/tools/material_converter.h (materials/*.material.json -> generated materials.cpp; `RuntimeMaterials` in dlscene and the editor), PropType Material (scene format 8), nodes/3d/directional_light3d.h, `MeshInstance3D.materialOverride` / `layers`, ScreenEnvironment's 3D group, renderer_3d (lights, `meshLook`, toon table owner, registers), render/fog_table.h, `textures_3d::solidColour`, texture coordinates on the built-in meshes, ThreeDState fog / edge registers (DS writes them), PC fog; examples/cube `garden`; docs/3d.html 5h |
| 3D-9b call lists | done 2026-12-03 (DS checked by the owner 2026-12-05): `GeometryList::callPacked` + call table (`DL_GEOMETRY_CALLS`) + segments; DS sends one DMA per segment, chained by the DMA 3 interrupt (owner's choice); `GeometryEngine::run(list)`; `platform::geometrySendTicks` in the frame-time overlay (cube example: Select); monitor "3D sent" / "3D meshes"; sphere and cylinder as quad strips; cube example back to the default list; docs/3d.html 5c "Call lists" |
| 3D-10 special passes | done 2026-12-05 (approved): platform/pc/rendering_engine (rear plane bitmap + `ThreeDState::rearPlaneOffset`, edge flags and `markEdges`, coverage + second layer and `smoothEdges`, shadow mask / shadow with a stencil; order edge marking, fog, AA), `SceneTree::rawThreeD()` (`RawThreeDRegisters`), `textures_3d::reserveRearPlane` / `writeRearPlane`, examples/cube `cube_edges` / `cube_smooth` / `cube_shadow` / `cube_rear` against melonDS screenshots (87.27 / 86.50 / 94.18 / 97.61 %); docs/3d.html 5i |
| 3D-11 model converter | done 2026-12-05 (DS checked by the owner): cgltf + meshoptimizer vendored; duality/tools/model_converter (glTF -> meshes as triangle strips, materials, 3D textures, an instanceable scene, a cost line) + runtime_models (dlscene's scene run, the editor); `Mesh` has surfaces (`MeshSurface`, `MeshEntry` registry), `MeshInstance3D` resolves a material and holds a texture per surface; dlscene `--models-out` / `--model-root`, duality.mk `MODELDIR` + models.cpp (DS, PC); PC host makes model scenes like maps; examples/cube `models` scene with models/props.glb (made by a Blender script) and a replacing material; docs/3d.html 5j |
| 3D-12 editor 3D viewport | done 2026-12-05 (checked by the owner; owner chose: scaled DS pipeline, Godot navigation, owner-buffer picking, a third canvas mode): `GeometryEngine::setScreenSize` + `RenderingEngine::setSize` (DS size unchanged: melonDS figures identical), `GxScreenPolygon::source` / `ThreeDPixel::source`, `renderer_3d::build` with `ViewPoint` + `CallOwners`; editor/canvas `orbit_camera`, `view_3d_renderer`, `viewport_3d`, canvas mode 3D + Camera toggle; the Screens view now draws 3D (PreviewScene had no list) and picks meshes; docs/3d.html 5k |
| 3D-13 editor 3D editing | done 2026-12-05 (the owner checked it on screen; owner chose: Godot-like handles per tool, Godot's snap steps, drop on the surface under the cursor, a turning preview in the Inspector): editor/canvas `transform_gizmo_3d` (tested), `OrbitCamera::ray` / `metresPerPixel`, handles + drag + `dropPoint` in `viewport_3d`, 3D toolbar (Local / T, Snap, steps) and drops in `canvas_panel`, `model_preview`; `ProjectFileKind::Model` + icon + `asset_drag::MODEL`, `modelReport`, .glb / .gltf import with buffers and images; docs/3d.html 5l |
| 3D-14 skeletal animation | part 1 done 2026-12-05 (77787e4, checked by the owner): render/bone_pose.h, skeleton_data.h, animation_data.h (+ skeletal_animation.cpp), `Mesh::boneCount`; nodes/3d `Skeleton3D`, `AnimationPlayer`; renderer_3d bone matrices into stack slots; converter skins + animations (`animationFps`, `playOnce`), runtime_models registers them; tests (pose maths, converter, a bar bending on the geometry engine); examples/cube `animation` scene, models/walker.glb + walker_blender.py; DSMA in CREDITS "Referenced". Part 2 built 2026-12-05, awaiting the owner's check (PC host, DS, editor): crossfade (`play(name, blendTime)`, `defaultBlendTime`), `animationStarted`, `advance`; `BoneAttachment3D`; editor Animations list with Play / Stop, `@animation` / `@bone` lists, model preview animations, three icons; nodes added inside an instance in the editor; examples/cube `animation` lantern + A crossfade; docs/3d.html 5m |
| (all others) | not started |

## Decisions

Made (2026-11-29):
- Full 3D games, not only 2D drawn with 3D. 2D stays as it is; 3D is added beside it.
- Every hardware trick gets a node or property with a raw level beneath it (dual-screen 3D by
  capture alternation, render-to-texture, multipass, fog, toon, edge marking, shadow volumes, ...).
- A model **converter** (PC-side, in dlscene like art and maps) and a **3D viewport** in the editor.
- Vendoring established code is welcome (third_party/, licence, CREDITS.md entry). Code from projects
  we only *read* is never copied: we write our own, and CREDITS.md's "Referenced" section names the
  project and what was taken from it as an idea (e.g. Nitro Engine's dual-screen bank recipes).
- 2D drawn through 3D is chosen by the engine (automatic), with a per-node override, like bitmap
  sprites today. Phase 15's palette copies and bitmap sprites stay as the fallback (sub engine,
  3D busy).

- **PC renderer: our own, faithful where it matters, not bit-exact.** The reason is the editor's 3D
  viewport, which must draw scenes being edited in its own process (an emulator can't: it runs
  finished ROMs, and every accurate renderer is GPL). `run pc`, hot reload, tests and the monitor get
  it for free. Scope: the geometry engine exactly (fixed point: same counts, picking, tests); the
  rasterizer correct in what a person notices (coverage, all texture formats, depth, alpha test,
  translucency, fog, toon, edge marking); sub-pixel interpolation and AA coverage approximate; the
  per-line limit a monitor warning, not emulated. Checked against melonDS screenshots with a
  tolerance. Exact pixels and timing stay melonDS's and the DSi's job. Written from GBATEK.

- **Models: glTF 2.0** through cgltf (MIT, single header), vendored; OBJ only if nearly free. A model
  imports as an instanceable scene (Godot's way).
- **3D and 2D nodes in the same SceneTree** (Godot's way): a 3D scene may hold a 2D HUD; one tree
  per screen as today.
- **The 3D look is on `ScreenEnvironment`** (fog, edge colours, toon table, clear colour, rear plane):
  one 3D engine per screen, one environment node per screen; no `WorldEnvironment`.
- **Godot's units and axes**: right-handed, Y up, -Z forward, 1 unit = 1 metre, rotations shown in
  degrees. Matches the DS geometry engine. 3D-0 works out the range the hardware's 4.12 vertices allow
  (about +-8 units per model before its scale) and how meshes are scaled to fit.
- **3D physics: our own fixed-point bodies**, like phase 12 (no float library).
- Left to the pieces, the owner consulted only if something surprising comes up: skeletal animation
  (3D-14: DSMA's method, see below); the 4x4 texture encoder
  (3D-3: vendor one if its licence allows, check ptexconv; else our own).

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
- **The bank recipes** R0-R8 (table in architecture.md "Phase 19", drawn in docs/3d.html section 5). R1 (3D one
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
  primitive panics rather than reach the hardware; the textures' owner is `render/textures_3d.h` (books re-set by the
  recipe generation); the cube's faces are counter-clockwise from outside (confirmed: the cube draws right).

Made in 3D-5 (2026-11-30; the owner accepted small differences from the DS: they are noted, not chased):
- **GBATEK is silent on several precision points**, so "the geometry engine exactly" means GBATEK's rules plus these
  documented choices. Where melonDS later shows a difference (3D-6's pixel comparison; RAM_COUNT read on the DS if
  counts are ever in doubt), it goes into docs/3d.html 5d's "Known differences" list rather than being chased: matrix products = 64-bit sums shifted right by 12 (toward minus infinity); facing = sign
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
- **examples/cube has two scenes**: `cube` (the nodes) and `raw` (the 3D-4 cube by raw commands); Start switches.
- No `Transform3D` property type: scene files hold position / rotation / scale, as Node2D's do.
- Node3D finds its 3D parent by walking up (parents propagate first); `InheritedState` stays 2D. Visibility is shared
  between 2D and 3D (Godot keeps them apart).
- Camera3D: `current` clears the other cameras already in the tree (a file's last marked wins); none marked, the first.
  Defaults `fov` 75, `zNear` 0.1, `zFar` 100 (not Godot's 0.05 / 4000: depth precision on the DS).
- Scale goes in `MTX_SCALE` (position matrix only) so normals keep length 1; the basis is split by column lengths
  (shear not represented).
- **The camera-relative rule's reason was wrong** (3D-2): with one 4.12 matrix in both terms, R^-1 p - R^-1 c differs
  from R^-1 (p - c) only by a truncated step per product; the rule is kept (free, small values), docs corrected (3d.html
  3b and 5f, architecture.md).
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
  - examples/cube: garden -> models -> raw; models/props.glb made by a Blender script (Suzanne smooth, a two-material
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

## Research (2026-11-29)

- **Nitro Engine** (github.com/AntonioND/nitro-engine; MIT, active, BlocksDS's maintainer): immediate
  mode; display lists by DMA; texture allocator over a chosen subset of A-D (4x4 format aware),
  palettes in E only; OBJ -> display list (`obj2dl`), MD5 -> DSMA skinning; three dual-screen 3D
  modes (`source/NEGeneral.c`: capture into C/D shown as a sub bitmap or bitmap-sprite grid; FB
  mode; HBlank DMA into bank I); fog, toon, edge, AA, rear plane, shadow volumes, touch picking.
  Worth: DSMA + tools (vendor); allocator logic, dual-screen recipes, picking (reference).
- **StarDust-DS** (github.com/Yackerw/StarDust-DS; MIT, devkitARM, 2025): takes all VRAM, mallocs
  in gameplay. Ideas only: multipass (left half, capture, right half: twice the polygons at 30 fps),
  hardware box-test culling, position-test sorting of translucent models.
- No permissive DS-accurate software 3D renderer is known.

## The hardware in brief (3D-0 writes the full page, docs/3d.html)

- Geometry engine: matrix stacks (projection, position/vector with 31 slots, texture), 4 lights,
  commands written to a FIFO (DMA-able, packed 4 per word). Limits per frame: 2048 polygons, 6144
  vertices. Box test, position test, vector test.
- Rendering engine: per-scanline, no framebuffer; output is main BG0 (one layer, one priority).
  Z- or W-buffer, translucency (31 levels, manual or auto sort), alpha test, toon/highlight, edge
  marking (8 colours by polygon ID), fog (32 steps), antialias, rear plane (colour or bitmap from
  slots 2/3), shadow volumes. A per-line fill limit.
- Textures in banks A-D (up to 512 KB), texture palettes in E / F / G (up to 96 KB); 7 formats,
  power-of-two sizes 8..1024. Today A-D all serve 2D (A main sprites, B main BG, C sub BG,
  D sub sprites), so 3D needs a whole-console bank plan.
- Display capture: main engine output (or 3D alone) into one of A-D, 128 KB; the basis of
  dual-screen 3D, render-to-texture, multipass and our `echo`.

## Pieces

Each: goal, depends on, read first, build, done when. Sizes are one session unless noted.

### 3D-0 Design and walkthrough (no engine code)
- Read: this file; docs/screen-plan.html; architecture.md "Phase 15" (screen plan, bitmaps).
- Build: docs/3d.html (interactive: geometry pipeline, VRAM banks per recipe, capture alternation
  timeline, limits); architecture.md "Phase 19: 3D" with this file's decisions (and a one-line
  statement of what the PC host is for: faithful enough to decide on, not exact); the bank
  recipes table (2D only = today; 3D one screen; 3D both screens by capture, NE's three variants;
  multipass; rear-plane bitmap) with what each costs 2D.
- Done when: the owner has approved the decisions and recipes.

### 3D-1 The console's VRAM plan
- Depends: 3D-0. Read: platform/screen_plan.h/.cpp, platform/nds/platform.cpp (bank setup),
  render/screen_plan_change.*, platform/pc/display_emulator.h.
- Build: the screen plan grows a whole-console part: a `3D` role for main BG0, the chosen recipe,
  bank assignments (A-I) derived from it; layoutVram per engine from the banks it got; the DS applies
  it; DisplayState/the emulator know where things live. Nothing names a bank any more: every user
  of VRAM reads the assignment. Built-in fixed recipes R0-R3 plus a game's own (`"recipe": {...}`
  with nine bank settings), validated with reasons. Switching recipe under a transition re-uploads
  sprites, palettes and (later) textures, extending setScreenPlan. project.json / scene format bump;
  editor's plan UI shows the recipe.
- Shape (owner, 2026-11-29: generic where possible, concerns kept apart, no jumble):
  - One plain-C++ owner of the assignment (platform, tested on the PC): the bank settings as data, `validate()`
    with reasons, and a query API in the users' terms ("main sprite memory: where, how big", "texture slots",
    "texture palette slots"). No bank letters outside it.
  - Recipes are tables beside it; a game's own goes through the same validation. Nothing special-cases a recipe.
  - Users ask the query API: layoutVram, sprite allocators, palette copies, the echo, the PC emulator. Each keeps
    its own job; none learns about the others or about recipes.
  - Applying it to registers is DS-only (platform/nds), one function; the PC reads the same data.
  - The per-frame dual-screen behaviours (3D-15) come later as their own classes using the same API, not as
    branches inside these.
- Done when: tests for every recipe's layout and for refused custom recipes; all examples unchanged on DS
  and PC (2D-only recipe).

### 3D-2 Fixed-point 3D maths
- Read: core/math/ (fixed.h, vector2, transform2d), docs/cpp-reference.html entries list.
- Build: `Vector3`, `Basis`, `Transform3D`, `Quaternion` (Godot names and API), `Projection`,
  `AABB`, `Plane`; conversion to the hardware's 4x3 / 4x4 fx12 matrices; frustum planes. Tests.
- Done when: tests incl. compile-time ones; no float.

### 3D-3 Textures for 3D
- Depends: 3D-1. Read: render/texture.h, duality/tools art converter (dlscene --art-out), Nitro
  Engine's NEAlloc.c / NETexture.c as reference only.
- Build: a texture/palette VRAM allocator over the banks the plan gives (fixed pool, 4x4 rule:
  index data in slot 1); the art converter emits 3D formats (A3I5/A5I3 for translucency, 4/16/256
  colour, direct, 4x4) with power-of-two padding; import setting `"use": "3d"` or automatic by use.
  Asset report shows the 3D cost. Tests.
- Done when: tests for allocation, fragmentation, formats; converter output checked bit for bit.

### 3D-4 Geometry command lists on the DS
- Depends: 3D-1, 3D-2. Read: platform/display_state.h, platform/nds/platform.cpp (VBlank, DMA
  channels in use).
- Build: `GeometryList` (packed commands, built in frame memory), a raw `Gx` level; DMA submission
  to the FIFO, swap buffers, sort/depth mode, polygon/vertex counters into the resource monitor.
  A hand-coded spinning cube (test example `examples/cube`, code only).
- Done when: the cube in melonDS (owner checks); counters in the monitor; DMA channel use documented.

### 3D-5 PC renderer 1: the geometry engine (large: may take two sessions)
- Depends: 3D-4. Read: platform/pc/display_emulator.*, GBATEK 3D sections.
- Build: the PC consumes the same command list, modelled exactly (fixed point, the hardware's
  precision): matrix stacks, transforms, clipping, lighting, texture coordinate transforms,
  box/position tests -> the polygon list the renderer will fill; the same counts as the DS.
- Done when: tests against hand-worked results (clipping, lighting, packed commands).

### 3D-6 PC renderer 2: the rendering engine
- Depends: 3D-5, 3D-3. Build (scope: Decisions, "PC renderer"): polygon coverage by the hardware's
  rules, all 7 texture formats, Z/W depth, translucency and sorting, alpha test; interpolation
  precision approximate; per-line overflow counted and warned, not emulated; output as BG0 in the display emulator (blending with
  2D like the DS). The cube in `run pc`.
- Done when: the cube matches a melonDS screenshot within tolerance (pixel test from a saved
  reference); editor canvas still works.

### 3D-7 Nodes: Node3D, Camera3D, MeshInstance3D
- Depends: 3D-6. Read: nodes/object (registry, DL_TYPE), nodes/2d/node2d.*, nodes/tree/renderer,
  docs/scenes.html.
- Rule (3D-2): camera-relative rendering, R^-1 (p - c) (Decisions); bases rebuilt from position /
  rotation / scale, never accumulated.
- Build: registry property types (Vector3, Basis/rotation, Transform3D); `Node3D` (transform,
  visible, inherited), `Camera3D` (fov / ortho, near, far, current), `MeshInstance3D` with built-in
  primitive meshes generated at build (Box, Plane, Sphere, Cylinder); the 3D renderer walks the tree
  and builds the GeometryList; scene format bump; examples/cube as a scene file.
- Done when: the cube scene on DS and PC; tests for transforms and tree walk.

### 3D-8 2D drawn through 3D
- Depends: 3D-6 (3D-7 not needed). Read: nodes/tree/renderer, render/palette_tints.h,
  render/bitmap_sprites.h, architecture.md "Phase 15".
- Build: on a screen with the 3D role, drawn 2D nodes may become quads (automatic when OAM can't do
  it: tint, own alpha, size >64, own rotation, more than 128; per-node `drawAs`: Auto / Sprite /
  Quad); real `modulate` incl. overbright via vertex colour/highlight; z-order rules (3D is one BG
  priority); monitor shows which nodes became quads and why.
- Done when: showcase vignette: 300 tinted, rotating, translucent sprites at 60 fps on DS.

### 3D-9 Lights, materials, environment
- Depends: 3D-7. Build: `DirectionalLight3D` (up to 4, the hardware's), `StandardMaterial3D` subset
  (albedo colour/texture, vertex colours, transparency, shading Lambert/Toon/Highlight/Unshaded,
  cull mode, polygon ID, fog on/off, depth test equal); fog, edge colours, toon table, clear colour
  and rear plane on `ScreenEnvironment` (or a `WorldEnvironment`: decide).
- Done when: a lit, textured, fogged scene on DS and PC; PC renderer supports these (toon, fog,
  edge, AA may spill into 3D-10).

### 3D-9b Call lists: meshes sent from where they are (agreed 2026-12-03)
- Why: meshes are copied into the frame's list (3D-7's `appendPacked`); with 3D-9's texture coordinates the sphere is
  2284 words, so the 8192-word list holds about a quarter of the hardware's 6144 vertices, and the copy costs CPU time
  every frame. The usual DS way (libnds's `glCallList`) sends a prepared list by DMA straight from its own memory.
- Depends: 3D-9. Read: platform/geometry_list.h, platform/nds/platform.cpp (sendGeometry, DMA channel 3),
  platform/pc/geometry_engine.h, platform/pc/display_emulator.cpp (runGeometry), the monitor's list counters.
- Build: the list records a mesh as a reference (address, word count, its polygons / vertices), not a copy; the frame
  goes out as segments in order (own words, a mesh's words, own words, ...): on the DS one FIFO DMA per segment on
  channel 3, the CPU starting each when the last ends (it already waits during the send); on the PC the geometry
  engine runs the segments in order. Rules: mesh words in main RAM (ROM data is), never DTCM; a mesh written at run
  time flushed first (`DC_FlushRange`). Counters: list words (own) and words sent (with meshes). Built-in meshes as
  strips (shared vertices: about half the sphere). Remove the cube example's `DL_GEOMETRY_WORDS=16384`.
- Done when: the garden and Swarm on DS and PC with the default list; tests for segments (PC engine sees the same
  commands as a copied list) and the counters; time the send on a DS.

### 3D-10 PC renderer 3: the special passes
- Depends: 3D-6. Build: toon/highlight, edge marking, fog, antialias, rear plane (colour, bitmap +
  depth), shadow volumes. AA edge coverage approximate. Reference screenshots from melonDS per pass,
  compared with a tolerance.
- Done when: pixel tests per pass.

### 3D-11 Model converter
- Depends: 3D-7, 3D-3. Build: vendor cgltf; dlscene reads `models/NAME.glb|gltf` -> mesh resource
  (packed display lists per material, textures through the art path, materials), import settings
  (scale, axis, flat/smooth, which nodes), DS cost report (polygons, vertices, VRAM); `Mesh`
  property type; a glTF scene imports as an instanceable scene (Godot's way). Errors with reasons.
- Done when: a Blender-exported model on DS and PC; converter tests.

### 3D-12 Editor: the 3D viewport
- Depends: 3D-7 (3D-11 helps). Read: editor/canvas/ (PreviewScene, preview_platform), editor-plan.md.
- Build: a 3D view in the canvas (the PC renderer at DS size, scaled; plus an editor-only free
  camera at higher resolution if the renderer allows), orbit/fly navigation, selection by picking,
  "view through Camera3D", grid and axes.
- Done when: the cube scene browsed and selected in the editor.

### 3D-13 Editor: 3D editing
- Depends: 3D-12. Build: translate/rotate/scale gizmos in 3D, snapping; inspector for Vector3 /
  rotation (degrees); models in the FileSystem (preview, cost facts), drag a model into the scene;
  light/camera gizmos.
- Done when: a small level built in the editor without hand JSON.

### 3D-14 Skeletal animation
- Depends: 3D-11. Read: DSMA (github.com/AntonioND/dsma-library, library/dsma.c: the method, not
  copied; see Decisions).
- Part 1: data (`Skin` on a Mesh: bone names, slots; `Animation`: frames of model-space bone poses),
  pose maths (core/math, tested), `Skeleton3D` (pose, bone matrices into the list), `AnimationPlayer`
  (play, stop, speed, loop), renderer draws skinned surfaces; converter: glTF skins (inverse bind
  applied per vertex, vertices grouped by bone with restores) and animations (resampled); the
  model's scene gets the Skeleton3D and AnimationPlayer; a walking character made by a Blender
  script, examples/cube `walker` scene. Done when: it walks on the PC host (owner: DS).
- Part 2: crossfade (play with a blend time, two animations blended), `animationFinished` /
  `animationStarted` signals, `BoneAttachment3D`; editor: animations listed in the inspector,
  preview in the 3D view; docs/3d.html section, cpp-reference, architecture.md.
- Done when: an animated character walks on DS and PC.

### 3D-15 Dual-screen 3D by capture
- Depends: 3D-1, 3D-10. Read: nodes/tree SceneStage, Nitro Engine's NEGeneral.c dual-3D (reference).
- Build: recipes as plan choices: alternate frames (30 fps each) with the other screen shown from
  the capture as a bitmap layer, a bitmap-sprite grid, or HBlank DMA into bank I (keeps 2D on both
  engines); one 3D scene per screen via the two SceneTrees; transitions and echo still work; PC
  emulates the alternation.
- Done when: two 3D scenes, one per screen, on DS (owner) and PC.

### 3D-16 Capture tricks
- Depends: 3D-15. Build: render-to-texture (`SubViewport` + `ViewportTexture`: a 3D or composited
  frame captured into a bank, used as a texture next frame), multipass (twice the polygons at 30 fps),
  motion blur via capture blend; their bank costs in the plan.
- Done when: a TV-screen-in-the-scene demo and a multipass demo.

### 3D-17 Tests, culling, picking
- Depends: 3D-7. Build: hardware box-test culling per MeshInstance3D (automatic), position test,
  `Camera3D.projectRayOrigin/Normal` + touch picking (pick matrix + counters), depth sort of
  translucent models; budget warnings (polygons, vertices, per-line limit) in the monitor and the
  configuration warnings.
- Done when: tests (PC side) and a picking demo.

### 3D-18 Shadow volumes and special effects nodes
- Depends: 3D-10. Build: shadow volume support (a node or a material flag + polygon ID rules), edge
  marking per ID, rear-plane bitmap/depth as a node; documented recipes.
- Done when: a character casting a shadow volume on DS and PC.

### 3D-19 3D collision and bodies (two sessions)
- Depends: 3D-2, 3D-7. Read: architecture.md "Phase 12", nodes/2d physics, core/math/sweep.*.
- Build: fixed-point shapes (sphere, box, capsule, convex, mesh from a model), `Area3D`,
  `StaticBody3D`, `CharacterBody3D` (moveAndSlide, floor), `RayCast3D`, queries in PhysicsServer.
- Done when: tests; a character walking on an imported level.

### 3D-20 Showcase and a small 3D game
- Depends: most. Build: 3D vignettes in examples/showcase (one per trick) and a small game.
- Done when: played on DS by the owner.

## Order

3D-0, 1, 2, 3, 4, 5, 6, **8** (2D through 3D pays off early), 7, 9, **9b** (call lists), 10, 11, 12, 13, 14, 15, 16,
17, 18, 19, 20. Pieces with the same dependencies may swap if the owner prefers.
