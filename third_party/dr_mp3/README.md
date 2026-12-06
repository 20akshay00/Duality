# dr_mp3

Single-header MP3 decoder by David Reid, https://github.com/mackron/dr_libs,
**public domain (Unlicense) or MIT No Attribution**, at the user's choice (`LICENSE`, also at the
end of the file). Its decoding core is based on minimp3 (lieff, CC0).

- File: `dr_mp3.h`, v0.7.5 (marked UNRELEASED in the file), from the same commit as `dr_wav.h`
  (e381981afa52800b9a3864df548353ff67252fbc).
- SHA-256: bd539c0cafee96a73b6075607aa3caae375ca1eda7eeb8479b87b33b16212570
- Used by: the sound converter (`duality/asset_pipeline/sound/sound_converter.cpp`; compiled in
  `duality/asset_pipeline/sound/sound_libraries.cpp`), which reads `.mp3` recordings (streamed music and
  effects). PC tools only, never in the ROM.

Unmodified.
