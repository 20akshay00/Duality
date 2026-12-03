# IBM Plex

Typeface by IBM (Mike Abbink, Bold Monday), https://github.com/IBM/plex,
**SIL Open Font License 1.1** (`OFL.txt`). Copyright 2017 IBM Corp., with Reserved Font
Name "Plex": a modified version may not use it.

- IBM Plex Sans 1.1.0: GitHub release `@ibm/plex-sans@1.1.0`, asset `ibm-plex-sans.zip`
  (SHA-256 fb365d910566e6d199cc2c15579a7dd9a267128e18431a394ed81f1970c69200), files
  `fonts/complete/ttf/IBMPlexSans-{Regular,SemiBold}.ttf`.
- IBM Plex Mono 2.5.0: GitHub release `@ibm/plex-mono@2.5.0`, asset `ibm-plex-mono.zip`
  (SHA-256 6d23f01257663d8cc49a0d64c22ced630b79e0e2a0ac08a0da86e9a38bbc481c), file
  `fonts/complete/ttf/IBMPlexMono-Regular.ttf`.
- File hashes (SHA-256, unmodified):
  - `IBMPlexSans-Regular.ttf` 975dcda37d80f038dcd143c22e33ca2d97a0cc5a929aace1c749153b0fe1afa5
  - `IBMPlexSans-SemiBold.ttf` a20caf8286023a6a7a85e40b1d2a4ae9fc3e3b1f9eda8f4c542dd4986af67bb1
  - `IBMPlexMono-Regular.ttf` 7c6fbddca4b700be918f5f6183d9bd4464fa427fe435f0b480d77fe2bb8c5a43
- `web/`: the same releases' web fonts, `fonts/complete/woff2/` (every glyph, not the Latin-1
  split), unmodified: Sans Regular, Italic, SemiBold, Bold, BoldItalic; Mono Regular, Italic, Bold.
  SHA-256:
  - `IBMPlexSans-Regular.woff2` ba711a3085ff9f27440b6b9c4550cfc47c97bf36591d5da958b975bb3add8c1a
  - `IBMPlexSans-Italic.woff2` 13284fab1821ba6e3652c1580fcf2bbfd8c9309520c69b3d1224dab40b37c597
  - `IBMPlexSans-SemiBold.woff2` f78048030eab62e860efa39a0df79e2e5581bf122eb95b9bc42c0b8a4988d205
  - `IBMPlexSans-Bold.woff2` fa7130d854a660b39a7fc9e6e0f2dc23dba5f1346e2adea3e1fe37b6d884133d
  - `IBMPlexSans-BoldItalic.woff2` 73d57000ee0fa7d6e1dd3a9fe5901c2d7c71904af9a935dbbc1d44abc9574c1f
  - `IBMPlexMono-Regular.woff2` ba204497f16b6d334cee9d1e963a831b73e3a56e1d6300a8489d18df7214b350
  - `IBMPlexMono-Italic.woff2` 2024bf2b08027dcd6d09091385756e327744bbe26b782c411381dffc40ffc622
  - `IBMPlexMono-Bold.woff2` ea576f38d05cc44cca48c45314984beb8cc1d2b886f58e1dce99f15dc344eb1d
- `OFL.txt`: the licence file from the archives (identical in both).
- Used by: the tools' interface (the editor's visual identity, docs/editor-identity.html): the
  PC host's resource monitor compiles the three files into the program with `#embed`
  (`duality/platform/pc/monitor/monitor_style.cpp`). PC only, never in a ROM.
- And by the docs site's text and code (`web/`): `site/conf.py` copies the folder into the built
  site's `_static/fonts/` with `OFL.txt` beside it; `site/_static/site.css` declares the faces.
