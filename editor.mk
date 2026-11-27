# editor.mk: the duality editor (docs/editor-plan.md, section 7).
#
#   make -f editor.mk          -> build/editor/duality-editor(.exe)
#   make -f editor.mk clean
#
# Windows: tools\editor.cmd builds and runs it (`editor [GAME_FOLDER]`, `editor build`).
# Linux / macOS: make -f editor.mk, with g++ or clang (C++20, #embed) and SDL3 from the system.
#
# Sources: editor/ (the program), the engine's PC tools it uses (duality/tools: scene
# files, project files), the tools' visual identity (platform/pc/monitor/monitor_style),
# and Dear ImGui. Editor code is compiled with UBSan like the PC host; ImGui with its
# own flags (no UBSan, no warnings), as for the PC host.

HOST_CXX   ?= g++
OUT        := build/editor
EXE_SUFFIX := $(if $(filter Windows_NT,$(OS)),.exe,)
EXE        := $(OUT)/duality-editor$(EXE_SUFFIX)
DEBUG      ?= 0
OPT        := $(if $(filter 1,$(DEBUG)),-O0 -g3,-O1 -g)
UBSAN      := -fsanitize=undefined -fsanitize-undefined-trap-on-error

ifneq ($(MAKECMDGOALS),clean)
    SDL_CFLAGS := $(shell pkg-config --cflags sdl3)
    # -mwindows would hide the console, where the editor also writes its messages.
    SDL_LIBS   := $(filter-out -mwindows,$(shell pkg-config --libs sdl3))
    # Windows: shell32 for the recycle bin (editor/app/recycle_bin.cpp).
    ifeq ($(OS),Windows_NT)
        SDL_LIBS += -lshell32
    endif
    ifeq ($(strip $(SDL_LIBS)),)
        $(error editor.mk: SDL3 not found by pkg-config. Windows: pacman -S mingw-w64-ucrt-x86_64-sdl3; Linux: libsdl3-dev; macOS: brew install sdl3)
    endif
endif

IMGUI_DIR  := third_party/imgui
SRCS       := $(shell find editor -name '*.cpp') \
              $(shell find duality -name '*.cpp' -not -path 'duality/platform/nds/*' -not -path 'duality/platform/pc/*') \
              duality/platform/pc/display_emulator.cpp \
              duality/platform/pc/monitor/monitor_style.cpp
IMGUI_SRCS := $(addprefix $(IMGUI_DIR)/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp \
                backends/imgui_impl_sdl3.cpp backends/imgui_impl_sdlrenderer3.cpp)

CXXFLAGS       := -std=c++20 $(OPT) $(UBSAN) -Wall -Wextra -I. -I$(IMGUI_DIR) $(SDL_CFLAGS)
IMGUI_CXXFLAGS := -std=c++20 $(OPT) -I$(IMGUI_DIR) $(SDL_CFLAGS)

OBJS       := $(patsubst %.cpp,$(OUT)/obj/%.o,$(SRCS))
IMGUI_OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(IMGUI_SRCS))

.PHONY: all clean
all: $(EXE)

$(EXE): $(OBJS) $(IMGUI_OBJS)
	@echo "  LD      $@"
	@$(HOST_CXX) -o $@ $^ $(SDL_LIBS) -static-libgcc -static-libstdc++

$(OUT)/obj/$(IMGUI_DIR)/%.o: $(IMGUI_DIR)/%.cpp
	@echo "  CXX     [imgui] $*.cpp"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(IMGUI_CXXFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/obj/%.o: %.cpp
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

clean:
	@echo "  CLEAN   $(OUT)"
	@rm -rf $(OUT)

-include $(OBJS:.o=.d) $(IMGUI_OBJS:.o=.d)
