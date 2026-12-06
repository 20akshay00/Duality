# dr_wav

Single-header WAV reader and writer by David Reid, https://github.com/mackron/dr_libs,
**public domain (Unlicense) or MIT No Attribution**, at the user's choice (`LICENSE`, also at the
end of the file).

- File: `dr_wav.h`, v0.14.7, from the repository's `master` branch
  (commit e381981afa52800b9a3864df548353ff67252fbc).
- SHA-256: b36c32661cfbbfb1cc0beb19f7a9d2567065e5a297f64172dcebfff59885f37b
- Used by: the sound converter (`duality/asset_pipeline/sound/sound_converter.cpp`; compiled in
  `duality/asset_pipeline/sound/sound_libraries.cpp`), which reads `.wav` effects (any common encoding) and
  writes the 16-bit WAVs it gives to `mmutil`. PC tools only, never in the ROM.

Unmodified.
