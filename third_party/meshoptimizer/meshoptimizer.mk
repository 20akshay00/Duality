# meshoptimizer (README.md), the model converter's triangle stripifier, built as C++ by every
# program that links duality/asset_pipeline: the tests (tools/test.mk), the editor (editor.mk), dlscene
# and the PC host (duality.mk). Each includes this file with MESHOPT_ROOT set to the duality
# folder ("." or $(DUALITY)) and compiles MESHOPT_SRCS with MESHOPT_CXXFLAGS.
#
# Vendored code is compiled as it is: no warnings, no UBSan.

MESHOPT_SRCS     := $(addprefix $(MESHOPT_ROOT)/third_party/meshoptimizer/src/,\
                      stripifier.cpp vcacheoptimizer.cpp indexgenerator.cpp allocator.cpp)
MESHOPT_CXXFLAGS := -std=c++20 -O2 -w
