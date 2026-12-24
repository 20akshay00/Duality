# 2D: what's left (2026-11-29)

2D is complete enough for games. This list gathers what was deferred or left open, so nothing is
lost while 3D is built. Each line points at where the detail lives (section names of docs/archive/architecture.md, archived 2026-12-22).
None of it blocks 3D. Remove an entry when it's done. Label wrapping and world text, sound panning, the
DSi cameras, and Unicode text are now pieces of docs/engine-pieces-plan.md (2026-12-24). Large maps and the scrolling list are now
pieces of docs/game-features-plan.md; rotated collision shapes were built in 13d (F7 checked them).

## Video

- **Image layers on BG0/BG1**: four parallax layers in mode 5 (text layers, 8bpp, extended
  palette slots 2/3, scrolling only). The work is listed in "Phase 15", "Deferred". Next of the
  deferred roles.
- **Large bitmap** (mode 6, main engine only, 512x1024 8bpp, banks A-D): for one-screen games.
- **16-colour tiles** on BG2/BG3: half the tile memory, a second art pipeline. Only when a game runs
  out of tiles.
- **16-bit (direct colour) bitmaps**: need more than one bank.
- **Overbright `modulate`** (>1): impossible with palettes; possible with 3D quads (see docs/3d-plan.md, piece 3D-8).
- **Maps larger than 512x512** (streaming the map with the camera); incremental ring-buffer window
  rebuild ("Phase 6", "Later").

## Text

- Multi-line text with wrapping; text in a sprite texture (world text); fonts from art files
  ("TODO: not yet designed", the text entry).
- **10b**: custom keyboard art (Aseprite tags and slices), PC keyboard typing.

## Physics

- Tile-map collision follow-ups ("Phase 12", "Later").

## Sound

- **Furnace music** (plan F1-F4 in "TODO: not yet designed").
- **7b**: MP3 effects.
- Chip sounds: in the resource monitor's Audio panel; panning ("Phase 17", "Not yet").
- Microphone: pitch detection; recordings in the monitor's Sound tab; 12-/16-bit samples ("Phase 18").
- `AudioStreamPlayer2D` (panning from screen x).

## Console

- DSi: bigger default scene / frame memory; RAM as a whole in the resource monitor ("The console: DS or DSi").
- DSi power button callback (a last chance to save; ARM7 code). Cameras (DSi only).
- Local wireless (DS to DS) and DSi Wi-Fi play from the editor (editor step 3h): each its own design.

## Games and checks

- **13e**: the platformer as a real game.
- **Owed on hardware / melonDS**: phase 15's bitmap sprites, 17-word line DMA, backdrop DMA,
  `setScreenPlan` relayout, Bitmap layers; sleep on a DSi.

## Editor

- Its known limitations are kept in docs/editor-plan.md, section 12. Left from the
  smaller-v1 list: change node type, script on an instance, multi/box select.

## Apps (engine stays a game engine; these help games too)

Rule: an app feature enters the engine only when a real program needs it, as a node or a reachable
lower-level call.

- **Scrolling list + D-pad focus**: scroll container, item list, focus moved by the D-pad. Needed by
  the launcher's library picker.
- **Unicode text** beyond Latin (banner titles are UTF-16, often Japanese); joins multi-line wrapping
  above. Needed by the launcher.
- **Card reads that don't stall the frame**: spread over frames or in the background. Needed by
  folder paging and image streaming.
- **Idle frame mode**: run logic only on input or a timer, to save battery. Needed by the launcher.
- Later, on demand only: text editing (cursor, selection), drag-scroll and long press, PNG/WAV/MP3
  decoded from the card, INI/JSON helpers. Out of scope: HTTP/TLS, undo/clipboard, document formats.
