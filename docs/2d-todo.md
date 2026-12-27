# 2D: what's left (2026-11-29)

2D is complete enough for games. This list gathers what was deferred or left open, so nothing is
lost while 3D is built. Each line points at where the detail lives (section names of docs/archive/architecture.md, archived 2026-12-22).
None of it blocks 3D. Remove an entry when it's done. The DSi cameras and Unicode text are pieces of
docs/engine-pieces-plan.md, and local wireless play is in docs/console-plan.md.

## Video

- **Image layers on BG0/BG1**: four parallax layers in mode 5 (text layers, 8bpp, extended
  palette slots 2/3, scrolling only). The work is listed in "Phase 15", "Deferred". Next of the
  deferred roles.
- **Large bitmap** (mode 6, main engine only, 512x1024 8bpp, banks A-D): for one-screen games.
- **16-colour tiles** on BG2/BG3: half the tile memory, a second art pipeline. Only when a game runs
  out of tiles.
- **16-bit (direct colour) bitmaps**: need more than one bank.
- **Overbright `modulate`** (>1): impossible with palettes; possible with 3D quads (see docs/3d-plan.md, piece 3D-8).

## Text

- Fonts from art files ("TODO: not yet designed", the text entry).
- **10b**: custom keyboard art (Aseprite tags and slices), PC keyboard typing.

## Physics

- Tile-map collision follow-ups ("Phase 12", "Later").

## Sound

- **Furnace music** (plan F1-F4 in "TODO: not yet designed").
- **7b**: MP3 effects.
- Chip sounds: in the resource monitor's Audio panel ("Phase 17", "Not yet").
- Microphone: pitch detection; recordings in the monitor's Sound tab; 12-/16-bit samples ("Phase 18").

## Console

- DSi: bigger default scene / frame memory; RAM as a whole in the resource monitor ("The console: DS or DSi").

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

- **Unicode text** beyond Latin (banner titles are UTF-16, often Japanese); joins multi-line wrapping
  above. Needed by the launcher.
- **Card reads that don't stall the frame**: spread over frames or in the background. Needed by
  folder paging and image streaming.
- Later, on demand only: text editing (cursor, selection), drag-scroll and long press, PNG/WAV/MP3
  decoded from the card, INI/JSON helpers. Out of scope: HTTP/TLS, undo/clipboard, document formats.
