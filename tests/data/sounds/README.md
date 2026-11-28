# Test sounds

- `click.ogg`: `click_001.ogg` from Kenney's "Interface Sounds" pack (kenney.nl), CC0 (public
  domain). Mono, 44.1 kHz, about 0.1 s.
- `tone.mp3`: a 440 Hz sine, 0.3 s, stereo, 22.05 kHz, made with ffmpeg
  (`ffmpeg -f lavfi -i "sine=frequency=440:duration=0.3:sample_rate=22050" -ac 2 -b:a 32k tone.mp3`).
