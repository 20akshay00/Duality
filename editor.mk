# editor.mk: the duality editor (docs/editor-plan.md, section 7).
#
#   make -f editor.mk          -> build/editor/duality-editor(.exe)
#   make -f editor.mk PROFILE=release -> build/editor-release/ (the release zips' editor; see PROFILE below)
#   make -f editor.mk clean
#
# Windows: tools\editor.cmd builds and runs it (`editor [GAME_FOLDER]`, `editor build`).
# Linux / macOS: make -f editor.mk, with g++ or clang (C++20). SDL3: third_party/sdl3/sdl3.mk.
#
# Sources: editor/ (the program), the engine's PC tools it uses (duality/asset_pipeline: scene
# files, project files), the tools' visual identity (pc_tools/monitor/monitor_style),
# and Dear ImGui. Editor code is compiled with UBSan like the PC host; ImGui with its
# own flags (no UBSan, no warnings), as for the PC host.

HOST_CXX   ?= g++
# The C++ runtime linked in, so a program runs without the compiler's DLLs; Apple's clang has no
# such option (macOS has one C++ runtime).
STATIC_RUNTIME := $(if $(filter Darwin,$(shell uname -s 2>/dev/null)),,-static-libgcc -static-libstdc++)
# How the editor is compiled:
#   PROFILE=development  (the default) -O1, debug info and UBSan traps: catches bugs while working on duality
#   PROFILE=debug        (or DEBUG=1) -O0 -g3: gdb steps through the source line by line
#   PROFILE=release      -O2 without UBSan, in build/editor-release/: what the release zips carry, stripped
#                        of its debug info by tools/package_release.sh
DEBUG      ?= 0
PROFILE    ?= $(if $(filter 1,$(DEBUG)),debug,development)
ifeq ($(PROFILE),development)
    OPT    := -O1 -g
    UBSAN  := -fsanitize=undefined -fsanitize-undefined-trap-on-error
    OUT    := build/editor
else ifeq ($(PROFILE),debug)
    OPT    := -O0 -g3
    UBSAN  := -fsanitize=undefined -fsanitize-undefined-trap-on-error
    OUT    := build/editor
else ifeq ($(PROFILE),release)
    OPT    := -O2 -g
    UBSAN  :=
    OUT    := build/editor-release
else
    $(error editor.mk: PROFILE is development, debug or release, not "$(PROFILE)")
endif
EXE_SUFFIX := $(if $(filter Windows_NT,$(OS)),.exe,)
EXE        := $(OUT)/duality-editor$(EXE_SUFFIX)

# SDL3: built from third_party/sdl3 and linked statically on Linux, the system's elsewhere (sdl3.mk).
SDL3_ROOT := .
include third_party/sdl3/sdl3.mk
ifneq ($(MAKECMDGOALS),clean)
    SDL_CFLAGS := $(SDL3_CFLAGS)
    SDL_LIBS   := $(SDL3_LIBS)
    # Windows: shell32 for the recycle bin (editor/project/game_folder/recycle_bin.cpp), dwmapi for the dark
    # title bar (editor/app/window_frame.cpp).
    # ws2_32 and iphlpapi for watching a DSi over Wi-Fi (dsi_link/send/dsi_watcher.h).
    ifeq ($(OS),Windows_NT)
        SDL_LIBS += -lshell32 -ldwmapi -lws2_32 -liphlpapi
    endif
    ifeq ($(strip $(SDL_LIBS)),)
        $(error editor.mk: SDL3 not found by pkg-config. Windows: pacman -S mingw-w64-ucrt-x86_64-sdl3; macOS: brew install sdl3)
    endif
endif

IMGUI_DIR  := third_party/imgui
SRCS       := $(shell find editor -name '*.cpp') \
              $(shell find duality -name '*.cpp' -not -path 'duality/platform/nds/*' -not -path 'duality/platform/pc/*' -not -path 'duality/pc_tools/*') \
              $(wildcard duality/platform/pc/ds_display/*.cpp duality/platform/pc/ds_sound/*.cpp duality/platform/pc/crash_report/*.cpp) \
              duality/pc_tools/monitor/monitor_style.cpp \
              dsi_link/send/dsi_watcher.cpp dsi_link/send/watch_stream.cpp dsi_link/send/dsi_choice.cpp dsi_link/send/frames_history.cpp \
              dsi_link/send/sender.cpp dsi_link/send/pc_socket.cpp
IMGUI_SRCS := $(addprefix $(IMGUI_DIR)/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp \
                backends/imgui_impl_sdl3.cpp backends/imgui_impl_sdlrenderer3.cpp)

CXXFLAGS       := -std=c++20 $(OPT) $(UBSAN) -Wall -Wextra -I. -I$(IMGUI_DIR) $(SDL_CFLAGS)
IMGUI_CXXFLAGS := -std=c++20 $(OPT) -I$(IMGUI_DIR) $(SDL_CFLAGS)

OBJS       := $(patsubst %.cpp,$(OUT)/obj/%.o,$(SRCS))

# The per-pixel code at -O2 without UBSan: about twice as fast as -O1 with it. That is the PC's
# models of the DS display (platform/pc/ds_display/: the 3D engines the 3D view draws with, the 2D
# compositor the Screens view and "Through Camera3D" draw with) and the 3D view's own pass
# (editor/canvas/view_3d/view_3d_renderer.h). The tests still build them with UBSan, as does the
# debug profile (-O0 for everything).
HOT_PIXEL_OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(wildcard duality/platform/pc/ds_display/*.cpp) \
                    editor/canvas/view_3d/view_3d_renderer.cpp)
ifneq ($(PROFILE),debug)
$(HOT_PIXEL_OBJS): CXXFLAGS := -std=c++20 -O2 -g -Wall -Wextra -I. -I$(IMGUI_DIR) $(SDL_CFLAGS)
endif
IMGUI_OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(IMGUI_SRCS))
# ImGuiColorTextEdit, the Story panel's text editor (third_party/imgui_color_text_edit/README.md).
TEXT_EDIT_OBJS := $(OUT)/obj/third_party/imgui_color_text_edit/TextEditor.o
# ptexconv (C), the 3D texture converter's encoder (third_party/ptexconv/README.md).
PTEXCONV_ROOT := .
include third_party/ptexconv/ptexconv.mk
# cgltf (C) and meshoptimizer (C++), the model converter's glTF reader and strips (their READMEs).
CGLTF_ROOT := .
include third_party/cgltf/cgltf.mk
MESHOPT_ROOT := .
include third_party/meshoptimizer/meshoptimizer.mk
# inkcpp (C++), the runtime that plays ink stories: the preview's DialogueRunners (third_party/inkcpp/README.md).
INKCPP_ROOT := .
include third_party/inkcpp/inkcpp.mk
CXXFLAGS      += $(INKCPP_INCLUDES)
HOST_CC       ?= gcc
OBJS          += $(patsubst %.c,$(OUT)/obj/%.c.o,$(PTEXCONV_SRCS) $(CGLTF_SRCS)) \
                 $(patsubst %.cpp,$(OUT)/obj/%.o,$(MESHOPT_SRCS) $(INKCPP_SRCS))

# Windows: the logo as the exe's icon (for Explorer and pinned taskbar shortcuts; the window's own
# icon is set at run time), written by tools/logo_icon from editor/widgets/editor_logo; and its MSYS2
# DLLs beside the exe (SDL3, the libiconv it uses, the threads runtime), so it starts without MSYS2 on PATH (a pinned
# shortcut runs the exe directly) and never picks up another program's copy from PATH.
ifeq ($(OS),Windows_NT)
    ICON_TOOL := $(OUT)/logo_icon.exe
    ICON_RES  := $(OUT)/obj/editor_icon.o
    EDITOR_DLLS := $(patsubst /ucrt64/bin/%,$(OUT)/%,$(wildcard /ucrt64/bin/SDL3.dll /ucrt64/bin/libiconv-2.dll /ucrt64/bin/libwinpthread-1.dll))
endif

# dlstory, which the Story panel runs after inklecate (editor/project/stories/story_compiler.h): the
# same program duality.mk builds for games, in the same place.
DLSTORY      := build/tools/dlstory$(EXE_SUFFIX)
DLSTORY_SRCS := tools/dlstory/main.cpp duality/asset_pipeline/fonts/markup_baker.cpp duality/asset_pipeline/fonts/latin1_text.cpp \
                duality/asset_pipeline/project/color_text.cpp

.PHONY: all clean
all: $(EXE) $(EDITOR_DLLS) $(DLSTORY)

# The build's name (editor/app/editor_version.h), rewritten only when it changes: a commit then
# recompiles one small file, not the editor. tools/editor.cmd hands it in as DL_VERSION (its git is
# outside the MSYS2 shell's PATH).
DL_VERSION   ?= $(shell git describe --always --dirty 2>/dev/null || echo unknown)
VERSION_CPP  := $(OUT)/gen/editor_version.cpp
VERSION_OBJ  := $(OUT)/obj/gen/editor_version.o
VERSION_TEXT := extern const char EDITOR_VERSION[] = "$(DL_VERSION)";
ifneq ($(MAKECMDGOALS),clean)
    ifneq ($(VERSION_TEXT),$(shell cat $(VERSION_CPP) 2>/dev/null))
        $(shell mkdir -p $(OUT)/gen && echo '$(VERSION_TEXT)' > $(VERSION_CPP))
    endif
endif

$(VERSION_OBJ): $(VERSION_CPP)
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) -std=c++20 -O0 -I. -c -o $@ $<

# The IBM Plex fonts as C++ arrays (duality/pc_tools/monitor/monitor_style.cpp), written by
# embed_bytes: what #embed would do, for compilers without it. The tool is shared with duality.mk.
EMBED_BYTES := build/tools/embed_bytes$(EXE_SUFFIX)
FONTS_CPP   := $(OUT)/gen/ibm_plex_fonts.cpp
FONTS_OBJ   := $(OUT)/obj/gen/ibm_plex_fonts.o
PLEX        := third_party/ibm-plex

$(EMBED_BYTES): tools/embed_bytes/main.cpp tools/embed_bytes/byte_array.h
	@echo "  HOSTCXX $@"
	@mkdir -p $(@D)
	@$(HOST_CXX) -std=c++20 -O1 -I. $(STATIC_RUNTIME) -o $@ tools/embed_bytes/main.cpp

$(FONTS_CPP): $(EMBED_BYTES) $(PLEX)/IBMPlexSans-Regular.ttf $(PLEX)/IBMPlexSans-SemiBold.ttf $(PLEX)/IBMPlexMono-Regular.ttf
	@echo "  EMBED   $@"
	@mkdir -p $(@D)
	@$(EMBED_BYTES) $@ PLEX_SANS $(PLEX)/IBMPlexSans-Regular.ttf PLEX_SANS_BOLD $(PLEX)/IBMPlexSans-SemiBold.ttf \
	    PLEX_MONO $(PLEX)/IBMPlexMono-Regular.ttf

# Data only: no optimisation or checks to spend time on.
$(FONTS_OBJ): $(FONTS_CPP)
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) -std=c++20 -O0 -c -o $@ $<

$(DLSTORY): $(DLSTORY_SRCS) duality/render/text/markup_codes.h $(INKCPP_COMPILER_SRCS)
	@echo "  LD      $@"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(INKCPP_COMPILER_FLAGS) -I. $(STATIC_RUNTIME) -o $@ $(DLSTORY_SRCS) $(INKCPP_COMPILER_SRCS)

$(EXE): $(OBJS) $(IMGUI_OBJS) $(TEXT_EDIT_OBJS) $(FONTS_OBJ) $(VERSION_OBJ) $(ICON_RES) $(SDL3_LIB)
	@echo "  LD      $@"
	@$(HOST_CXX) -o $@ $(filter-out $(SDL3_LIB),$^) $(SDL_LIBS) $(STATIC_RUNTIME)

$(ICON_TOOL): tools/logo_icon/main.cpp editor/widgets/editor_logo.cpp editor/widgets/editor_logo.h
	@echo "  HOSTCXX $@"
	@mkdir -p $(@D)
	@$(HOST_CXX) -std=c++20 -O1 -I. -o $@ tools/logo_icon/main.cpp editor/widgets/editor_logo.cpp 		third_party/lodepng/lodepng.cpp $(STATIC_RUNTIME)

$(OUT)/logo.ico: $(ICON_TOOL)
	@echo "  ICON    $@"
	@$(ICON_TOOL) $@

$(ICON_RES): $(OUT)/logo.ico
	@echo "  WINDRES $@"
	@mkdir -p $(@D)
	@echo '1 ICON "logo.ico"' > $(OUT)/editor_icon.rc
	@windres -I $(OUT) -i $(OUT)/editor_icon.rc -o $@

$(OUT)/%.dll: /ucrt64/bin/%.dll
	@echo "  COPY    $@"
	@mkdir -p $(@D)
	@cp $< $@

$(OUT)/obj/$(IMGUI_DIR)/%.o: $(IMGUI_DIR)/%.cpp
	@echo "  CXX     [imgui] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(IMGUI_CXXFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/obj/third_party/imgui_color_text_edit/%.o: third_party/imgui_color_text_edit/%.cpp
	@echo "  CXX     [imgui_color_text_edit] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(IMGUI_CXXFLAGS) -w -MMD -MP -c -o $@ $<

# (More specific than the rule below: vendored C++ without the warnings and UBSan.)
$(OUT)/obj/third_party/meshoptimizer/%.o: third_party/meshoptimizer/%.cpp
	@echo "  CXX     [meshoptimizer] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(MESHOPT_CXXFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/obj/third_party/inkcpp/%.o: third_party/inkcpp/%.cpp
	@echo "  CXX     [inkcpp] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(INKCPP_FLAGS) -g -MMD -MP -c -o $@ $<

$(OUT)/obj/%.o: %.cpp
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/obj/%.c.o: %.c
	@echo "  CC      $<"
	@mkdir -p $(@D)
	@$(HOST_CC) $(PTEXCONV_CFLAGS) -MMD -MP -c -o $@ $<

clean:
	@echo "  CLEAN   $(OUT)"
	@rm -rf $(OUT)

-include $(OBJS:.o=.d) $(IMGUI_OBJS:.o=.d) $(TEXT_EDIT_OBJS:.o=.d)
