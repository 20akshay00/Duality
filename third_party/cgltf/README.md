# cgltf

A single-file glTF 2.0 reader in C by Johannes Kuhlmann, https://github.com/jkuhlmann/cgltf,
**MIT licence** (`LICENSE`).

- Files: `cgltf.h` from release v1.15 (tag `v1.15`, 2025-02-09; archive SHA-256
  84e352092e5cd6aab7f66de62ddb66beb5e6f18d412ca9d12950d7a55bfef25a). `cgltf_write.h`, the tests and
  the fuzzer are not taken.
- SHA-256: `cgltf.h` e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec
- Used by: the model converter (`duality/asset_pipeline/models/model_converter.cpp`), which reads `models/*.glb` and
  `*.gltf` (docs/3d-plan.md, 3D-11). PC tools only, never in the ROM.
- Built as C (`cgltf.mk`, included by duality.mk, editor.mk and tools/test.mk).

Local changes: `cgltf.c` and `cgltf.mk` added (the implementation, compiled once; the build's list).
`cgltf.h` unmodified.
