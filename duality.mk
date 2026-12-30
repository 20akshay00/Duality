# duality.mk: the complete build for a DS game (or example) using duality.
#
# A game keeps its settings in project.json (duality/asset_pipeline/project/project_file.h): name,
# title, subtitle, author, start scene, icon. Its Makefile is then two lines:
#
#   DUALITY ?= ../duality
#   include $(DUALITY)/duality.mk
#
# `?=`: the path is only the command line's default. The editor passes DUALITY= the engine it
# belongs to (editor/project/builds/build_command.h), so a game folder can live anywhere.
#
# dlproject (tools/dlproject/, built once into duality/build/tools/) turns
# project.json into build/project.mk, which is included below; make rebuilds it
# when project.json changes and starts again. Without a project.json, the
# Makefile sets the same things as variables before the include:
#
#   NAME          := mygame           # ROM file name (mygame.nds)
#   GAME_TITLE    := My Game          # shown in the DS menu
#   GAME_SUBTITLE := A subtitle       # optional
#   GAME_AUTHOR   := someone          # optional
#   GAME_ICON     := icon.bmp         # optional, 32x32 BMP or PNG (16 colours); defaults to duality's icon
#   CONSOLE       := DS               # DS (default: runs on a DS and a DSi) or DSi (DSi only)
#   LINK          := receiver         # dlreceive only: every build has the Wi-Fi link and receives builds
#   SOURCEDIRS    := source           # game code, searched recursively (default: source)
#   START_SCENE   := level1           # the scene the game starts in (optional with one scene)
#   START_SCENE_OTHER := inventory    # a one-screen scene on the other screen at start (optional)
#   ARTDIR        := art              # imported art, searched recursively (default: art)
#   SOUNDDIR      := sounds           # effects and music, searched recursively (default: sounds)
#   INPUTFILE     := input.json       # input actions, optional (default: input.json)
#   DATADIR       := data             # data tables, optional (default: data)
#   LIMIT_DEFINES := -DDL_LABELS=200  # engine limits, optional (duality/core/memory/engine_limits.h)
#   DUALITY       := ../duality       # path to this repository
#   include $(DUALITY)/duality.mk
#
# Scenes: every scenes/NAME.scene.json is checked and converted by dlscene, a
# small PC program built from the engine and the game's own code (so it knows
# the game's node types), into build/scenes.cpp, which is compiled into the ROM.
# `build START_SCENE=level3` overrides the start scene for one build.
# Art: every .aseprite / .ase / .png under ARTDIR (any depth) becomes a texture
# named by its path there ("characters/robot"), converted by dlscene into
# build/art.cpp (docs/learning/art.html).
# Sounds: every .wav / .ogg (effects) and .xm / .it / .s3m / .mod (music) under
# SOUNDDIR becomes a sound named by its path there ("fruit/catch"), packed by
# dlscene and mmutil into a soundbank in build/sound.cpp (docs/learning/sound.html).
# Input actions: INPUTFILE, if it exists, names the game's actions and their
# buttons; dlscene turns it into build/input.cpp (core/input/input.h).
# Data tables: every DATADIR/NAME.json is a table (monsters, skills, levels; items.json the item
# kinds); dltables turns them into build/tables/tables.h, which scripts include, and tables.cpp
# (duality/asset_pipeline/tables/tables_converter.h).
# Dialogue: every DIALOGUEDIR/NAME.ink (default dialogue/) is an ink story, compiled by
# inklecate and dlstory into the ROM's files as dialogue/NAME.bin (docs/dialogue-plan.md).
# The engine provides main(); games don't write one.
#
# Engine objects are shared between games: compiled once per platform and set of
# flags into $(DUALITY)/build/engine/ (ds-*, host-*, pc-*; the suffix is a hash of
# the compiler flags, so a game with its own DEFINES gets its own copy), and linked
# as object files, never as a static library: from an archive the linker would drop
# self-registering code that nothing references directly, which the type registry
# relies on. Per-game values the engine needs (the game's name) are generated
# files in the game's build/, not compiler flags. A game with engine limits of its own compiles only the
# engine files they reach into a second folder, and shares the rest (LIMITED_SRCS). `build clean-engine`
# removes the shared objects (of every game).
#
# Adapted from the BlocksDS ARM9 template (CC0, Antonio Nino Diaz), reduced to
# what duality uses: C++20, no asset conversion, NitroFS for the build's own files.

# One spelling of the engine's path, whoever calls (`../..` from a terminal, /c/... from the editor): the
# shared engine folders are named by a hash of flags that include it, so both kinds of build share them.
override DUALITY := $(abspath $(DUALITY))

# GCC on Windows is a native program: MSYS hands it /c/... paths as C:/..., and it writes its dependency
# files (-MMD) that way. MSYS's make reads "C:" in them as a target of its own, so a changed header would
# rebuild nothing. Each compile rewrites its .d file into the /c/ form (GNU sed: \l lowercases the drive).
# (Found by uname, not $(OS): a login shell may not pass OS on. No '#' in the expression: make would read
# the rest of the line as a comment.)
ifneq ($(filter MINGW% MSYS%,$(shell uname -s 2>/dev/null)),)
    FIX_DEPS = sed -i -E 's,(^|[ ])([A-Za-z]):/,\1/\l\2/,g' $(@:.o=.d).tmp &&
endif

# Each compile writes its object and .d file as NAME.o.tmp and NAME.d.tmp and renames both only once the
# .d is rewritten. A build stopped hard in between (no clean-up by make) then leaves the previous .o and .d
# as they were, and the next build compiles the file again. Written straight away, they would stay: an .o
# cut off, or a .d make can't read beside an old .o, which then never sees a header change again.
# -MT names the real object in the .d file.
COMPILE_FLAGS_TO_TEMP = -MMD -MP -MF $(@:.o=.d).tmp -MT $@ -c -o $@.tmp $<
FINISH_OBJECT = @$(FIX_DEPS) mv -f $(@:.o=.d).tmp $(@:.o=.d) && mv -f $@.tmp $@

# --- Toolchain ------------------------------------------------------------------

# BlocksDS's own install, else the Wonderful toolchain's (what tools/build.cmd sets on Windows).
BLOCKSDS            ?= $(firstword $(wildcard /opt/blocksds/core /opt/wonderful/thirdparty/blocksds/core) /opt/blocksds/core)
WONDERFUL_TOOLCHAIN ?= /opt/wonderful
ARM_NONE_EABI_PATH  ?= $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-arm-none-eabi/bin/

PREFIX  := $(ARM_NONE_EABI_PATH)arm-none-eabi-
CC      := $(PREFIX)gcc
CXX     := $(PREFIX)g++
NDSTOOL := $(BLOCKSDS)/tools/ndstool/ndstool
# Maxmod's utility, run by dlscene (a native program: on Windows it needs a Windows path).
MMUTIL  := $(BLOCKSDS)/tools/mmutil/mmutil$(if $(filter Windows_NT,$(OS)),.exe,)
ifeq ($(OS),Windows_NT)
    MMUTIL_NATIVE := $(shell cygpath -m "$(MMUTIL)")
else
    MMUTIL_NATIVE := $(MMUTIL)
endif

# --- The game's settings: project.json ------------------------------------------

PROJECT_FILE := project.json
PROJECT_MK   := build/project.mk
DLPROJECT    := $(DUALITY)/build/tools/dlproject$(if $(filter Windows_NT,$(OS)),.exe,)
DLSCRIPT     := $(DUALITY)/build/tools/dlscript$(if $(filter Windows_NT,$(OS)),.exe,)
DLDOC        := $(DUALITY)/build/tools/dldoc$(if $(filter Windows_NT,$(OS)),.exe,)
HAS_PROJECT  := $(if $(wildcard $(PROJECT_FILE)),1,)
ifeq ($(HAS_PROJECT),1)
ifeq ($(filter clean clean-engine,$(MAKECMDGOALS)),)
    -include $(PROJECT_MK)
endif
endif

# --- Defaults for the game's settings -------------------------------------------

GAME_SUBTITLE ?=
GAME_AUTHOR   ?=
GAME_ICON     ?= $(DUALITY)/tools/icon.bmp
SOURCEDIRS    ?= source
CONSOLE       ?= DS
LINK          ?=

# Engine limits (project.json's "limits", duality/core/memory/engine_limits.h): -DDL_...=N flags.
# The engine files they reach get their own folder (engineDir hashes the flags). The game's own
# objects are not named by the flags, so they depend on LIMITS_LIST, rewritten only when the flags
# change: a game object built with other limits would disagree with the engine about the size of
# its classes (a Label's text, the renderer's lists).
LIMIT_DEFINES ?=
DEFINES       += $(LIMIT_DEFINES)
LIMITS_LIST   := build/limits.list
ifeq ($(filter clean clean-engine,$(MAKECMDGOALS)),)
$(shell mkdir -p build; echo "$(LIMIT_DEFINES)" > $(LIMITS_LIST).new; \
        cmp -s $(LIMITS_LIST).new $(LIMITS_LIST) || cp $(LIMITS_LIST).new $(LIMITS_LIST); rm -f $(LIMITS_LIST).new)
endif

# LIMITED_SRCS: the engine sources compiled with the game's limits. dllimits lists those that name a limit's
# macro or include a header that does (tools/dllimits, tools/check_limit_reach.sh); the others don't depend
# on it and come from the shared folder. Every source (%) until there is a list for these limits: one missed
# would disagree with the game about a class's size. (`include`, not `-include`: a dllimits that fails stops
# the build.)
DLLIMITS      := $(DUALITY)/build/tools/dllimits$(if $(filter Windows_NT,$(OS)),.exe,)
LIMIT_REACH   := build/limit_reach.mk
LIMITED_SRCS  :=
LIMITS_KNOWN  := 1
ifneq ($(strip $(LIMIT_DEFINES)),)
ifeq ($(filter clean clean-engine,$(MAKECMDGOALS)),)
    include $(LIMIT_REACH)
    LIMITS_KNOWN := $(if $(LIMIT_SOURCES_FOR),$(if $(filter-out $(LIMIT_SOURCES_FOR),$(LIMIT_DEFINES))$(filter-out $(LIMIT_DEFINES),$(LIMIT_SOURCES_FOR)),,1))
    LIMITED_SRCS := $(if $(LIMITS_KNOWN),$(addprefix $(DUALITY)/,$(LIMIT_SOURCES)),%)
endif
endif
withoutLimits = $(filter-out $(LIMIT_DEFINES),$(1))

# The console. DS: the ROM runs on a DS and a DSi (in DSi mode there, at 134 MHz), and the
# program fits the DS's 4 MB (the linker says when it doesn't). DSi: DSi only; the program
# may use 15.5 MB, and the generated data (scenes, art, sounds, maps) is compiled into files
# named *.twl.*, which BlocksDS's linker script places in the DSi's own part of the ROM,
# loaded above 4 MB (the main part stays within what the loader takes). DL_CONSOLE_DSI tells
# the engine (platform/os.h: os::isDSi()).
ifeq ($(CONSOLE),DSi)
    DEFINES      += -DDL_CONSOLE_DSI
    # Every DSi build links duality's own ARM7 program: the power button lets the game save first.
    DSI_SYSTEM   := 1
    DSI_DATA     := .twl
    NDSTOOL_ARGS += -uc 3
    # The game's objects apart (they're compiled with DEFINES).
    GAME_VARIANT := -dsi
else ifneq ($(CONSOLE),DS)
    $(error duality.mk: CONSOLE is DS or DSi, not '$(CONSOLE)')
endif

# (With a project.json, NAME is empty only on make's first pass, before
# build/project.mk exists: make makes it and starts again.)
ifeq ($(strip $(NAME))$(HAS_PROJECT),)
    $(error duality.mk: no project.json (or set NAME before including duality.mk))
endif
ifeq ($(strip $(DUALITY)),)
    $(error duality.mk: set DUALITY (path to the duality repository) before including duality.mk)
endif

# --- Files ------------------------------------------------------------------------

BUILDDIR := build
ELF      := $(BUILDDIR)/$(NAME).elf
MAP      := $(BUILDDIR)/$(NAME).map
ROM      := $(NAME).nds

# DEBUG=1 on the DS: a debug build, with the Wi-Fi link to the PC (docs/learning/remote-run.html; DL_LINK,
# duality/platform/nds/dsi_link/debug_link.h): logs, panics and frame timings go to the editor, and
# the next build sent replaces it. Still -O2, so timings stay real. Its ROM, build/ds-debug/NAME.nds,
# is never the release ROM. (On the PC, `build pc DEBUG=1` means -O0 for gdb.)
DEBUG ?= 0
ifeq ($(DEBUG),1)
    DS_DEBUG_DIR := $(BUILDDIR)/ds-debug
    ELF          := $(DS_DEBUG_DIR)/$(NAME).elf
    MAP          := $(DS_DEBUG_DIR)/$(NAME).map
    ROM          := $(DS_DEBUG_DIR)/$(NAME).nds
    GAME_VARIANT := $(GAME_VARIANT)-debug
endif
# REPLAY=FILE on the DS: an input script (duality/core/input/input_script.h) played from the first
# frame in place of the buttons, with every second's frame times logged and the worst second shown at
# the end (duality/input_replay.h). Only one generated file differs, so the game and engine objects are
# shared. Its ROM, build/ds-replay/NAME.nds (ds-debug-replay with DEBUG=1, for the DSi's Wi-Fi log), is
# never the release ROM.
# With PROFILE=1 the ROM also counts which code the replay runs, and writes the counts to the card for
# tools/ds_profile.py (duality/platform/nds/sampling_profiler.h): build/ds-profile/NAME.nds.
PROFILE ?=
ifeq ($(PROFILE),1)
    ifeq ($(strip $(REPLAY)),)
        $(error duality.mk: PROFILE=1 profiles a replay: add REPLAY=replays/FILE.txt)
    endif
    ifeq ($(DEBUG),1)
        $(error duality.mk: PROFILE=1 needs hardware timer 3, which the Wi-Fi link of DEBUG=1 has)
    endif
endif
ifneq ($(strip $(REPLAY)),)
    DS_REPLAY_DIR := $(BUILDDIR)/ds$(if $(filter 1,$(DEBUG)),-debug)-$(if $(filter 1,$(PROFILE)),profile,replay)
    ELF           := $(DS_REPLAY_DIR)/$(NAME).elf
    MAP           := $(DS_REPLAY_DIR)/$(NAME).map
    ROM           := $(DS_REPLAY_DIR)/$(NAME).nds
    REPLAY_CPP    := $(DS_REPLAY_DIR)/replay.cpp
    REPLAY_OBJ    := $(DS_REPLAY_DIR)/replay.cpp.o
endif
# CHECKS=FILE on the DS: a list of scenes and replays, played one after another, with a report on the card and
# in the log (duality/replay_checks.h). Its ROM is build/ds-checks/NAME.nds (ds-debug-checks with DEBUG=1), and
# its saves are in a folder of their own.
CHECKS ?=
SAVE_NAME := $(NAME)
ifneq ($(strip $(CHECKS)),)
    ifneq ($(strip $(REPLAY)),)
        $(error duality.mk: REPLAY plays one script and CHECKS a list of them: give one of the two)
    endif
    DS_REPLAY_DIR := $(BUILDDIR)/ds$(if $(filter 1,$(DEBUG)),-debug)-checks
    ELF           := $(DS_REPLAY_DIR)/$(NAME).elf
    MAP           := $(DS_REPLAY_DIR)/$(NAME).map
    ROM           := $(DS_REPLAY_DIR)/$(NAME).nds
    REPLAY_CPP    := $(DS_REPLAY_DIR)/checks.cpp
    REPLAY_OBJ    := $(DS_REPLAY_DIR)/checks.cpp.o
    SAVE_NAME     := $(NAME)_checks
endif
# LINK=receiver: dlreceive (project.json's "link"); its objects apart, as they're built with DL_RECEIVER.
ifeq ($(LINK),receiver)
    GAME_VARIANT := $(GAME_VARIANT)-receiver
else ifneq ($(LINK),)
    $(error duality.mk: LINK is receiver or empty, not '$(LINK)')
endif

# Scripts: a game class in one header (DL_NODE in its body) is registered by a generated
# file, build/gen/HEADER.cpp, written by dlscript (duality/asset_pipeline/source_code/script_scanner.h) and
# compiled as one of the game's sources. Every header gets one (empty when it has no
# scripts), so the list is known before anything runs.
GAME_CPP    := $(shell find -L $(SOURCEDIRS) -name "*.cpp")
GAME_HDRS   := $(shell find -L $(SOURCEDIRS) -name "*.h" -o -name "*.hpp")
GEN_DIR     := $(BUILDDIR)/gen
GEN_SRCS    := $(patsubst %,$(GEN_DIR)/%.cpp,$(GAME_HDRS))
GAME_SRCS   := $(GAME_CPP) $(GEN_SRCS)
# The list of game sources, rewritten only when a file is added or removed: the links
# depend on it, so deleting a source file relinks without it (make sees no other change).
GAME_SRCS_LIST := $(BUILDDIR)/game_sources.list
$(shell mkdir -p $(BUILDDIR); echo "$(sort $(GAME_SRCS))" > $(GAME_SRCS_LIST).new; \
        cmp -s $(GAME_SRCS_LIST).new $(GAME_SRCS_LIST) || cp $(GAME_SRCS_LIST).new $(GAME_SRCS_LIST); \
        rm -f $(GAME_SRCS_LIST).new)
# Each platform/X/ folder is compiled only for platform X; duality/asset_pipeline/ (scene writer, converter)
# and duality/pc_tools/ (the PC host's monitor, scene reloading) are PC-only: none is in the ROM.
ENGINE_SRCS := $(shell find -L $(DUALITY)/duality -name "*.cpp" -not -path "*/duality/asset_pipeline/*" \
                                                       -not -path "*/duality/pc_tools/*" \
                                                       -not -path "*/platform/pc/*")
# inkcpp, the runtime that plays ink stories (third_party/inkcpp/README.md), in the ROM and the PC
# host. The linker drops it from a game that plays no story (--gc-sections, in BlocksDS's specs).
INKCPP_ROOT := $(DUALITY)
include $(DUALITY)/third_party/inkcpp/inkcpp.mk
ENGINE_SRCS += $(INKCPP_SRCS)

# Game sources build into build/game/...; engine sources into the shared folder
# (ENGINE_OBJS, below the flags: its name depends on them).
GAME_OBJS   := $(patsubst %.cpp,$(BUILDDIR)/game$(GAME_VARIANT)/%.cpp.o,$(GAME_SRCS))
ENGINE_ROOT := $(DUALITY)/build/engine

# The shared folder for a set of flags: $(call engineDir,ds,FLAGS) -> .../ds-1a2b3c4d
# (strip: the flags with the limits taken out must read the same as a game's that has none.)
engineDir = $(ENGINE_ROOT)/$(1)-$(shell printf '%s' '$(subst ','\'',$(strip $(2)))' | md5sum | cut -c1-8)
# Engine sources' objects: $(call engineObjects,SOURCES,SHARED FOLDER,FOLDER FOR THE GAME'S LIMITS), in the
# sources' order. The two folders are one when the game has no limits of its own.
engineObjects = $(foreach s,$(1),$(patsubst $(DUALITY)/%,$(if $(filter $(LIMITED_SRCS),$(s)),$(3),$(2))/%.o,$(s)))

# --- Scenes and the converter (built and run on the PC) -----------------------------

# The PC compiler: g++ from the environment (on Windows: MSYS2 UCRT64, set up by build.cmd).
HOST_CXX    ?= g++
# The C++ runtime linked in, so a program runs without the compiler's DLLs; Apple's clang has no
# such option (macOS has one C++ runtime).
STATIC_RUNTIME := $(if $(filter Darwin,$(shell uname -s 2>/dev/null)),,-static-libgcc -static-libstdc++)
# -static on Windows only: the tools then run without MSYS2's DLLs on PATH. macOS cannot link a
# fully static program, and Linux finds its libraries on the system path.
HOST_STATIC := $(if $(filter Windows_NT,$(OS)),-static,)
SCENEDIR    ?= scenes
START_SCENE ?=
# A one-screen scene for the other screen at start (project.json's startSceneOther).
START_SCENE_OTHER ?=
# 1: the game starts with idle frames on (project.json's lowProcessorMode; nodes/tree/idle_frames.h).
LOW_PROCESSOR_MODE ?=
SCENES      := $(sort $(wildcard $(SCENEDIR)/*.scene.json))
# Fonts: the engine's (fonts/ in duality) and the game's own (FONTDIR), docs/learning/text.html.
FONTDIR     ?= fonts
FONTS       := $(sort $(wildcard $(DUALITY)/fonts/*.font.json)) $(sort $(wildcard $(FONTDIR)/*.font.json))
ARTDIR      ?= art
MAPDIR      ?= maps
MATERIALDIR ?= materials
EFFECTDIR   ?= effects
KEYFRAMEDIR ?= animations
MODELDIR    ?= models
SOUNDDIR    ?= sounds
INPUTFILE   ?= input.json
DATADIR     ?= data

# The converter: the engine minus platform/nds, platform/pc (but its SDL-free model of the DS's
# tone channels, for chip sounds) and pc_tools, the game's sources, tools/dlscene.
HOSTDIR          := $(BUILDDIR)/host
HOST_ENGINE_SRCS := $(shell find -L $(DUALITY)/duality -name "*.cpp" -not -path "*/platform/nds/*" \
                                                            -not -path "*/platform/pc/*" \
                                                            -not -path "*/duality/pc_tools/*") \
                    $(wildcard $(DUALITY)/duality/platform/pc/ds_sound/*.cpp) \
                    $(wildcard $(DUALITY)/tools/dlscene/*.cpp)
HOST_CXXFLAGS    := -std=c++20 -O1 -I$(DUALITY) -I. $(DEFINES) $(INKCPP_INCLUDES)
HOST_ENGINE_DIR  := $(call engineDir,host,$(HOST_CXX) $(call withoutLimits,$(HOST_CXXFLAGS)))
HOST_LIMITS_DIR  := $(call engineDir,host,$(HOST_CXX) $(HOST_CXXFLAGS))
# ptexconv (C), the 3D texture converter's encoder (third_party/ptexconv/README.md); in the
# converter and the PC host, never in the ROM.
PTEXCONV_ROOT    := $(DUALITY)
include $(DUALITY)/third_party/ptexconv/ptexconv.mk
# cgltf (C) and meshoptimizer's stripifier (C++), the model converter's glTF reader and strips
# (third_party/cgltf/README.md, third_party/meshoptimizer/README.md); likewise PC only.
CGLTF_ROOT       := $(DUALITY)
include $(DUALITY)/third_party/cgltf/cgltf.mk
MESHOPT_ROOT     := $(DUALITY)
include $(DUALITY)/third_party/meshoptimizer/meshoptimizer.mk
HOST_OBJS        := $(patsubst %.cpp,$(HOSTDIR)/game$(GAME_VARIANT)/%.cpp.o,$(GAME_SRCS)) $(HOSTDIR)/tables.cpp.o \
                    $(call engineObjects,$(HOST_ENGINE_SRCS) $(PTEXCONV_SRCS) $(CGLTF_SRCS) $(MESHOPT_SRCS) $(INKCPP_SRCS),$(HOST_ENGINE_DIR),$(HOST_LIMITS_DIR))
DLSCENE          := $(HOSTDIR)/dlscene.exe

DOCS_JSON  := $(BUILDDIR)/docs.json
SCENES_CPP := $(BUILDDIR)/scenes.cpp
SCENES_OBJ := $(BUILDDIR)/scenes$(DSI_DATA).cpp.o
FONTS_CPP  := $(BUILDDIR)/fonts.cpp
FONTS_OBJ  := $(BUILDDIR)/fonts.cpp.o
ART_CPP    := $(BUILDDIR)/art.cpp
ART_OBJ    := $(BUILDDIR)/art$(DSI_DATA).cpp.o
SOUND_CPP  := $(BUILDDIR)/sound.cpp
SOUND_OBJ  := $(BUILDDIR)/sound$(DSI_DATA).cpp.o
INPUT_CPP  := $(BUILDDIR)/input.cpp
INPUT_OBJ  := $(BUILDDIR)/input.cpp.o
TABLES_DIR := $(BUILDDIR)/tables
TABLES_H   := $(TABLES_DIR)/tables.h
TABLES_CPP := $(TABLES_DIR)/tables.cpp
TABLES_OBJ := $(TABLES_DIR)/tables.cpp.o
MAPS_CPP   := $(BUILDDIR)/maps.cpp
MAPS_OBJ   := $(BUILDDIR)/maps$(DSI_DATA).cpp.o
MATERIALS_CPP := $(BUILDDIR)/materials.cpp
MATERIALS_OBJ := $(BUILDDIR)/materials.cpp.o
EFFECTS_CPP := $(BUILDDIR)/effects.cpp
EFFECTS_OBJ := $(BUILDDIR)/effects.cpp.o
KEYFRAMES_CPP := $(BUILDDIR)/keyframes.cpp
KEYFRAMES_OBJ := $(BUILDDIR)/keyframes.cpp.o
MODELS_CPP := $(BUILDDIR)/models.cpp
MODELS_OBJ := $(BUILDDIR)/models$(DSI_DATA).cpp.o
# The model converter is slow (Compressed4x4 textures: about 30 s for the look test), so unlike the
# other converters it runs only when what it reads changed: a file under MODELDIR (models, import
# settings, textures) or ARTDIR (it reads the art's names), or the converter. The list, rewritten only
# when a file is added or removed, catches a deleted model. Blender's __pycache__ is not an input.
MODEL_INPUTS      := $(shell find -L $(MODELDIR) $(ARTDIR) -type f -not -path "*/__pycache__/*" 2>/dev/null)
MODEL_INPUTS_LIST := $(BUILDDIR)/model_inputs.list
$(shell mkdir -p $(BUILDDIR); echo "$(sort $(MODEL_INPUTS))" > $(MODEL_INPUTS_LIST).new; \
        cmp -s $(MODEL_INPUTS_LIST).new $(MODEL_INPUTS_LIST) || cp $(MODEL_INPUTS_LIST).new $(MODEL_INPUTS_LIST); \
        rm -f $(MODEL_INPUTS_LIST).new)
MODELS_STAMP      := $(BUILDDIR)/models.stamp
# ptexconv's results kept between runs (setTexture3DCacheFolder): a texture is encoded again only
# when its pixels or settings change. `build clean` empties it.
TEXTURE_CACHE     := --texture-cache $(BUILDDIR)/texture_cache
# The converter's own part: the layers it is built from (asset_pipeline/models includes only
# asset_pipeline/project and art, render, platform and core: tools/check_layers.py --graph), the
# vendored libraries and dlscene's main. Not the game's sources, which relink dlscene for the
# registry, nor nodes/ or the other converters: editing them leaves the models as they were. A header
# change still counts, since it recompiles the objects that include it.
MODEL_CONVERTER_DIRS := duality/core duality/platform duality/render duality/asset_pipeline/project \
                        duality/asset_pipeline/art duality/asset_pipeline/models third_party tools/dlscene
MODEL_CONVERTER_OBJS := $(filter $(foreach d,$(MODEL_CONVERTER_DIRS),$(HOST_ENGINE_DIR)/$(d)/% $(HOST_LIMITS_DIR)/$(d)/%),$(HOST_OBJS))
NAME_CPP   := $(if $(strip $(CHECKS)),$(DS_REPLAY_DIR),$(BUILDDIR))/game_name.cpp
NAME_OBJ   := $(NAME_CPP).o

# The other converters also run only when what they read changed: each has a stamp, touched after
# a run, and a list, PATH.inputs (build/art.inputs), holding its arguments and the names of the files under the
# folders it reads. $(call converterInputs,PATH,FOLDERS AND FILES,ARGUMENTS,OUTPUT) rewrites the list
# when a file is added, removed or renamed or the arguments change, touches it when a file is newer
# than the stamp, and removes the stamp when the output is gone. File names are not prerequisites,
# so names with spaces are fine. A file outside the folders named (a tile set or BDF font kept
# elsewhere) is not seen: `build clean` then. Each converter also reruns when the converter's
# engine part changes (CONVERTER_OBJS: dlscene without the game's sources); those that check names
# against the type registry depend on dlscene itself, which relinks when a game source changes.
CONVERTER_OBJS := $(filter $(HOST_ENGINE_DIR)/% $(HOST_LIMITS_DIR)/%,$(HOST_OBJS))
converterInputs = $(shell mkdir -p $(dir $(1)); list=$(1).inputs; stamp=$(1).stamp; \
    { echo '$(subst ','\'',$(3))'; find -L $(2) -type f -not -path "*/__pycache__/*" 2>/dev/null | LC_ALL=C sort; } > $$list.new; \
    cmp -s $$list.new $$list || cp $$list.new $$list; rm -f $$list.new; \
    test -e $(4) || rm -f $$stamp; \
    if [ -f $$stamp ] && [ -n "$$(find -L $(2) -type f -newer $$stamp 2>/dev/null | head -n 1)" ]; then touch $$list; fi)

# --- Flags --------------------------------------------------------------------------

ARCH     := -mthumb -mcpu=arm946e-s+nofp
SPECS    := $(BLOCKSDS)/sys/crts/$(if $(DSI_DATA),dsi,ds)_arm9.specs
# The ARM7 program with Maxmod (sound); libmm9 is Maxmod's ARM9 half.
ARM7ELF  := $(BLOCKSDS)/sys/arm7/main_core/arm7_maxmod.elf
LIBDIRS  := $(BLOCKSDS)/libs/maxmod $(BLOCKSDS)/libs/libnds
LIBS     := -lmm9 -lnds9 -lstdc++ -lc
# A debug build: the ARM7 program with Wi-Fi and Maxmod, and dswifi's ARM9 half. LINK=receiver
# (dlreceive's project.json, "link"): every build is like that, and the link acts as the receiver
# (DL_RECEIVER: duality/platform/nds/dsi_link/debug_link.h; docs/learning/remote-run.html, R3b).
ifneq ($(filter 1,$(DEBUG))$(filter receiver,$(LINK)),)
    ARM7ELF    := $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi_maxmod.elf
    LIBDIRS    += $(BLOCKSDS)/libs/dswifi
    LIBS       := -ldswifi9 $(LIBS)
    DS_DEFINES := -DDL_LINK
else
    # Local wireless play, dswifi without its internet half (LOCAL_PLAY_LIB, below): nothing of it is
    # linked unless a scene has a LocalSession. Not in LIBDIRS, whose paths are in every engine object's
    # flags.
    LIBS       := -ldswifi9_noip $(LIBS)
endif
ifeq ($(LINK),receiver)
    DS_DEFINES += -DDL_RECEIVER
endif
# START_PROGRAMS := 1 (the game's Makefile): os::startProgram can start another .nds, through the
# loader TWiLight Menu++ leaves in RAM (duality/platform/nds/dsi_link/resident_loader.h). It keeps a
# copy of that loader from start-up, up to 40 KB of RAM. Debug builds have it anyway (DL_LINK).
ifeq ($(START_PROGRAMS),1)
    DS_DEFINES += -DDL_START_PROGRAMS
endif
# DSI_SYSTEM := 1 (the game's Makefile; CONSOLE := DSi sets it): os::setWirelessOn and
# os::startSystemSettings work on a DSi, and its power button runs every node's onPowerButton()
# before the reset. They need ARM7 code BlocksDS' prebuilt program lacks, so the build links
# duality's own ARM7 program (third_party/blocksds_arm7/, duality/platform/nds/arm7/), with dswifi
# in debug builds.
ifeq ($(DSI_SYSTEM),1)
    DS_DEFINES  += -DDL_DSI_SYSTEM
    ARM7ELF     := $(BUILDDIR)/arm7$(if $(filter -DDL_LINK,$(DS_DEFINES)),_dswifi).elf
endif
# A game with local wireless play has duality's ARM7 program too, in a form with dswifi that keeps the
# radio awake (duality/platform/nds/arm7/radio_awake_arm7.c). The ROM's rule takes it when the ARM9
# program holds dswifi. Not in debug builds, whose radio is the PC link's.
ARM7ELF_LOCAL_PLAY := $(if $(filter -DDL_LINK,$(DS_DEFINES)),,$(BUILDDIR)/arm7_local_play.elf)
ARM7_SRCS   := $(DUALITY)/third_party/blocksds_arm7/main.c \
               $(addprefix $(DUALITY)/duality/platform/nds/arm7/,dsi_system_arm7.c radio_awake_arm7.c)
ARM7_FLAGS  := -mthumb -mcpu=arm7tdmi -specs=$(BLOCKSDS)/sys/crts/ds_arm7.specs -std=gnu23 -O2 \
               -Wall -ffunction-sections -fdata-sections -I$(DUALITY) \
               -I$(BLOCKSDS)/libs/libnds/include -I$(BLOCKSDS)/libs/maxmod/include
ARM7_LIBS   := -L$(BLOCKSDS)/libs/libnds/lib -L$(BLOCKSDS)/libs/maxmod/lib -lmm7 -lnds7 -lc
$(BUILDDIR)/arm7_dswifi.elf $(BUILDDIR)/arm7_local_play.elf: private ARM7_FLAGS += -DUSE_DSWIFI=1 -I$(BLOCKSDS)/libs/dswifi/include
$(BUILDDIR)/arm7_dswifi.elf $(BUILDDIR)/arm7_local_play.elf: private ARM7_LIBS := -L$(BLOCKSDS)/libs/dswifi/lib -ldswifi7 $(ARM7_LIBS)
$(BUILDDIR)/arm7_local_play.elf: private ARM7_FLAGS += -DDL_LOCAL_PLAY

# Includes: "duality/..." from the engine, game headers relative to the game folder.
INCLUDEFLAGS := -I$(DUALITY) -I. $(foreach path,$(LIBDIRS),-I$(path)/include) $(INKCPP_INCLUDES)
WARNFLAGS    := -Wall -Wno-unused-but-set-variable -Wunused-result

CXXFLAGS += -std=gnu++20 $(WARNFLAGS) $(INCLUDEFLAGS) $(DEFINES) $(DS_DEFINES) $(ARCH) -O2 \
            -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
            -specs=$(SPECS)
# inkcpp in the ROM: its own flags, the ARM9's.
INKCPP_DS_FLAGS := $(INKCPP_FLAGS) $(DEFINES) $(DS_DEFINES) $(ARCH) -ffunction-sections -fdata-sections \
                   -fno-exceptions -fno-rtti -specs=$(SPECS)

DS_ENGINE_DIR := $(call engineDir,ds,$(CXX) $(call withoutLimits,$(CXXFLAGS)))
DS_LIMITS_DIR := $(call engineDir,ds,$(CXX) $(CXXFLAGS))
ENGINE_OBJS   := $(call engineObjects,$(ENGINE_SRCS),$(DS_ENGINE_DIR),$(DS_LIMITS_DIR))
# Local wireless play is linked as a library, so the linker takes it only if something names it: the
# generated scenes.cpp does when a scene has a LocalSession (asset_pipeline/scenes/scene_folder.cpp). As
# plain objects, LocalSession's registration would keep all of it, and the radio, in every game.
LOCAL_PLAY_OBJS := $(filter $(foreach d,$(DS_ENGINE_DIR) $(DS_LIMITS_DIR),$(d)/duality/nodes/lockstep/% $(d)/duality/platform/nds/local_link/%),$(ENGINE_OBJS))
LOCAL_PLAY_LIB  := $(DS_LIMITS_DIR)/local_play.a
ENGINE_OBJS     := $(filter-out $(LOCAL_PLAY_OBJS),$(ENGINE_OBJS))

OBJS := $(GAME_OBJS) $(ENGINE_OBJS) $(SCENES_OBJ) $(FONTS_OBJ) $(ART_OBJ) $(SOUND_OBJ) $(INPUT_OBJ) $(TABLES_OBJ) $(MAPS_OBJ) \
        $(MATERIALS_OBJ) $(EFFECTS_OBJ) $(KEYFRAMES_OBJ) $(MODELS_OBJ) $(NAME_OBJ) $(REPLAY_OBJ)
DEPS := $(OBJS:.o=.d) $(LOCAL_PLAY_OBJS:.o=.d) $(HOST_OBJS:.o=.d)

LDFLAGS := $(ARCH) $(foreach path,$(LIBDIRS) $(BLOCKSDS)/libs/dswifi,-L$(path)/lib) -Wl,-Map,$(MAP) $(DEFINES) \
           -Wl,--start-group $(LIBS) -Wl,--end-group -specs=$(SPECS)

ifeq ($(VERBOSE),1)
    V :=
else
    V := @
endif

# --- Targets ------------------------------------------------------------------------

.PHONY: all clean clean-engine

all: $(ROM) $(DOCS_JSON)

ifneq ($(strip $(LIMIT_DEFINES)),)
$(LIMIT_REACH): $(LIMITS_LIST) $(DLLIMITS) $(shell find -L $(DUALITY)/duality $(DUALITY)/tools/dlscene -name '*.h' -o -name '*.cpp')
	$(V)$(DLLIMITS) $(DUALITY) $@ $(LIMIT_DEFINES)
endif

$(DLLIMITS): $(DUALITY)/tools/dllimits/main.cpp $(DUALITY)/duality/asset_pipeline/source_code/limit_reach.cpp \
             $(DUALITY)/duality/asset_pipeline/source_code/limit_reach.h
	@echo "  HOSTLD  [duality] $(notdir $@)"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) -std=c++20 -O1 -I$(DUALITY) $(HOST_STATIC) -o $@ $(filter %.cpp,$^)

ifeq ($(strip $(GAME_SUBTITLE)),)
    GAME_FULL_TITLE := $(GAME_TITLE);$(GAME_AUTHOR)
else
    GAME_FULL_TITLE := $(GAME_TITLE);$(GAME_SUBTITLE);$(GAME_AUTHOR)
endif

# The ROM's files (NitroFS, docs/learning/streaming.html): build/nitrofs/, written by the sound run
# (streamed recordings, sounds/NAME.dls), the map run (large maps' chunks, maps/chunks.bin), the dialogue rule below (dialogue/NAME.bin) and the game's own files (files/). ndstool
# packs the folder after the program when it has any files; the ROM is packed on every build, so a
# changed file always gets in (it takes a moment). The PC host reads the same folder.
ROMFS_DIR := $(BUILDDIR)/nitrofs

# Dialogue (docs/dialogue-plan.md): each DIALOGUEDIR/NAME.ink directly in the folder is a story,
# compiled by inklecate (inkle's ink compiler) to JSON and by dlstory to build/nitrofs/dialogue/NAME.bin,
# which inkcpp plays. Files in subfolders are parts that stories INCLUDE, not stories. Any .ink change
# recompiles every story (a story's includes aren't tracked one by one). No spaces in the names.
# inklecate reads build/dialogue/source/, dlscene's copy of the folder with the engine's item
# and flag functions declared in each story and ink's item and flag names checked against
# DATADIR/items.json and DATADIR/flags.json
# (asset_pipeline/stories/story_sources.h).
DIALOGUEDIR ?= dialogue
INKLECATE   ?= $(DUALITY)/toolchain/inklecate/inklecate$(if $(filter Windows_NT,$(OS)),.exe,)
DLSTORY     := $(DUALITY)/build/tools/dlstory$(if $(filter Windows_NT,$(OS)),.exe,)
STORIES     := $(sort $(wildcard $(DIALOGUEDIR)/*.ink))
INK_FILES   := $(shell find -L $(DIALOGUEDIR) -name "*.ink" 2>/dev/null)
STORY_BINS  := $(patsubst $(DIALOGUEDIR)/%.ink,$(ROMFS_DIR)/dialogue/%.bin,$(STORIES))
# A story whose .ink was deleted or renamed leaves the ROM too.
STALE_STORY_BINS := $(filter-out $(STORY_BINS),$(wildcard $(ROMFS_DIR)/dialogue/*.bin))
$(if $(STALE_STORY_BINS),$(shell rm -f $(STALE_STORY_BINS)))

STORY_SOURCES := $(BUILDDIR)/dialogue/source.stamp
# dlscene order-only: it relinks whenever the game's code changes, which leaves the stories as they were.
$(STORY_SOURCES): $(INK_FILES) $(wildcard $(DATADIR)/items.json $(DATADIR)/flags.json) | $(DLSCENE)
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --stories-out $(BUILDDIR)/dialogue/source --dialogue $(DIALOGUEDIR) --data "$(DATADIR)"
	@touch $@

$(ROMFS_DIR)/dialogue/%.bin: $(DIALOGUEDIR)/%.ink $(STORY_SOURCES) $(DLSTORY)
	@echo "  INK     $<"
	@test -f "$(INKLECATE)" || { echo "$<: error: inklecate, ink's compiler, not found at $(INKLECATE)." \
	    "Put it there (bash tools/toolchain/inklecate.sh linux, mac or windows) or pass INKLECATE=its path." \
	    >&2; exit 1; }
	@mkdir -p $(@D) $(BUILDDIR)/dialogue
	@# inklecate is a .NET program: invariant mode runs it without the ICU library (tools/toolchain/inklecate.sh).
	$(V)DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 "$(INKLECATE)" -o $(BUILDDIR)/dialogue/$*.ink.json $(BUILDDIR)/dialogue/source/$*.ink
	$(V)$(DLSTORY) $(BUILDDIR)/dialogue/$*.ink.json $@

# Strings (docs/game-features-plan.md, F9): STRINGSFILE (default strings.csv), a key column and one
# column per language, -> build/nitrofs/strings/: languages.bin and one CODE.bin per language, by
# dlscene (asset_pipeline/strings/string_table_builder.h). Without the file the folder is emptied.
# The scene run checks Label text shaped like a key (MENU_START) against it.
STRINGSFILE   ?= strings.csv
STRINGS_STAMP := $(BUILDDIR)/strings.stamp
$(call converterInputs,$(BUILDDIR)/strings,$(STRINGSFILE),$(STRINGSFILE) $(ROMFS_DIR),$(ROMFS_DIR)/strings)
$(STRINGS_STAMP): $(BUILDDIR)/strings.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	$(V)if [ -f "$(STRINGSFILE)" ]; then echo "  STRINGS $(STRINGSFILE)"; fi
	$(V)$(DLSCENE) --strings-out $(ROMFS_DIR)/strings --strings "$(STRINGSFILE)"
	@touch $@

# The game's own files (platform/rom.h): FILESDIR (default files) copied as it is to build/nitrofs/files/,
# without names that start with a dot. The copy is made anew when anything in the folder changes, so a
# deleted file leaves the ROM. The listing's checksum (sizes and dates) is among the arguments because a file
# replaced by an older one isn't newer than the stamp.
FILESDIR    ?= files
FILES_STAMP := $(BUILDDIR)/files.stamp
$(call converterInputs,$(BUILDDIR)/files,$(FILESDIR),$(FILESDIR) $(shell ls -lnR $(FILESDIR) 2>/dev/null | cksum),$(ROMFS_DIR)/files)
$(FILES_STAMP): $(BUILDDIR)/files.inputs
	$(V)if [ -d "$(FILESDIR)" ]; then echo "  FILES   $(FILESDIR)/"; fi
	$(V)rm -rf $(ROMFS_DIR)/files
	$(V)mkdir -p $(ROMFS_DIR)/files
	$(V)if [ -d "$(FILESDIR)" ]; then cp -RL "$(FILESDIR)/." $(ROMFS_DIR)/files/; fi
	$(V)find $(ROMFS_DIR)/files -name ".*" -prune -exec rm -rf {} +
	@touch $@

# Built once for all games, like dlproject.
# It bakes RichTextLabel markup in the story's text (asset_pipeline/fonts/markup_baker.h).
DLSTORY_SRCS := $(DUALITY)/tools/dlstory/main.cpp $(DUALITY)/duality/asset_pipeline/fonts/markup_baker.cpp $(DUALITY)/duality/asset_pipeline/fonts/latin1_text.cpp \
                $(DUALITY)/duality/asset_pipeline/project/color_text.cpp
$(DLSTORY): $(DLSTORY_SRCS) $(DUALITY)/duality/render/text/markup_codes.h $(INKCPP_COMPILER_SRCS)
	@echo "  HOSTLD  [duality] $(notdir $@)"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(INKCPP_COMPILER_FLAGS) -I$(DUALITY) $(HOST_STATIC) -o $@ $(DLSTORY_SRCS) $(INKCPP_COMPILER_SRCS)

# The project file: build/project.mk from project.json, by dlproject.
ifeq ($(HAS_PROJECT),1)
$(PROJECT_MK): $(PROJECT_FILE) $(DLPROJECT)
	@echo "  PROJECT $<"
	@mkdir -p $(@D)
	$(V)$(DLPROJECT) $< $@

$(ROM): $(PROJECT_MK) # the title and icon
endif

$(DLPROJECT): $(DUALITY)/tools/dlproject/main.cpp $(DUALITY)/duality/asset_pipeline/project/project_file.cpp \
              $(DUALITY)/duality/asset_pipeline/project/screen_plan_file.cpp $(DUALITY)/duality/platform/screen_plan.cpp \
              $(DUALITY)/duality/asset_pipeline/project/vram_recipe_file.cpp $(DUALITY)/duality/platform/vram_recipe.cpp \
              $(DUALITY)/duality/asset_pipeline/project/engine_limits_table.cpp \
              $(DUALITY)/duality/asset_pipeline/project/engine_limits_table.h $(DUALITY)/duality/core/memory/engine_limits.h \
              $(DUALITY)/duality/asset_pipeline/project/project_file.h $(DUALITY)/duality/asset_pipeline/project/screen_plan_file.h \
              $(DUALITY)/duality/asset_pipeline/project/vram_recipe_file.h $(DUALITY)/duality/platform/vram_recipe.h
	@echo "  HOSTLD  [duality] $(notdir $@)"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) -std=c++20 -O1 -I$(DUALITY) $(HOST_STATIC) -o $@ $(filter %.cpp,$^)

# A script header's registration (see GEN_SRCS). The game's .cpp files are read too: a class
# registered there by hand is left out. dlscript rewrites the file only when it changes.
$(GEN_DIR)/%.cpp: % $(DLSCRIPT) $(GAME_CPP)
	$(V)$(DLSCRIPT) $< $@ $(GAME_CPP)

$(DLSCRIPT): $(DUALITY)/tools/dlscript/main.cpp $(DUALITY)/duality/asset_pipeline/source_code/script_scanner.cpp \
             $(DUALITY)/duality/asset_pipeline/source_code/script_scanner.h
	@echo "  HOSTLD  [duality] $(notdir $@)"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) -std=c++20 -O1 -I$(DUALITY) $(HOST_STATIC) -o $@ $(filter %.cpp,$^)

$(BUILDDIR)/arm7.elf $(BUILDDIR)/arm7_dswifi.elf $(BUILDDIR)/arm7_local_play.elf: $(ARM7_SRCS) \
        $(DUALITY)/duality/platform/nds/arm7/dsi_system_fifo.h
	@echo "  CC7     [duality] $(notdir $@)"
	@mkdir -p $(@D)
	$(V)$(CC) $(ARM7_FLAGS) -o $@ $(ARM7_SRCS) -Wl,--start-group $(ARM7_LIBS) -Wl,--end-group

$(ROM): $(ELF) $(if $(filter 1,$(DSI_SYSTEM)),$(ARM7ELF)) $(ARM7ELF_LOCAL_PLAY) $(STORY_BINS) $(STRINGS_STAMP) $(FILES_STAMP) FORCE
	@echo "  NDSTOOL $@"
	@# dswifi hangs without its ARM7 half, so the ARM7 program follows what the ARM9 program holds.
	$(V)arm7=$(ARM7ELF); if [ -n "$(ARM7ELF_LOCAL_PLAY)" ] && $(PREFIX)nm $(ELF) | grep -q ' Wifi_InitDefault$$'; \
	    then arm7=$(ARM7ELF_LOCAL_PLAY); fi; \
	    $(NDSTOOL) -c $@ -7 $$arm7 -9 $(ELF) -b $(GAME_ICON) "$(GAME_FULL_TITLE)" $(NDSTOOL_ARGS) \
	    $$(if [ -n "$$(find $(ROMFS_DIR) -type f 2>/dev/null | head -n 1)" ]; then echo -d $(ROMFS_DIR); fi)

$(LOCAL_PLAY_LIB): $(LOCAL_PLAY_OBJS)
	$(V)rm -f $@.$$$$ && $(PREFIX)ar rcs $@.$$$$ $^ && mv -f $@.$$$$ $@

$(ELF): $(OBJS) $(LOCAL_PLAY_LIB) $(GAME_SRCS_LIST)
	@echo "  LD      $@"
	@mkdir -p $(@D)
	@# A response file, as for the PC host's link (PC_EXE): the list nears Windows' 32 KB limit.
	$(shell mkdir -p $(@D))$(file >$@.objects,$(if $(shell command -v cygpath 2>/dev/null),$(shell cygpath -m $(OBJS) $(LOCAL_PLAY_LIB)),$(OBJS) $(LOCAL_PLAY_LIB)))
	$(V)$(CC) -o $@ @$@.objects $(LDFLAGS)

$(BUILDDIR)/game$(GAME_VARIANT)/%.cpp.o: %.cpp $(LIMITS_LIST)
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The rules for engine objects are written once and read for each folder: the shared one, whose flags leave
# the limits out, then the game's own when it has limits. ($(value): the text as it is here. Reading it puts
# RULES_DIR in the targets at once; the recipes wait until they run, as everywhere.)
define DS_ENGINE_RULES
$(RULES_DIR)/%.cpp.o: $(DUALITY)/%.cpp
	@echo "  CXX     [duality] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# (More specific than the rule above: vendored C++ without the engine's flags.)
$(RULES_DIR)/third_party/inkcpp/%.cpp.o: $(DUALITY)/third_party/inkcpp/%.cpp
	@echo "  CXX     [inkcpp] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(CXX) $(INKCPP_DS_FLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)
endef
RULES_DIR := $(DS_ENGINE_DIR)
$(eval $(value DS_ENGINE_RULES))
ifneq ($(DS_LIMITS_DIR),$(DS_ENGINE_DIR))
RULES_DIR := $(DS_LIMITS_DIR)
$(eval $(value DS_ENGINE_RULES))
endif
$(DS_ENGINE_DIR)/%: private INKCPP_DS_FLAGS := $(call withoutLimits,$(INKCPP_DS_FLAGS))
$(DS_ENGINE_DIR)/%: private CXXFLAGS := $(call withoutLimits,$(CXXFLAGS))
$(DS_LIMITS_DIR)/duality/platform/nds/local_link/%: private CXXFLAGS := $(CXXFLAGS) -I$(BLOCKSDS)/libs/dswifi/include
$(DS_ENGINE_DIR)/duality/platform/nds/local_link/%: private CXXFLAGS := $(call withoutLimits,$(CXXFLAGS)) -I$(BLOCKSDS)/libs/dswifi/include

# --- Scenes ---------------------------------------------------------------------------

$(HOSTDIR)/game$(GAME_VARIANT)/%.cpp.o: %.cpp $(LIMITS_LIST)
	@echo "  HOSTCXX $<"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(HOST_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

define HOST_ENGINE_RULES
$(RULES_DIR)/%.cpp.o: $(DUALITY)/%.cpp
	@echo "  HOSTCXX [duality] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(HOST_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# (More specific than the rule above: vendored C++ without the engine's flags.) The converter links
# inkcpp because DialogueRunner, registered like every node type, uses it.
$(RULES_DIR)/third_party/inkcpp/%.cpp.o: $(DUALITY)/third_party/inkcpp/%.cpp
	@echo "  HOSTCXX [inkcpp] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(INKCPP_FLAGS) $(DEFINES) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/third_party/meshoptimizer/%.cpp.o: $(DUALITY)/third_party/meshoptimizer/%.cpp
	@echo "  HOSTCXX [meshoptimizer] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(MESHOPT_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/%.c.o: $(DUALITY)/%.c
	@echo "  HOSTCC  [duality] $*.c"
	@mkdir -p $(@D)
	$(V)$(HOST_CC) $(PTEXCONV_CFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)
endef
RULES_DIR := $(HOST_ENGINE_DIR)
$(eval $(value HOST_ENGINE_RULES))
ifneq ($(HOST_LIMITS_DIR),$(HOST_ENGINE_DIR))
RULES_DIR := $(HOST_LIMITS_DIR)
$(eval $(value HOST_ENGINE_RULES))
endif
$(HOST_ENGINE_DIR)/%: private HOST_CXXFLAGS := $(call withoutLimits,$(HOST_CXXFLAGS))
$(HOST_ENGINE_DIR)/%: private DEFINES := $(call withoutLimits,$(DEFINES))

# -static: the converter runs without the PC compiler's DLLs on PATH.
$(DLSCENE): $(HOST_OBJS) $(GAME_SRCS_LIST)
	@echo "  HOSTLD  $@"
	@mkdir -p $(@D)
	@# A response file, as for the PC host's link (PC_EXE): the list passes Windows' 32 KB limit.
	$(shell mkdir -p $(@D))$(file >$@.objects,$(if $(shell command -v cygpath 2>/dev/null),$(shell cygpath -m $(HOST_OBJS)),$(HOST_OBJS)))
	$(V)$(HOST_CXX) $(HOST_STATIC) -o $@ @$@.objects

# Runs when a scene, an asset it names, the strings or a game source changed (converterInputs,
# above); it rewrites scenes.cpp only when the result changes, so edited scenes or a different
# START_SCENE recompile it and nothing else does.
# (The fonts and the asset folders are inputs too: Font, Texture and other properties are
# checked against their names.)
# (The generated script files are prerequisites: named here, make keeps them instead of
# deleting them as intermediate files.)
# (After the model run: the scenes' budgets read its models.costs.json rather than encode the
# models' textures a second time.)
SCENES_STAMP := $(BUILDDIR)/scenes.stamp
$(call converterInputs,$(BUILDDIR)/scenes,$(SCENEDIR) $(DUALITY)/fonts $(FONTDIR) $(ARTDIR) $(SOUNDDIR) $(MAPDIR) \
    $(MATERIALDIR) $(MODELDIR) $(EFFECTDIR) $(KEYFRAMEDIR) $(STRINGSFILE),\
    $(START_SCENE) | $(START_SCENE_OTHER) | $(LOW_PROCESSOR_MODE) | $(SCENES) $(FONTS),$(SCENES_CPP))
$(SCENES_CPP): $(SCENES_STAMP)
	@:
$(SCENES_STAMP): $(BUILDDIR)/scenes.inputs $(DLSCENE) $(GEN_SRCS) $(MODELS_CPP) $(MODELS_STAMP)
	@echo "  DLSCENE $(SCENES)"
	$(V)$(DLSCENE) --out $(SCENES_CPP) --registry $(BUILDDIR)/registry.json --art-root "$(ARTDIR)" --sound-root "$(SOUNDDIR)" \
	    --map-root "$(MAPDIR)" --material-root "$(MATERIALDIR)" --model-root "$(MODELDIR)" \
	    --effect-root "$(EFFECTDIR)" --keyframe-root "$(KEYFRAMEDIR)" --model-costs "$(MODELS_CPP:.cpp=.costs.json)" $(if $(strip $(START_SCENE)),--start $(START_SCENE)) \
	    $(if $(strip $(START_SCENE_OTHER)),--start-other $(START_SCENE_OTHER)) \
	    $(if $(filter 1,$(LOW_PROCESSOR_MODE)),--low-processor-mode 1) --strings "$(STRINGSFILE)" $(SCENES) $(FONTS)
	@touch $@

# The type registry and docs only (`build registry`): what the editor runs when a game
# source file is saved (docs/editor-plan.md, section 5.11). Rebuilds the converter
# (the changed game files and a link) and writes registry.json, and docs.json if a
# source changed; no ROM.
.PHONY: registry
registry: $(DLSCENE) $(GEN_SRCS) $(DOCS_JSON)
	@echo "  DLREG   $(BUILDDIR)/registry.json"
	$(V)$(DLSCENE) --registry $(BUILDDIR)/registry.json

# Reference docs for the editor (tools/dldoc; docs/learning/phase-log.md, step 3j): the `///`
# docs of the engine and the game, rewritten when a header or source changes. dldoc
# uses libclang; without it (MSYS2: pacman -S mingw-w64-ucrt-x86_64-clang) the docs are
# skipped and the editor shows what it had. A dldoc already built counts only if it runs (with no
# arguments it prints its usage and exits with 2): one built against another MSYS2 lacks its DLLs
# here and exits with 127, and then the docs are skipped instead of failing the build.
# (strip: the line break before the second $(shell) is a space in its answer.)
HAS_LIBCLANG := $(strip $(if $(wildcard $(DLDOC)),$(shell "$(DLDOC)" >/dev/null 2>&1; test $$? -eq 2 && echo 1),\
                    $(shell $(HOST_CXX) -std=c++20 -fsyntax-only \
                    $(DUALITY)/tools/dldoc/has_libclang.cpp 2>/dev/null && echo 1)))
ifeq ($(HAS_LIBCLANG),1)
DOC_INPUTS := $(shell find -L $(DUALITY)/duality $(SOURCEDIRS) -name '*.h' -o -name '*.cpp' 2>/dev/null)
$(DOCS_JSON): $(DLDOC) $(DOC_INPUTS) $(GEN_SRCS) | $(TABLES_H)
	@echo "  DLDOC   $@"
	@mkdir -p $(@D)
	$(V)$(DLDOC) --out $@ --engine-root "$(DUALITY)/duality" \
	    $(foreach d,$(SOURCEDIRS),--doc-root "$(d)") --doc-root "$(GEN_DIR)"
	@touch $@
else
$(DOCS_JSON):
	@echo "  DLDOC   skipped: no libclang (MSYS2: pacman -S mingw-w64-ucrt-x86_64-clang)"
endif

# Built once for all games, like dlproject; it loads LLVM's DLLs (the UCRT64 environment
# build.cmd starts puts them first on PATH).
$(DLDOC): $(DUALITY)/tools/dldoc/main.cpp $(DUALITY)/tools/dldoc/declaration_reader.cpp \
          $(DUALITY)/tools/dldoc/declaration_reader.h $(DUALITY)/duality/asset_pipeline/source_code/doc_extractor.cpp \
          $(DUALITY)/duality/asset_pipeline/source_code/doc_extractor.h
	@echo "  HOSTLD  [duality] $(notdir $@)"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) -std=c++20 -O1 -I$(DUALITY) -o $@ $(filter %.cpp,$^) -lclang $(STATIC_RUNTIME)

$(SCENES_OBJ): $(SCENES_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Fonts: BDF files baked into one generated .cpp, rewritten only when it changes.
$(call converterInputs,$(BUILDDIR)/fonts,$(DUALITY)/fonts $(FONTDIR),$(FONTS),$(FONTS_CPP))
$(FONTS_CPP): $(BUILDDIR)/fonts.stamp
	@:
$(BUILDDIR)/fonts.stamp: $(BUILDDIR)/fonts.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLFONT  $(notdir $(FONTS))"
	$(V)$(DLSCENE) --fonts-out $(FONTS_CPP) $(FONTS)
	@touch $@

$(FONTS_OBJ): $(FONTS_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Art: every image under ARTDIR baked into one generated .cpp, rewritten only when it
# changes. dlscene finds the files itself (folders may be nested, names may have spaces).
$(call converterInputs,$(BUILDDIR)/art,$(ARTDIR),$(ARTDIR),$(ART_CPP))
$(ART_CPP): $(BUILDDIR)/art.stamp
	@:
$(BUILDDIR)/art.stamp: $(BUILDDIR)/art.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLART   $(ARTDIR)/"
	$(V)$(DLSCENE) --art-out $(ART_CPP) --art-root "$(ARTDIR)" $(TEXTURE_CACHE)
	@touch $@

$(ART_OBJ): $(ART_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Sounds: every file under SOUNDDIR, prepared in build/sounds-ds/ and packed by mmutil
# (DS format) into one generated .cpp, rewritten only when it changes.
$(call converterInputs,$(BUILDDIR)/sound,$(SOUNDDIR),$(SOUNDDIR) $(MMUTIL_NATIVE) $(ROMFS_DIR),$(SOUND_CPP))
$(SOUND_CPP): $(BUILDDIR)/sound.stamp
	@:
$(BUILDDIR)/sound.stamp: $(BUILDDIR)/sound.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLSOUND $(SOUNDDIR)/"
	$(V)$(DLSCENE) --sound-out $(SOUND_CPP) --sound-root "$(SOUNDDIR)" --sound-work $(BUILDDIR)/sounds-ds \
	    --mmutil "$(MMUTIL_NATIVE)" --sound-target ds --stream-out $(ROMFS_DIR)
	@touch $@

$(SOUND_OBJ): $(SOUND_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Maps: every Tiled map under MAPDIR (scenes, tile sets, layer data) in one generated .cpp.
# (The art folder is an input too: a map's tile set may live there.)
$(call converterInputs,$(BUILDDIR)/maps,$(MAPDIR) $(ARTDIR),$(MAPDIR) $(ROMFS_DIR),$(MAPS_CPP))
$(MAPS_CPP): $(BUILDDIR)/maps.stamp
	@:
$(BUILDDIR)/maps.stamp: $(BUILDDIR)/maps.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLMAP   $(MAPDIR)/"
	$(V)$(DLSCENE) --maps-out $(MAPS_CPP) --map-root "$(MAPDIR)" --stream-out $(ROMFS_DIR)
	@touch $@

$(MAPS_OBJ): $(MAPS_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Materials: every MATERIALDIR/NAME.material.json as a StandardMaterial3D (docs/learning/3d.html, section 5h),
# and the models' own materials that no file replaces (section 5j).
$(call converterInputs,$(BUILDDIR)/materials,$(MATERIALDIR) $(ARTDIR) $(MODELDIR),$(MATERIALDIR) $(ARTDIR) $(MODELDIR),$(MATERIALS_CPP))
$(MATERIALS_CPP): $(BUILDDIR)/materials.stamp
	@:
$(BUILDDIR)/materials.stamp: $(BUILDDIR)/materials.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLMAT   $(MATERIALDIR)/"
	$(V)$(DLSCENE) --materials-out $(MATERIALS_CPP) --material-root "$(MATERIALDIR)" --art-root "$(ARTDIR)" --model-root "$(MODELDIR)" $(TEXTURE_CACHE)
	@touch $@

$(MATERIALS_OBJ): $(MATERIALS_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Keyframe animations: every KEYFRAMEDIR/NAME.anim.json as KeyframeAnimations (F6; checked against the
# registry, so after the converter is built).
$(call converterInputs,$(BUILDDIR)/keyframes,$(KEYFRAMEDIR),$(KEYFRAMEDIR),$(KEYFRAMES_CPP))
$(KEYFRAMES_CPP): $(BUILDDIR)/keyframes.stamp
	@:
$(BUILDDIR)/keyframes.stamp: $(BUILDDIR)/keyframes.inputs $(DLSCENE)
	@echo "  DLANIM  $(KEYFRAMEDIR)/"
	$(V)$(DLSCENE) --keyframes-out $(KEYFRAMES_CPP) --keyframe-root "$(KEYFRAMEDIR)"
	@touch $@

$(KEYFRAMES_OBJ): $(KEYFRAMES_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)
# Particle effects: every EFFECTDIR/NAME.effect.json as a ParticleEffect (3D-21).
$(call converterInputs,$(BUILDDIR)/effects,$(EFFECTDIR) $(ARTDIR),$(EFFECTDIR) $(ARTDIR),$(EFFECTS_CPP))
$(EFFECTS_CPP): $(BUILDDIR)/effects.stamp
	@:
$(BUILDDIR)/effects.stamp: $(BUILDDIR)/effects.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLFX    $(EFFECTDIR)/"
	$(V)$(DLSCENE) --effects-out $(EFFECTS_CPP) --effect-root "$(EFFECTDIR)" --art-root "$(ARTDIR)" $(TEXTURE_CACHE)
	@touch $@

$(EFFECTS_OBJ): $(EFFECTS_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Models: every glTF model under MODELDIR (meshes and their 3D textures) in one generated .cpp
# (docs/learning/3d.html, section 5j); their scenes go into the scene run, their materials into materials.cpp.
# It runs only when its inputs changed (MODEL_INPUTS above); the stamp records when. models.cpp
# itself is rewritten only when the result changes, so its time can't serve.
$(MODELS_STAMP): $(MODEL_CONVERTER_OBJS) $(MODEL_INPUTS) $(MODEL_INPUTS_LIST) | $(DLSCENE)
	@echo "  DLMODEL $(MODELDIR)/"
	$(V)$(DLSCENE) --models-out $(MODELS_CPP) --model-root "$(MODELDIR)" --art-root "$(ARTDIR)" $(TEXTURE_CACHE)
	@touch $@

$(MODELS_CPP): $(MODELS_STAMP)
	@test -f $@ || { echo "  DLMODEL $(MODELDIR)/"; \
	    $(DLSCENE) --models-out $@ --model-root "$(MODELDIR)" --art-root "$(ARTDIR)" $(TEXTURE_CACHE); }

$(MODELS_OBJ): $(MODELS_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# REPLAY's script as a string, and the call that starts it while the program starts (input_replay.h).
# Rewritten only when it changes.
ifneq ($(strip $(REPLAY)),)
$(REPLAY_CPP): FORCE
	@test -f "$(REPLAY)" || { echo "duality.mk: REPLAY: no file $(REPLAY)"; exit 1; }
	@mkdir -p $(@D)
	@{ printf '// Generated by duality.mk from REPLAY=%s (duality/input_replay.h).\n' "$(REPLAY)"; \
	   printf '#include "duality/input_replay.h"\n\nstatic const char script[] = R"dlreplay('; \
	   cat "$(REPLAY)"; \
	   printf ')dlreplay";\nstatic const bool started = startReplay(script, "%s");\n' \
	       "$(notdir $(REPLAY))"; \
	   $(if $(filter 1,$(PROFILE)),printf '\n#include "duality/platform/nds/sampling_profiler.h"\nstatic const bool profiled = profileReplay(sampling_profiler::start, sampling_profiler::finish);\n';) \
	   } > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

endif

# CHECKS' list and every script it names, as strings (replay_checks.h).
ifneq ($(strip $(CHECKS)),)
$(REPLAY_CPP): FORCE
	@test -f "$(CHECKS)" || { echo "duality.mk: CHECKS: no file $(CHECKS)"; exit 1; }
	@mkdir -p $(@D)
	@names=$$(sed 's/#.*//' "$(CHECKS)" | awk 'NF > 1 { print $$2 }' | sort -u); \
	 for n in $$names; do \
	     test -f "$(dir $(CHECKS))$$n" || { echo "duality.mk: $(CHECKS): no script $(dir $(CHECKS))$$n"; exit 1; }; \
	 done; \
	 { printf '// Generated by duality.mk from CHECKS=%s (duality/replay_checks.h).\n' "$(CHECKS)"; \
	   printf '#include "duality/replay_checks.h"\n\nstatic const ReplayCheckScript scripts[] = {\n'; \
	   for n in $$names; do \
	       printf '{"%s", R"dlreplay(' "$$n"; cat "$(dir $(CHECKS))$$n"; printf ')dlreplay"},\n'; \
	   done; \
	   printf '};\nstatic const char list[] = R"dlreplay('; cat "$(CHECKS)"; \
	   printf ')dlreplay";\nstatic const bool started = startReplayChecks(list, scripts, sizeof scripts / sizeof *scripts);\n'; \
	 } > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@
endif

ifneq ($(strip $(REPLAY)$(CHECKS)),)
$(REPLAY_OBJ): $(REPLAY_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)
endif

# The game's name (platform::gameName), rewritten only when it changes.
$(NAME_CPP): FORCE
	@mkdir -p $(@D)
	@printf 'namespace platform { extern const char *const gameName = "%s"; }\n' "$(SAVE_NAME)" > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

$(NAME_OBJ): $(NAME_CPP)
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# Input actions: the game's input.json (if any) as registrations in one generated .cpp.
$(call converterInputs,$(BUILDDIR)/input,$(INPUTFILE),$(INPUTFILE),$(INPUT_CPP))
$(INPUT_CPP): $(BUILDDIR)/input.stamp
	@:
$(BUILDDIR)/input.stamp: $(BUILDDIR)/input.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	$(V)$(DLSCENE) --input-out $(INPUT_CPP) --input "$(INPUTFILE)"
	@touch $@

$(INPUT_OBJ): $(INPUT_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The data tables: the game's data/ folder (if any) as tables.h and tables.cpp, shared by the DS,
# the PC host and dlscene. dltables is dlscene without the game's sources (CONVERTER_OBJS): those
# include tables.h, so dlscene can't be linked before it exists. The game's objects find the header
# through an -I of their own (`private`: not the engine's, whose shared folders are named by their
# flags) and wait for it before their first build; after that their .d files track it.
DLTABLES := $(HOSTDIR)/dltables.exe
$(DLTABLES): $(CONVERTER_OBJS)
	@echo "  HOSTLD  $@"
	@# The folder is made by $(shell), not by an mkdir line: make expands every line of a recipe
	@# before it runs the first, so $(file) writes before an mkdir line would have run (all four
	@# response files here).
	$(shell mkdir -p $(@D))$(file >$@.objects,$(if $(shell command -v cygpath 2>/dev/null),$(shell cygpath -m $(CONVERTER_OBJS)),$(CONVERTER_OBJS)))
	$(V)$(HOST_CXX) $(HOST_STATIC) -o $@ @$@.objects
$(call converterInputs,$(TABLES_DIR)/data,$(DATADIR),$(DATADIR),$(TABLES_CPP))
$(TABLES_H) $(TABLES_CPP): $(TABLES_DIR)/data.stamp
	@:
$(TABLES_DIR)/data.stamp: $(TABLES_DIR)/data.inputs $(CONVERTER_OBJS) | $(DLTABLES)
	@mkdir -p $(@D)
	$(V)$(DLTABLES) --tables-out $(TABLES_DIR) --data "$(DATADIR)"
	@touch $@
$(GAME_OBJS): private CXXFLAGS += -I$(TABLES_DIR)
$(GAME_OBJS): | $(TABLES_H)
$(filter $(HOSTDIR)/game$(GAME_VARIANT)/%,$(HOST_OBJS)): private HOST_CXXFLAGS += -I$(TABLES_DIR)
$(filter $(HOSTDIR)/game$(GAME_VARIANT)/%,$(HOST_OBJS)): | $(TABLES_H)

# dlscene links the game's sources, which use the rows.
$(HOSTDIR)/tables.cpp.o: $(TABLES_CPP)
	@echo "  HOSTCXX $<"
	$(V)$(HOST_CXX) $(HOST_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(TABLES_OBJ): $(TABLES_CPP)
	@echo "  CXX     $<"
	$(V)$(CXX) $(CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

.PHONY: FORCE
FORCE:

# --- PC host (phase 2): `build pc`, then build/pc/NAME(.exe) --------------------------
#
# The same game and engine for the PC: everything except platform/nds, plus
# platform/pc (SDL3) and the converter (the PC reads scene files directly).
# SDL3: third_party/sdl3/sdl3.mk (built from third_party/ on Linux; MSYS2 UCRT64's on Windows).
#
#   build pc            -O1, debug info, UBSan            -> build/pc/
#   build pc DEBUG=1    -O0 (stepping follows the source)  -> build/pc-debug/  (VS Code's F5)
#
# UBSan (undefined-behaviour checks) is always on in the PC host, in trap mode: a failed
# check (signed overflow, shift too wide, misaligned pointer, index out of bounds, ...)
# stops the program at the faulty line under a debugger; without one, the crash handler
# (platform/pc/panic.cpp) reports it. No runtime library is needed.

DEBUG          ?= 0
PCDIR          := $(BUILDDIR)/pc$(if $(filter 1,$(DEBUG)),-debug)
PC_OPT         := $(if $(filter 1,$(DEBUG)),-O0 -g3,-O1 -g)
PC_UBSAN       := -fsanitize=undefined -fsanitize-undefined-trap-on-error
EXE_SUFFIX     := $(if $(filter Windows_NT,$(OS)),.exe,)
PC_EXE         := $(PCDIR)/$(NAME)$(EXE_SUFFIX)
PC_ENGINE_SRCS := $(shell find -L $(DUALITY)/duality -name "*.cpp" -not -path "*/platform/nds/*") $(INKCPP_SRCS)
PC_START_CPP   := $(PCDIR)/start_scene.cpp
PC_FONTS_CPP   := $(PCDIR)/fonts.cpp
PC_ART_CPP     := $(PCDIR)/art.cpp
PC_SOUND_CPP   := $(PCDIR)/sound.cpp
PC_INPUT_CPP   := $(PCDIR)/input.cpp
PC_MAPS_CPP    := $(PCDIR)/maps.cpp
PC_MATERIALS_CPP := $(PCDIR)/materials.cpp
PC_EFFECTS_CPP := $(PCDIR)/effects.cpp
PC_KEYFRAMES_CPP := $(PCDIR)/keyframes.cpp
PC_MODELS_CPP  := $(PCDIR)/models.cpp
PC_NAME_CPP    := $(PCDIR)/game_name.cpp
# Maxmod's headless player (C), the PC host's sound (third_party/maxmod/README.md).
HOST_CC        ?= gcc
MAXMOD_SRCS    := $(wildcard $(DUALITY)/third_party/maxmod/source/*/*.c)
# Dear ImGui (third_party/imgui/README.md): the resource monitor's window (F4,
# pc_tools/monitor/), with its SDL3 and SDL_Renderer backends.
IMGUI_DIR      := $(DUALITY)/third_party/imgui
IMGUI_SRCS     := $(addprefix $(IMGUI_DIR)/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp \
                    backends/imgui_impl_sdl3.cpp backends/imgui_impl_sdlrenderer3.cpp)

# SDL3: built from third_party/sdl3 and linked statically on Linux, the system's elsewhere
# (third_party/sdl3/sdl3.mk; editor.mk builds the same library in the same place).
SDL3_ROOT := $(DUALITY)
include $(DUALITY)/third_party/sdl3/sdl3.mk
ifneq ($(filter pc,$(MAKECMDGOALS)),)
    SDL_CFLAGS := $(SDL3_CFLAGS)
    SDL_LIBS   := $(SDL3_LIBS)
    # Windows sockets, for local wireless between games on one PC (platform/pc/local_link/).
    PC_SOCKET_LIBS := $(if $(filter Windows_NT,$(OS)),-lws2_32)
    ifeq ($(strip $(SDL_LIBS)),)
        $(error duality.mk: SDL3 not found by pkg-config. Windows: pacman -S mingw-w64-ucrt-x86_64-sdl3; macOS: brew install sdl3)
    endif
endif

PC_CXXFLAGS := -std=c++20 $(PC_OPT) $(PC_UBSAN) -Wall -I$(DUALITY) -I. $(SDL_CFLAGS) $(DEFINES) \
               -I$(DUALITY)/third_party/maxmod/include -I$(IMGUI_DIR) $(INKCPP_INCLUDES)
# The DS display model (rule below): -O2 and no UBSan, except in `build pc DEBUG=1`.
DS_DISPLAY_CXXFLAGS := $(filter-out $(PC_OPT) $(PC_UBSAN),$(PC_CXXFLAGS)) $(if $(filter 1,$(DEBUG)),$(PC_OPT),-O2 -g)
# ImGui as its own build compiles it: no UBSan, no warnings (vendored code).
IMGUI_CXXFLAGS := -std=c++20 $(PC_OPT) -I$(IMGUI_DIR) $(SDL_CFLAGS)
# Maxmod as its own build compiles it (C, wrapping arithmetic; no UBSan in vendored code).
MAXMOD_CFLAGS := -std=gnu2x $(PC_OPT) -fwrapv -D__HEADLESS__ -I$(DUALITY)/third_party/maxmod/include \
                 -I$(DUALITY)/third_party/maxmod/source

# The shared engine objects' folder (only `build pc` computes it: it needs SDL's flags).
ifneq ($(filter pc,$(MAKECMDGOALS)),)
    PC_ENGINE_FLAGS := $(HOST_CXX) $(PC_CXXFLAGS) $(HOST_CC) $(MAXMOD_CFLAGS) $(IMGUI_CXXFLAGS) $(DS_DISPLAY_CXXFLAGS)
    PC_ENGINE_DIR := $(call engineDir,pc,$(call withoutLimits,$(PC_ENGINE_FLAGS)))
    PC_LIMITS_DIR := $(call engineDir,pc,$(PC_ENGINE_FLAGS))
endif

# Every set of flags leaves its own engine folder (100 MB or more for the PC), and old ones are never
# used again once the flags change. Each build touches FOLDER/.used in the folders it uses and removes
# a folder whose .used is older than ENGINE_KEEP_DAYS: at worst a game unbuilt that long recompiles
# the engine once. A folder without .used (made before this rule) gets one, so it has the full time.
ENGINE_KEEP_DAYS ?= 14
ifeq ($(filter clean clean-engine,$(MAKECMDGOALS)),)
$(shell for d in $(sort $(DS_ENGINE_DIR) $(DS_LIMITS_DIR) $(HOST_ENGINE_DIR) $(HOST_LIMITS_DIR) $(PC_ENGINE_DIR) $(PC_LIMITS_DIR)); do mkdir -p $$d && touch $$d/.used; done; \
        for d in $(ENGINE_ROOT)/*/; do \
            if [ ! -f $$d.used ]; then touch $$d.used; \
            elif [ -n "$$(find $$d.used -mtime +$(ENGINE_KEEP_DAYS))" ]; then rm -rf $$d; fi; \
        done)
endif
PC_GAME_OBJS   := $(patsubst %.cpp,$(PCDIR)/game$(GAME_VARIANT)/%.cpp.o,$(GAME_SRCS)) \
                  $(PC_START_CPP).o $(PC_FONTS_CPP).o $(PC_ART_CPP).o $(PC_SOUND_CPP).o $(PC_INPUT_CPP).o $(PCDIR)/tables.cpp.o \
                  $(PC_MAPS_CPP).o $(PC_MATERIALS_CPP).o $(PC_EFFECTS_CPP).o $(PC_KEYFRAMES_CPP).o $(PC_MODELS_CPP).o $(PC_NAME_CPP).o
PC_ENGINE_OBJS := $(call engineObjects,$(PC_ENGINE_SRCS) $(MAXMOD_SRCS) $(PTEXCONV_SRCS) $(CGLTF_SRCS) $(MESHOPT_SRCS) $(IMGUI_SRCS),$(PC_ENGINE_DIR),$(PC_LIMITS_DIR))
# The resource monitor's IBM Plex fonts as C++ arrays (pc_tools/monitor/monitor_style.cpp), written
# by embed_bytes, which editor.mk builds in the same place: what #embed would do, for compilers without it.
EMBED_BYTES    := $(DUALITY)/build/tools/embed_bytes$(EXE_SUFFIX)
PC_FONTS_DATA_CPP := $(PC_ENGINE_DIR)/gen/ibm_plex_fonts.cpp
PLEX           := $(DUALITY)/third_party/ibm-plex
PC_ENGINE_OBJS += $(PC_FONTS_DATA_CPP).o
PC_OBJS        := $(PC_GAME_OBJS) $(PC_ENGINE_OBJS)

# A build that must compile much of the engine says so first, with the count: it takes minutes. The editor
# reads this line and counts the files off (editor/project/builds/engine_compile_progress.h). Fewer than 20
# files take seconds: no line. Nor on a pass before build/project.mk (no NAME yet) or the limits' list
# (LIMITS_KNOWN) exists. A changed header isn't counted: only make's own run finds those files.
ENGINE_BUILD_OBJS := $(if $(filter registry pc,$(MAKECMDGOALS)),$(CONVERTER_OBJS)) \
                     $(if $(filter pc,$(MAKECMDGOALS)),$(PC_ENGINE_OBJS)) \
                     $(if $(filter-out all,$(MAKECMDGOALS)),,$(CONVERTER_OBJS) $(ENGINE_OBJS) $(LOCAL_PLAY_OBJS))
ENGINE_MISSING    := $(if $(and $(strip $(NAME)),$(LIMITS_KNOWN)),$(filter-out $(wildcard $(ENGINE_BUILD_OBJS)),$(ENGINE_BUILD_OBJS)))
ifneq ($(word 20,$(ENGINE_MISSING)),)
    $(info $()  ENGINE  $(words $(ENGINE_MISSING)) engine files to compile: the first build with these settings, later ones reuse them)
endif
# Generated objects include engine headers too: rebuilt when the engine limits change (LIMITS_LIST).
$(PC_GAME_OBJS) $(SCENES_OBJ) $(FONTS_OBJ) $(ART_OBJ) $(SOUND_OBJ) $(INPUT_OBJ) $(TABLES_OBJ) $(MAPS_OBJ) $(MATERIALS_OBJ) \
    $(EFFECTS_OBJ) $(KEYFRAMES_OBJ) $(MODELS_OBJ) $(NAME_OBJ) $(REPLAY_OBJ): $(LIMITS_LIST)

# Windows: the MSYS2 DLLs the PC host needs (SDL3, the threads runtime) beside it, so it starts
# however it is started (the editor's Play from a pinned shortcut, Explorer), without MSYS2 on PATH.
PC_DLLS := $(if $(filter Windows_NT,$(OS)),$(patsubst /ucrt64/bin/%,$(PCDIR)/%,$(wildcard /ucrt64/bin/SDL3.dll /ucrt64/bin/libiconv-2.dll /ucrt64/bin/libwinpthread-1.dll)))

.PHONY: pc
pc: $(PC_EXE) $(PC_DLLS) $(STORY_BINS) $(STRINGS_STAMP) $(FILES_STAMP)

$(PCDIR)/%.dll: /ucrt64/bin/%.dll
	@echo "  COPY    $@"
	@mkdir -p $(@D)
	@cp $< $@

$(EMBED_BYTES): $(DUALITY)/tools/embed_bytes/main.cpp $(DUALITY)/tools/embed_bytes/byte_array.h
	@echo "  HOSTCXX $@"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) -std=c++20 -O1 -I$(DUALITY) $(HOST_STATIC) -o $@ $(DUALITY)/tools/embed_bytes/main.cpp

$(PC_FONTS_DATA_CPP): $(EMBED_BYTES) $(PLEX)/IBMPlexSans-Regular.ttf $(PLEX)/IBMPlexSans-SemiBold.ttf $(PLEX)/IBMPlexMono-Regular.ttf
	@echo "  EMBED   ibm_plex_fonts.cpp"
	@mkdir -p $(@D)
	$(V)$(EMBED_BYTES) $@ PLEX_SANS $(PLEX)/IBMPlexSans-Regular.ttf PLEX_SANS_BOLD $(PLEX)/IBMPlexSans-SemiBold.ttf \
	    PLEX_MONO $(PLEX)/IBMPlexMono-Regular.ttf

# Data only: no optimisation or checks to spend time on. (More specific than the engine's rule.)
$(PC_FONTS_DATA_CPP).o: $(PC_FONTS_DATA_CPP)
	@echo "  PCCXX   [duality] ibm_plex_fonts.cpp"
	$(V)$(HOST_CXX) -std=c++20 -O0 $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(PC_EXE): $(PC_OBJS) $(GAME_SRCS_LIST) $(SDL3_LIB)
	@echo "  PCLD    $@"
	@# The objects go in a response file: listed on the command line they pass Windows' 32 KB
	@# limit ("Argument list too long") once a game and the engine have enough of them. MSYS2
	@# converts /c/... paths on a command line, not inside a file, so they are written as C:/...
	$(shell mkdir -p $(@D))$(file >$@.objects,$(if $(shell command -v cygpath 2>/dev/null),$(shell cygpath -m $(PC_OBJS)),$(PC_OBJS)))
	@# Windows can't overwrite a running program but can rename it: the game running now (the editor's
	@# Restart on save) keeps running under the other name.
	@if [ -f $@ ]; then mv -f $@ $@.previous || true; fi
	$(V)$(HOST_CXX) -o $@ @$@.objects $(SDL_LIBS) $(PC_SOCKET_LIBS) $(STATIC_RUNTIME)

$(PCDIR)/game$(GAME_VARIANT)/%.cpp.o: %.cpp $(LIMITS_LIST)
	@echo "  PCCXX   $<"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

define PC_ENGINE_RULES
$(RULES_DIR)/%.cpp.o: $(DUALITY)/%.cpp
	@echo "  PCCXX   [duality] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# (More specific than the rule above.) The DS display model works pixel by pixel and was most of
# a frame's time at -O1 with UBSan; -O2 without it. The tests still build it with UBSan.
$(RULES_DIR)/duality/platform/pc/ds_display/%.cpp.o: $(DUALITY)/duality/platform/pc/ds_display/%.cpp
	@echo "  PCCXX   [duality] platform/pc/ds_display/$*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(DS_DISPLAY_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# (More specific than the rule above, so make picks it for ImGui's files.)
$(RULES_DIR)/third_party/imgui/%.cpp.o: $(IMGUI_DIR)/%.cpp
	@echo "  PCCXX   [imgui] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(IMGUI_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/third_party/inkcpp/%.cpp.o: $(DUALITY)/third_party/inkcpp/%.cpp
	@echo "  PCCXX   [inkcpp] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(INKCPP_FLAGS) $(DEFINES) $(PC_OPT) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/third_party/meshoptimizer/%.cpp.o: $(DUALITY)/third_party/meshoptimizer/%.cpp
	@echo "  PCCXX   [meshoptimizer] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(HOST_CXX) $(MESHOPT_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/third_party/cgltf/%.c.o: $(DUALITY)/third_party/cgltf/%.c
	@echo "  PCCC    [cgltf] $*.c"
	@mkdir -p $(@D)
	$(V)$(HOST_CC) $(CGLTF_CFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/third_party/ptexconv/%.c.o: $(DUALITY)/third_party/ptexconv/%.c
	@echo "  PCCC    [ptexconv] $*.c"
	@mkdir -p $(@D)
	$(V)$(HOST_CC) $(PTEXCONV_CFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

$(RULES_DIR)/%.c.o: $(DUALITY)/%.c
	@echo "  PCCC    [duality] $*.c"
	@mkdir -p $(@D)
	$(V)$(HOST_CC) $(MAXMOD_CFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)
endef
# (Only `build pc` has the folders' names.)
ifneq ($(filter pc,$(MAKECMDGOALS)),)
RULES_DIR := $(PC_ENGINE_DIR)
$(eval $(value PC_ENGINE_RULES))
ifneq ($(PC_LIMITS_DIR),$(PC_ENGINE_DIR))
RULES_DIR := $(PC_LIMITS_DIR)
$(eval $(value PC_ENGINE_RULES))
endif
$(PC_ENGINE_DIR)/%: private PC_CXXFLAGS := $(call withoutLimits,$(PC_CXXFLAGS))
$(PC_ENGINE_DIR)/%: private DS_DISPLAY_CXXFLAGS := $(call withoutLimits,$(DS_DISPLAY_CXXFLAGS))
$(PC_ENGINE_DIR)/%: private DEFINES := $(call withoutLimits,$(DEFINES))
endif

# The converters below run only when their inputs changed, as for the DS (converterInputs).
ifneq ($(filter pc,$(MAKECMDGOALS)),)
$(call converterInputs,$(PCDIR)/fonts,$(DUALITY)/fonts $(FONTDIR),$(FONTS),$(PC_FONTS_CPP))
$(call converterInputs,$(PCDIR)/art,$(ARTDIR),$(ARTDIR),$(PC_ART_CPP))
$(call converterInputs,$(PCDIR)/sound,$(SOUNDDIR),$(SOUNDDIR) $(MMUTIL_NATIVE) $(ROMFS_DIR),$(PC_SOUND_CPP))
$(call converterInputs,$(PCDIR)/maps,$(MAPDIR) $(ARTDIR),$(MAPDIR) $(ROMFS_DIR),$(PC_MAPS_CPP))
$(call converterInputs,$(PCDIR)/materials,$(MATERIALDIR) $(ARTDIR) $(MODELDIR),$(MATERIALDIR) $(ARTDIR) $(MODELDIR),$(PC_MATERIALS_CPP))
$(call converterInputs,$(PCDIR)/keyframes,$(KEYFRAMEDIR),$(KEYFRAMEDIR),$(PC_KEYFRAMES_CPP))
$(call converterInputs,$(PCDIR)/effects,$(EFFECTDIR) $(ARTDIR),$(EFFECTDIR) $(ARTDIR),$(PC_EFFECTS_CPP))
$(call converterInputs,$(PCDIR)/input,$(INPUTFILE),$(INPUTFILE),$(PC_INPUT_CPP))
endif

# START_SCENE as a symbol, like the DS's generated scenes.cpp; rewritten only when it changes.
$(PC_START_CPP): FORCE
	@mkdir -p $(@D)
	@printf 'extern const char *const dlStartScene = "%s";\nextern const char *const dlStartSceneOther = "%s";\nextern const bool dlLowProcessorMode = %s;\n' \
	    "$(START_SCENE)" "$(START_SCENE_OTHER)" "$(if $(filter 1,$(LOW_PROCESSOR_MODE)),true,false)" > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

$(PC_START_CPP).o: $(PC_START_CPP)
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The game's name, as for the DS.
$(PC_NAME_CPP): FORCE
	@mkdir -p $(@D)
	@printf 'namespace platform { extern const char *const gameName = "%s"; }\n' "$(NAME)" > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

$(PC_NAME_CPP).o: $(PC_NAME_CPP)
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The fonts, as for the DS (the PC host reads scene files itself, but fonts are compiled in).
$(PC_FONTS_CPP): $(PCDIR)/fonts.stamp
	@:
$(PCDIR)/fonts.stamp: $(PCDIR)/fonts.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLFONT  $(notdir $(FONTS))"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --fonts-out $(PC_FONTS_CPP) $(FONTS)
	@touch $@

$(PC_FONTS_CPP).o: $(PC_FONTS_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The art, as for the DS (compiled in; art changes need a rebuild, unlike scenes).
$(PC_ART_CPP): $(PCDIR)/art.stamp
	@:
$(PCDIR)/art.stamp: $(PCDIR)/art.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLART   $(ARTDIR)/"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --art-out $(PC_ART_CPP) --art-root "$(ARTDIR)" $(TEXTURE_CACHE)
	@touch $@

$(PC_ART_CPP).o: $(PC_ART_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The sounds, packed in the PC format (mmutil without -d: what headless Maxmod reads).
$(PC_SOUND_CPP): $(PCDIR)/sound.stamp
	@:
$(PCDIR)/sound.stamp: $(PCDIR)/sound.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLSOUND $(SOUNDDIR)/"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --sound-out $(PC_SOUND_CPP) --sound-root "$(SOUNDDIR)" --sound-work $(PCDIR)/sounds \
	    --mmutil "$(MMUTIL_NATIVE)" --sound-target pc --stream-out $(ROMFS_DIR)
	@touch $@

$(PC_SOUND_CPP).o: $(PC_SOUND_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The maps, as for the DS: compiled in (the PC host doesn't reload them yet).
$(PC_MAPS_CPP): $(PCDIR)/maps.stamp
	@:
$(PCDIR)/maps.stamp: $(PCDIR)/maps.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLMAP   $(MAPDIR)/"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --maps-out $(PC_MAPS_CPP) --map-root "$(MAPDIR)" --stream-out $(ROMFS_DIR)
	@touch $@

$(PC_MAPS_CPP).o: $(PC_MAPS_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The materials, as for the DS: compiled in (a change needs a rebuild).
$(PC_MATERIALS_CPP): $(PCDIR)/materials.stamp
	@:
$(PCDIR)/materials.stamp: $(PCDIR)/materials.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLMAT   $(MATERIALDIR)/"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --materials-out $(PC_MATERIALS_CPP) --material-root "$(MATERIALDIR)" --art-root "$(ARTDIR)" --model-root "$(MODELDIR)" $(TEXTURE_CACHE)
	@touch $@

$(PC_MATERIALS_CPP).o: $(PC_MATERIALS_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The keyframe animations, as for the DS: compiled in.
$(PC_KEYFRAMES_CPP): $(PCDIR)/keyframes.stamp
	@:
$(PCDIR)/keyframes.stamp: $(PCDIR)/keyframes.inputs $(DLSCENE)
	@echo "  DLANIM  $(KEYFRAMEDIR)/"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --keyframes-out $(PC_KEYFRAMES_CPP) --keyframe-root "$(KEYFRAMEDIR)"
	@touch $@

$(PC_KEYFRAMES_CPP).o: $(PC_KEYFRAMES_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)
# The particle effects, as for the DS: compiled in.
$(PC_EFFECTS_CPP): $(PCDIR)/effects.stamp
	@:
$(PCDIR)/effects.stamp: $(PCDIR)/effects.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@echo "  DLFX    $(EFFECTDIR)/"
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --effects-out $(PC_EFFECTS_CPP) --effect-root "$(EFFECTDIR)" --art-root "$(ARTDIR)" $(TEXTURE_CACHE)
	@touch $@

$(PC_EFFECTS_CPP).o: $(PC_EFFECTS_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The models: the DS build's models.cpp, which is the same file (the converter writes one for both),
# copied rather than converted a second time. Copied only when it differs, so an unchanged
# conversion doesn't recompile it. Compiled in (a change needs a rebuild; the PC host makes their
# scenes itself, like the maps').
$(PC_MODELS_CPP): $(MODELS_CPP)
	@mkdir -p $(@D)
	@cmp -s $< $@ || cp $< $@

$(PC_MODELS_CPP).o: $(PC_MODELS_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The input actions, as for the DS.
$(PC_INPUT_CPP): $(PCDIR)/input.stamp
	@:
$(PCDIR)/input.stamp: $(PCDIR)/input.inputs $(CONVERTER_OBJS) | $(DLSCENE)
	@mkdir -p $(@D)
	$(V)$(DLSCENE) --input-out $(PC_INPUT_CPP) --input "$(INPUTFILE)"
	@touch $@

$(PC_INPUT_CPP).o: $(PC_INPUT_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# The data tables' rows (the header and .cpp are the DS's, in TABLES_DIR).
$(PC_GAME_OBJS): private PC_CXXFLAGS += -I$(TABLES_DIR)
$(PC_GAME_OBJS): | $(TABLES_H)
$(PCDIR)/tables.cpp.o: $(TABLES_CPP)
	@echo "  PCCXX   $<"
	$(V)$(HOST_CXX) $(PC_CXXFLAGS) $(COMPILE_FLAGS_TO_TEMP)
	$(FINISH_OBJECT)

# make rebuilds when files change, not when flags do. The flags are written to a file
# (rewritten only when they differ) that the game's objects depend on, so switching
# e.g. UBSan on rebuilds everything that was compiled without it. (The shared engine
# objects need no such file: other flags are another folder.)
PC_FLAGS_FILE := $(PCDIR)/flags.txt
# (make expands a recipe's functions before running any of its commands, so the
# folder is created by $(shell), in order, rather than by a mkdir command.)
$(PC_FLAGS_FILE): FORCE
	$(shell mkdir -p $(@D))
	$(file >$@.tmp,$(HOST_CXX) $(PC_CXXFLAGS) $(SDL_LIBS))
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@
$(PC_GAME_OBJS): $(PC_FLAGS_FILE)

clean:
	@echo "  CLEAN"
	$(V)rm -rf $(BUILDDIR) $(ROM)

# The shared engine objects, for every game (they rebuild on the next build).
clean-engine:
	@echo "  CLEAN   $(ENGINE_ROOT)/"
	$(V)rm -rf $(ENGINE_ROOT)

# Header dependencies recorded by the compiler (-MMD): changing a header
# rebuilds every file that includes it.
-include $(DEPS) $(PC_OBJS:.o=.d)
