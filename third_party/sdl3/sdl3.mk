# Where the editor (editor.mk) and the PC host (duality.mk) get SDL3. Each includes this file with
# SDL3_ROOT set to the duality folder ("." or $(DUALITY)), then reads SDL3_CFLAGS and SDL3_LIBS and
# links $(SDL3_LIB) when it isn't empty.
#
#   SDL3_FROM=third_party   (Linux's default) SDL3 built from third_party/sdl3 with CMake, once, into
#                           build/sdl3/, and linked statically: the program then runs on systems
#                           without an SDL3 package (docs/architecture.md, "Portable Linux builds").
#   SDL3_FROM=system        (Windows's and macOS's default) the system's SDL3, found by pkg-config.
#
# Building SDL3 needs CMake and, on Linux, the X11 or Wayland headers (README.md). A release zip
# carries build/sdl3/, so a user's machine needs neither.

SDL3_FROM ?= $(if $(filter Linux,$(shell uname -s 2>/dev/null)),third_party,system)

ifeq ($(SDL3_FROM),third_party)
    SDL3_SOURCE := $(SDL3_ROOT)/third_party/sdl3
    SDL3_BUILD  := $(SDL3_ROOT)/build/sdl3
    SDL3_LIB    := $(SDL3_BUILD)/libSDL3.a
    # SDL3's public headers need nothing generated, so objects compile before the library exists.
    SDL3_CFLAGS := -I$(SDL3_SOURCE)/include
    # What a static SDL3 needs from the system (its sdl3.pc, Libs.private): the C library's parts
    # only, since SDL3 opens X11, Wayland and the sound servers with dlopen when it starts.
    SDL3_LIBS   := $(SDL3_LIB) -lm -ldl -lpthread -lrt
else ifeq ($(SDL3_FROM),system)
    SDL3_LIB    :=
    SDL3_CFLAGS  = $(shell pkg-config --cflags sdl3)
    # -mwindows would hide the console, where the programs write their messages.
    SDL3_LIBS    = $(filter-out -mwindows,$(shell pkg-config --libs sdl3))
else
    $(error sdl3.mk: SDL3_FROM is third_party or system, not "$(SDL3_FROM)")
endif

# Rebuilt when the vendored version changes (REVISION.txt names it). The includer's default goal is
# kept: this rule must not become the first target of a makefile that includes the file early.
ifneq ($(SDL3_LIB),)
sdl3_default_goal := $(.DEFAULT_GOAL)
$(SDL3_LIB): $(SDL3_SOURCE)/REVISION.txt $(SDL3_SOURCE)/CMakeLists.txt
	@echo "  CMAKE   SDL3 (once; about a minute)"
	@mkdir -p $(SDL3_BUILD)
	@cmake -S $(SDL3_SOURCE) -B $(SDL3_BUILD)/cmake -DCMAKE_BUILD_TYPE=Release \
	    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
	    -DSDL_INSTALL=OFF -DSDL_DISABLE_INSTALL_DOCS=ON -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DSDL_X11_XTEST=OFF \
	    > $(SDL3_BUILD).log 2>&1 || { echo "sdl3.mk: CMake failed configuring SDL3, see $(SDL3_BUILD).log" >&2; exit 1; }
	@cmake --build $(SDL3_BUILD)/cmake --parallel >> $(SDL3_BUILD).log 2>&1 \
	    || { echo "sdl3.mk: SDL3 failed to build, see $(SDL3_BUILD).log" >&2; exit 1; }
	@cp $(SDL3_BUILD)/cmake/libSDL3.a $@
.DEFAULT_GOAL := $(sdl3_default_goal)
endif
