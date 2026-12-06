# ptexconv's texture conversion core (README.md), built as C by every program that links
# duality/asset_pipeline: the tests (tools/test.mk), the editor (editor.mk), dlscene and the PC host
# (duality.mk). Each includes this file with PTEXCONV_ROOT set to the duality folder ("." or
# $(DUALITY)) and compiles PTEXCONV_SRCS with PTEXCONV_CFLAGS.
#
# Vendored code is compiled as it is: no warnings, no UBSan.

PTEXCONV_SRCS   := $(addprefix $(PTEXCONV_ROOT)/third_party/ptexconv/src/,texconv.c texture.c isplt.c color.c)
PTEXCONV_CFLAGS := -std=gnu2x -O2 -w
