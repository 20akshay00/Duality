# cgltf (README.md), the model converter's glTF reader, built as C by every program that links
# duality/asset_pipeline: the tests (tools/test.mk), the editor (editor.mk), dlscene and the PC host
# (duality.mk). Each includes this file with CGLTF_ROOT set to the duality folder ("." or
# $(DUALITY)); its .c rule compiles CGLTF_SRCS with CGLTF_CFLAGS.
#
# Vendored code is compiled as it is: no warnings, no UBSan.

CGLTF_SRCS   := $(CGLTF_ROOT)/third_party/cgltf/cgltf.c
CGLTF_CFLAGS := -std=gnu2x -O2 -w
