# Credits

duality is released under the [MIT License](LICENSE). It stands on the work of the projects below.
Vendored code lives in `third_party/<name>/`, each with its own licence file and a README giving the
version, source and any local changes.

## In the game

Code that ends up in a ROM, or in the PC host that runs the game.

| Project | Author | Used for | Licence |
|---|---|---|---|
| [BlocksDS](https://github.com/blocksds/sdk) and its libnds | Antonio Niño Díaz and contributors | DS toolchain and hardware library | zlib / MIT-style (per component) |
| [BlocksDS ARM7 core](https://github.com/blocksds/sdk) | Michael Noland, Jason Rogers, Dave Murphy, Antonio Niño Díaz | The ARM7 program of `DSI_SYSTEM := 1` builds, altered (`third_party/blocksds_arm7/`, v2.0.1) | zlib |
| [inkcpp](https://github.com/JBenda/inkcpp) | Julian Benda, Brook Jensen | Playing ink stories (dialogue) on the DS and the PC host; its compiler is `tools/dlstory` (`third_party/inkcpp/`, commit a9251cf) | MIT |
| [Maxmod](https://github.com/blocksds/maxmod) | Mukunda Johnson, Antonio Niño Díaz and contributors | Sound and music: BlocksDS's `libmm9` and ARM7 program on the DS; a headless player in the PC host (`third_party/maxmod/`, v1.25.0) | ISC |
| [Ark Pixel](https://github.com/TakWolf/ark-pixel-font) | TakWolf | The default `Label` fonts (`third_party/ark-pixel-font/`) | SIL OFL 1.1 |
| [font8x8](https://github.com/dhepper/font8x8) | Daniel Hepper, after IBM's VGA font via Marcel Sondaar | Debug text and the PC host's overlays (`third_party/font8x8/`) | Public domain |
| [SDL3](https://libsdl.org) | Sam Lantinga and contributors | The PC host's window, input and timer (system package, not vendored) | zlib |

## In the tools

PC-only code: the converters, the editor and the resource monitor. None of it is in a ROM.

| Project | Author | Used for | Licence |
|---|---|---|---|
| [inklecate](https://github.com/inkle/ink) | inkle | Compiling a game's `.ink` stories to JSON (`toolchain/inklecate/`, v1.1.1, in the full zips, not in git: `tools/toolchain/inklecate.sh`) | MIT |
| [SDL3](https://libsdl.org) | Sam Lantinga and contributors | Windows, input and sound for the editor and the PC host (`third_party/sdl3/`, 3.4.22, linked statically on Linux; the system's elsewhere) | zlib |
| [Dear ImGui](https://github.com/ocornut/imgui) | Omar Cornut and contributors | The editor and the resource monitor (`third_party/imgui/`, v1.93.0 docking) | MIT |
| [ImGuiColorTextEdit](https://github.com/BalazsJako/ImGuiColorTextEdit) | BalazsJako | Editing ink stories in the editor's Story panel (`third_party/imgui_color_text_edit/`, commit ca2f9f1) | MIT |
| [IBM Plex](https://github.com/IBM/plex) Sans and Mono | IBM | The tools' interface type and the docs site's text and code (`third_party/ibm-plex/`, Sans 1.1.0, Mono 2.5.0) | SIL OFL 1.1 |
| [nlohmann/json](https://github.com/nlohmann/json) | Niels Lohmann | Reading scene files (`third_party/nlohmann/`, v3.11.3) | MIT |
| [cute_aseprite](https://github.com/RandyGaul/cute_headers) | Randy Gaul | Reading Aseprite files in the art converter (`third_party/cute_aseprite/`, v1.04) | zlib or public domain |
| [LodePNG](https://github.com/lvandeve/lodepng) | Lode Vandevenne | Reading and writing PNG images (`third_party/lodepng/`, 20261102) | zlib |
| [ptexconv](https://github.com/Garhoogin/ptexconv) | Garhoogin | Colour reduction and 4x4-compressed texture encoding in the 3D texture converter (`third_party/ptexconv/`, 1.7.2.0, conversion core only) | BSD 2-Clause |
| [cgltf](https://github.com/jkuhlmann/cgltf) | Johannes Kuhlmann | Reading glTF models in the model converter (`third_party/cgltf/`, v1.15) | MIT |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | Arseny Kapoulkine | Triangle strips for models in the model converter (`third_party/meshoptimizer/`, v1.3, stripifier only) | MIT |
| [stb_vorbis](https://github.com/nothings/stb) | Sean Barrett | Decoding OGG files in the sound converter (`third_party/stb_vorbis/`, v1.25) | MIT or public domain |
| [dr_wav](https://github.com/mackron/dr_libs) | David Reid | Reading and writing WAV files in the sound converter (`third_party/dr_wav/`, v0.14.7) | Public domain or MIT-0 |
| [dr_mp3](https://github.com/mackron/dr_libs) | David Reid, core from minimp3 by lieff | Reading MP3 files in the sound converter (`third_party/dr_mp3/`, v0.7.5) | Public domain or MIT-0 |

## Referenced

Projects read for ideas. No code was copied from them; duality's versions are its own, adapted to
its architecture.

| Project | What was taken, and how it was adapted |
|---|---|
| [Godot](https://godotengine.org) | The engine's shape: nodes, scenes, signals, tweens, and node, method and maths type names. Re-implemented in fixed-point C++ for the DS, without a scripting VM; the editor follows Godot's layout |
| *Real-Time Collision Detection* by Christer Ericson (2005) | The nearest points between two segments (section 5.1.9), used by the 3D push-out (`core/math/geometry/segment_push_out.cpp`); written again in fixed point, with the products kept in 64 bits |
| [Nitro Engine](https://github.com/AntonioND/nitro-engine) by Antonio Niño Díaz | Its three ways of showing 3D on both screens (dual 3D, framebuffer, HBlank DMA) are the model for the dual-screen VRAM bank recipes R5-R7 ([docs/learning/3d.html](docs/learning/3d.html)), recast as data in duality's recipe tables. The built one, `"3DDual"` (3D-15), takes its HBlank DMA mode's one-line copy into bank I and drops the swap of the engines' screens: our own code (`platform/nds/platform.cpp`, `hardware_probes/dual_3d`) |
| [DSMA](https://github.com/AntonioND/dsma-library) by Antonio Niño Díaz | Its method for skeletal animation: vertices stored in their bone's space and grouped by bone, one matrix stack slot per bone, poses as model-space position + quaternion blended linearly between samples. Our version puts the bone matrices in the frame's command list (so the PC host and the editor draw them too), writes the model from glTF, and is our own code ([duality/render/3d/bone_pose.h](duality/render/3d/bone_pose.h)) |
| [Recast](https://github.com/recastnavigation/recastnavigation) by Mikko Mononen | How its navigation mesh baker finds walkable ground: a height per cell, a test for room above it, and walls grown by the agent's radius. Our bake (G12b, `asset_pipeline/navigation/navigation_baker.cpp`) keeps a grid instead of building a mesh, and asks the engine's own physics (a ray down per cell, a capsule and a ball tested against the static bodies) |
| [StarDust-DS](https://github.com/Yackerw/StarDust-DS) by Yackerw | Its multipass rendering is the idea behind bank recipe R8 (more polygons at 30 fps) |
| [Doom](https://github.com/id-Software/DOOM) by id Software (`d_net.c`) | How lockstep play recovers from lost packets: each side repeats what the other hasn't acknowledged, and a frame runs only once every player's input for it is here. Our exchange ([duality/nodes/lockstep/input_exchange.h](duality/nodes/lockstep/input_exchange.h)) goes through a host, as the DS's radio does, and is our own code |
| "1500 Archers on a 28.8" by Paul Bettner and Mark Terrano (2001) | Input used a fixed number of frames after it is read, because steady latency matters more than low latency, and checksums of the game state to find consoles that differ |
| [dswifi](https://github.com/blocksds/dswifi) (BlocksDS) | The shape of its local multiplayer mode (one host, up to 15 clients, a packet out and a reply from each) and its packet sizes, which the PC's stand-in follows ([duality/platform/pc/local_link/udp_link.h](duality/platform/pc/local_link/udp_link.h)). Our own code |
| [GBATEK](https://problemkaputt.de/gbatek.htm) by Martin Korth | The hardware reference behind the platform layer and the PC host's model of the DS |
| [TWiLight Menu++](https://github.com/DS-Homebrew/TWiLightMenu) by the DS-Homebrew team | How it restarts a DSi into a file through Unlaunch (the autoload block at 0x02000800 and its CRC, then a warm reset), the model for `os::rebootInto` ([duality/platform/unlaunch_autoload.h](duality/platform/unlaunch_autoload.h)). Our own code |
| [nds-bootloader](https://github.com/devkitPro/nds-bootloader) and [nds-hb-menu](https://github.com/devkitPro/nds-hb-menu) by Michael Chisholm (Chishm), Dave Murphy (WinterMute) and others | The loader's header layout (file cluster, argv, DSi flags) and the bootstub's copy size, so dlrun can point the loader TWiLight Menu++ left in RAM at a received build ([duality/platform/nds/remote/resident_loader.h](duality/platform/nds/remote/resident_loader.h)). No loader code is included |
| [Nintendo DS Architecture](https://www.copetti.org/writings/consoles/nintendo-ds) by Rodrigo Copetti | An overview of the hardware, read while learning it; no code |
| [Homebrew guide for the DS](https://osdl.sourceforge.net/main/documentation/misc/nintendo-DS/homebrew-guide/HomebrewForDS.html) (OSDL) | A guide to the homebrew toolchain and scene, read while starting out; no code |
| [melonDS](https://melonds.kuribo64.net) | Reference screenshots that the PC host's 3D renderer is tested against |

## Assets

Sounds in the examples and tests are CC0 and credited even though that isn't required:

- Effects and jingles by [Kenney](https://kenney.nl): "Digital Audio", "Music Jingles", "Interface Sounds". The walkthrough [docs/learning/sound.html](docs/learning/sound.html) embeds five of them.
- "Dark 8bit song" by sauer2, from [OpenGameArt](https://opengameart.org/content/dark-8bit-song).

See [examples/catcher/sounds/README.md](examples/catcher/sounds/README.md).

The Falling Catch tutorial's font is [Alagard](https://opengameart.org/content/pixel-fonts-by-pix3m) by Hewett Tsoi (Pix3M), [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), converted to BDF. See [tutorials/falling_catch/fonts/README.md](tutorials/falling_catch/fonts/README.md).
