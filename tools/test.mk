# Incremental build of the PC test program (run through tools/test.sh).
#
# Every engine source EXCEPT the platform folders (platform/nds, platform/pc),
# plus tests/, compiled with an ordinary PC compiler; one object per source,
# rebuilt only when it or a header it includes changes (-MMD). The exclusion
# doubles as a tripwire: engine code outside platform/ that includes DS-only
# headers breaks this build.
#
# One exception: the PC host's DisplayEmulator (platform/pc/display_emulator.cpp)
# is SDL-free on purpose, so its drawing can be tested pixel by pixel. Also the
# editor's document layer (editor/document: no SDL, no ImGui) and the canvas's view maths
# (editor/canvas/canvas_view.cpp), the logo (editor/app/editor_logo.cpp), the Output panel's highlighting (editor/app/log_highlight.cpp), shape geometry (editor/canvas/gizmos/shape_geometry.cpp), the
# type catalog and the script templates (editor/project/), tested in tests/editor/.

HOST_CXX ?= g++

# Undefined-behaviour checks (UBSan) compiled in, trap mode: a failed check executes an
# illegal instruction at the faulty line (no runtime library needed; gdb shows where).
UBSAN    := -fsanitize=undefined -fsanitize-undefined-trap-on-error
OUT      := build/tests

SRCS := $(shell find duality -name '*.cpp' -not -path 'duality/platform/nds/*' \
                                            -not -path 'duality/platform/pc/*') \
        duality/platform/pc/display_emulator.cpp \
        $(shell find editor/document -name '*.cpp') \
        editor/app/editor_logo.cpp editor/app/log_highlight.cpp \
        editor/canvas/canvas_view.cpp editor/canvas/gizmos/shape_geometry.cpp editor/canvas/json_tokens.cpp \
        editor/project/type_catalog.cpp editor/project/script_template.cpp editor/project/property_label.cpp \
        editor/project/project_files.cpp editor/project/asset_report.cpp editor/project/file_import.cpp editor/project/build_problems.cpp editor/project/signal_connections.cpp editor/project/project_watcher.cpp editor/project/file_operations.cpp \
        $(shell find tests -name '*.cpp')
OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(SRCS))

CXXFLAGS := -std=c++20 -O1 -g -Wall -Wextra -I. $(UBSAN)

# -static: the test program carries its own C++ runtime, so it runs without
# the compiler's DLLs on PATH.
$(OUT)/host_tests.exe: $(OBJS)
	@echo "  LD      $@"
	@$(HOST_CXX) -static -o $@ $(OBJS)

$(OUT)/obj/%.o: %.cpp
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

-include $(OBJS:.o=.d)
