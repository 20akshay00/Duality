# meshoptimizer (stripifier)

Mesh optimisation library by Arseny Kapoulkine, https://github.com/zeux/meshoptimizer,
**MIT licence** (`LICENSE.md`).

- Files: from `src/` of release v1.3 (tag `v1.3`, 2026-09-25; archive SHA-256
  ca4f47d451201593904b9e3067fa54b65db94bc34ab5173864950862b748a145): `meshoptimizer.h`,
  `stripifier.cpp` (triangle strips), `vcacheoptimizer.cpp` (triangle order before stripifying),
  `indexgenerator.cpp` (shared vertices found), `allocator.cpp`. The simplifier, the codecs, the
  meshlet code, gltfpack and the JavaScript build are not taken.
- SHA-256:
  - `src/allocator.cpp`: d2cc48691fe2f4c6d097bf7a766389cfb7f83ca14a5f747e3944332656d02254
  - `src/indexgenerator.cpp`: f362cdcd8af10016333bf699347a9364335987f413f061e5b7e8cafe3b498948
  - `src/meshoptimizer.h`: e3688ef553f603391747895a5c221ef1528574cc7f8173782417a96cb531f61b
  - `src/stripifier.cpp`: e653e6be3a9b821016a1f6a90b756b971422f1246ebd03e60b478251a288bfd4
  - `src/vcacheoptimizer.cpp`: 618429ef4db8ab9b16fde4e73dcf425d89452acbf103085478bc8b1761fa6689
- Used by: the model converter (`duality/asset_pipeline/models/model_converter.cpp`) to turn a model's triangles
  into triangle strips for the DS (docs/3d-plan.md, 3D-11). PC tools only, never in the ROM.
- Built with `meshoptimizer.mk` (included by duality.mk, editor.mk and tools/test.mk).

Local changes: `meshoptimizer.mk` added. Code unmodified.
