# Incremental build of the PC test program (run through tools/test.sh).
#
# Every engine source EXCEPT the platform folders (platform/nds, platform/pc),
# plus tests/, compiled with an ordinary PC compiler; one object per source,
# rebuilt only when it or a header it includes changes (-MMD). The exclusion
# doubles as a tripwire: engine code outside platform/ that includes DS-only
# headers breaks this build.
#
# The exceptions: the PC's models of the DS hardware (platform/pc/ds_display/: the display
# emulator and the 3D geometry and rendering engines; platform/pc/ds_sound/: the tone channels;
# platform/pc/input_script/: the replay recorder; platform/pc/local_link/: local wireless over UDP)
# are SDL-free on purpose, so their results can be tested sample by sample and pixel by pixel.
# duality/pc_tools/ (the PC host's monitor, scene reloading) is left out like platform/pc, except
# node_values.cpp (--print's text) and remote_answers.cpp (the Remote tree's answers), plain C++. Also the
# editor's document layer (editor/document: no SDL, no ImGui) and the canvas's view maths
# (editor/canvas/view_2d/canvas_view.cpp), the logo (editor/widgets/editor_logo.cpp), the Output panel's highlighting and log file (editor/output_log/log_highlight.cpp, log_file.cpp), shape geometry (editor/canvas/view_2d/gizmos/shape_geometry.cpp), the
# type catalog and the script templates (editor/project/), tested in tests/editor/.

HOST_CXX ?= g++
# The C++ runtime linked in, so a program runs without the compiler's DLLs; Apple's clang has no
# such option (macOS has one C++ runtime).
STATIC_RUNTIME := $(if $(filter Darwin,$(shell uname -s 2>/dev/null)),,-static-libgcc -static-libstdc++)

# Undefined-behaviour checks (UBSan) compiled in, trap mode: a failed check executes an
# illegal instruction at the faulty line (no runtime library needed; gdb shows where).
UBSAN    := -fsanitize=undefined -fsanitize-undefined-trap-on-error
OUT      := build/tests

SRCS := $(shell find duality -name '*.cpp' -not -path 'duality/platform/nds/*' \
                                            -not -path 'duality/platform/pc/*' -not -path 'duality/pc_tools/*') \
        $(wildcard duality/platform/pc/ds_display/*.cpp duality/platform/pc/ds_sound/*.cpp duality/platform/pc/input_script/*.cpp duality/platform/pc/local_link/*.cpp duality/platform/pc/exact_case_path.cpp duality/platform/pc/crash_report/crash_text.cpp duality/platform/pc/crash_report/crash_report.cpp) \
        duality/pc_tools/node_values.cpp duality/pc_tools/remote_answers.cpp \
        $(shell find editor/document -name '*.cpp') \
        editor/widgets/editor_logo.cpp editor/widgets/toolbar_help.cpp editor/output_log/log_highlight.cpp editor/output_log/log_file.cpp editor/output_log/crash_report_folder.cpp \
        editor/canvas/view_2d/canvas_view.cpp editor/canvas/view_3d/orbit_camera.cpp editor/canvas/view_3d/transform_gizmo_3d.cpp editor/canvas/view_3d/view_3d_renderer.cpp editor/canvas/view_3d/view_grid.cpp editor/canvas/view_3d/collision_shape_lines.cpp editor/canvas/view_2d/gizmos/shape_geometry.cpp editor/canvas/source_tab/json_tokens.cpp \
        editor/project/node_types/type_catalog.cpp editor/project/node_types/asset_loader.cpp editor/project/node_types/project_assets.cpp editor/canvas/preview/preview_scene.cpp editor/project/node_types/script_template.cpp editor/project/node_types/picture_node.cpp editor/project/node_types/property_label.cpp editor/project/node_types/material_fields.cpp \
        editor/project/game_folder/project_files.cpp editor/project/game_folder/editor_project.cpp editor/project/game_folder/asset_report.cpp editor/project/game_folder/file_import.cpp editor/project/game_folder/view_templates.cpp editor/project/builds/build_problems.cpp editor/project/builds/engine_compile_progress.cpp editor/project/builds/build_command.cpp editor/project/builds/toolchain_finder.cpp editor/project/builds/emulator_command.cpp editor/project/builds/remote_scene.cpp editor/project/node_types/signal_connections.cpp editor/project/game_folder/project_watcher.cpp editor/project/game_folder/file_operations.cpp editor/project/game_folder/material_text.cpp editor/project/project_list/project_list.cpp editor/project/project_list/new_game.cpp \
        editor/project/stories/story_outline.cpp editor/project/stories/story_playthrough.cpp editor/project/stories/registered_item_table.cpp editor/project/stories/registered_flag_table.cpp editor/project/strings/string_sheet.cpp editor/project/strings/key_rename.cpp editor/panels/story/ink_tokens.cpp \
        dsi_link/send/watch_stream.cpp dsi_link/send/dsi_choice.cpp dsi_link/send/frames_history.cpp \
        $(shell find tests -name '*.cpp' -not -path 'tests/dldoc/*')
OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(SRCS))
# ptexconv (C), the 3D texture converter's encoder (third_party/ptexconv/README.md).
PTEXCONV_ROOT := .
include third_party/ptexconv/ptexconv.mk
# cgltf (C) and meshoptimizer (C++), the model converter's glTF reader and strips (their READMEs).
CGLTF_ROOT := .
include third_party/cgltf/cgltf.mk
MESHOPT_ROOT := .
include third_party/meshoptimizer/meshoptimizer.mk
# inkcpp (C++), the runtime that plays ink stories, and dlstory, which compiles the test stories
# (tests/data/dialogue/NAME.ink.json, inklecate's output, kept in git: the tests don't need inklecate).
INKCPP_ROOT := .
include third_party/inkcpp/inkcpp.mk
EXE_SUFFIX    := $(if $(filter Windows_NT,$(OS)),.exe,)
DLSTORY       := build/tools/dlstory$(EXE_SUFFIX)
TEST_STORIES  := $(patsubst tests/data/dialogue/%.ink.json,$(OUT)/dialogue/%.bin,$(wildcard tests/data/dialogue/*.ink.json))
HOST_CC ?= gcc
OBJS    += $(patsubst %.c,$(OUT)/obj/%.c.o,$(PTEXCONV_SRCS) $(CGLTF_SRCS)) \
           $(patsubst %.cpp,$(OUT)/obj/%.o,$(MESHOPT_SRCS) $(INKCPP_SRCS))

# The docs reader's tests (tests/dldoc) are a second program: they link libclang, a DLL,
# which the static test program can't. Built only where libclang is installed.
DLDOC_TEST_SRCS := tests/main.cpp duality/asset_pipeline/source_code/doc_extractor.cpp tools/dldoc/declaration_reader.cpp \
                   $(shell find tests/dldoc -name '*.cpp')
DLDOC_TEST_OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(DLDOC_TEST_SRCS))
HAS_LIBCLANG    := $(shell $(HOST_CXX) -std=c++20 -fsyntax-only tools/dldoc/has_libclang.cpp 2>/dev/null && echo 1)

CXXFLAGS := -std=c++20 -O1 -g -Wall -Wextra -I. $(UBSAN) $(INKCPP_INCLUDES)

all: $(OUT)/host_tests.exe $(if $(HAS_LIBCLANG),$(OUT)/dldoc_tests.exe) $(TEST_STORIES)

# -static (Windows only; macOS cannot link it): the test program carries its own C++ runtime, so it runs without
# the compiler's DLLs on PATH.
$(OUT)/host_tests.exe: $(OBJS)
	@echo "  LD      $@"
	@# The objects in a response file: on the command line they pass Windows' 32 KB limit.
	$(file >$@.objects,$(OBJS))
	@$(HOST_CXX) $(if $(filter Windows_NT,$(OS)),-static,) -o $@ @$@.objects $(if $(filter Windows_NT,$(OS)),-lws2_32)

$(OUT)/dldoc_tests.exe: $(DLDOC_TEST_OBJS)
	@echo "  LD      $@"
	@$(HOST_CXX) -o $@ $(DLDOC_TEST_OBJS) -lclang $(STATIC_RUNTIME)

# (More specific than the rule below: vendored C++ without the warnings and UBSan.)
$(OUT)/obj/third_party/meshoptimizer/%.o: third_party/meshoptimizer/%.cpp
	@echo "  CXX     [meshoptimizer] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(MESHOPT_CXXFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/obj/third_party/inkcpp/%.o: third_party/inkcpp/%.cpp
	@echo "  CXX     [inkcpp] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(INKCPP_FLAGS) -g -MMD -MP -c -o $@ $<

$(OUT)/dialogue/%.bin: tests/data/dialogue/%.ink.json $(DLSTORY)
	@echo "  DLSTORY $<"
	@mkdir -p $(@D)
	@$(DLSTORY) $< $@

# The same program duality.mk builds for games.
DLSTORY_SRCS := tools/dlstory/main.cpp duality/asset_pipeline/fonts/markup_baker.cpp duality/asset_pipeline/fonts/latin1_text.cpp \
                duality/asset_pipeline/project/color_text.cpp
$(DLSTORY): $(DLSTORY_SRCS) duality/render/text/markup_codes.h $(INKCPP_COMPILER_SRCS)
	@echo "  LD      $@"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(INKCPP_COMPILER_FLAGS) -I. $(if $(filter Windows_NT,$(OS)),-static,) -o $@ $(DLSTORY_SRCS) $(INKCPP_COMPILER_SRCS)

$(OUT)/obj/%.o: %.cpp
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/obj/%.c.o: %.c
	@echo "  CC      $<"
	@mkdir -p $(@D)
	@$(HOST_CC) $(PTEXCONV_CFLAGS) -MMD -MP -c -o $@ $<

-include $(OBJS:.o=.d) $(DLDOC_TEST_OBJS:.o=.d)
