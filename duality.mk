# duality.mk: the complete build for a DS game (or example) using duality.
#
# A game's Makefile sets a few variables, then includes this file:
#
#   NAME          := mygame           # ROM file name (mygame.nds)
#   GAME_TITLE    := My Game          # shown in the DS menu
#   GAME_SUBTITLE := A subtitle       # optional
#   GAME_AUTHOR   := someone          # optional
#   GAME_ICON     := icon.bmp         # optional, 32x32 BMP; defaults to duality's icon
#   SOURCEDIRS    := source           # game code, searched recursively (default: source)
#   DUALITY       := ../duality       # path to this repository
#   include $(DUALITY)/duality.mk
#
# Engine sources are compiled as part of every game's build (not as a prebuilt
# library): a static library would let the linker drop self-registering code
# that nothing references directly, which the type registry relies on.
#
# Adapted from the BlocksDS ARM9 template (CC0, Antonio Nino Diaz), reduced to
# what duality uses: C++20, no asset conversion, optional NitroFS.

# --- Toolchain ------------------------------------------------------------------

BLOCKSDS            ?= /opt/blocksds/core
WONDERFUL_TOOLCHAIN ?= /opt/wonderful
ARM_NONE_EABI_PATH  ?= $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-arm-none-eabi/bin/

PREFIX  := $(ARM_NONE_EABI_PATH)arm-none-eabi-
CC      := $(PREFIX)gcc
CXX     := $(PREFIX)g++
NDSTOOL := $(BLOCKSDS)/tools/ndstool/ndstool

# --- Defaults for the game's settings -------------------------------------------

GAME_SUBTITLE ?=
GAME_AUTHOR   ?=
GAME_ICON     ?= $(DUALITY)/tools/icon.bmp
SOURCEDIRS    ?= source
NITROFSDIR    ?=

ifeq ($(strip $(NAME)),)
    $(error duality.mk: set NAME before including duality.mk)
endif
ifeq ($(strip $(DUALITY)),)
    $(error duality.mk: set DUALITY (path to the duality repository) before including duality.mk)
endif

# --- Files ------------------------------------------------------------------------

BUILDDIR := build
ELF      := $(BUILDDIR)/$(NAME).elf
MAP      := $(BUILDDIR)/$(NAME).map
ROM      := $(NAME).nds

GAME_SRCS   := $(shell find -L $(SOURCEDIRS) -name "*.cpp")
# duality/tools/ is PC-only code (scene writer, converter): never part of the ROM.
ENGINE_SRCS := $(shell find -L $(DUALITY)/duality -name "*.cpp" -not -path "*/duality/tools/*")

# Game sources build into build/game/..., engine sources into build/engine/...,
# so engine paths outside the project folder never leak out of build/.
GAME_OBJS   := $(patsubst %.cpp,$(BUILDDIR)/game/%.cpp.o,$(GAME_SRCS))
ENGINE_OBJS := $(patsubst $(DUALITY)/%.cpp,$(BUILDDIR)/engine/%.cpp.o,$(ENGINE_SRCS))
OBJS        := $(GAME_OBJS) $(ENGINE_OBJS)
DEPS        := $(OBJS:.o=.d)

# --- Flags --------------------------------------------------------------------------

ARCH     := -mthumb -mcpu=arm946e-s+nofp
SPECS    := $(BLOCKSDS)/sys/crts/ds_arm9.specs
ARM7ELF  := $(BLOCKSDS)/sys/arm7/main_core/arm7_minimal.elf
LIBDIRS  := $(BLOCKSDS)/libs/libnds
LIBS     := -lnds9 -lstdc++ -lc

# Includes: "duality/..." from the engine, game headers relative to the game folder.
INCLUDEFLAGS := -I$(DUALITY) -I. $(foreach path,$(LIBDIRS),-I$(path)/include)
WARNFLAGS    := -Wall -Wno-unused-but-set-variable -Wunused-result

CXXFLAGS += -std=gnu++20 $(WARNFLAGS) $(INCLUDEFLAGS) $(DEFINES) $(ARCH) -O2 \
            -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
            -specs=$(SPECS)

LDFLAGS := $(ARCH) $(foreach path,$(LIBDIRS),-L$(path)/lib) -Wl,-Map,$(MAP) $(DEFINES) \
           -Wl,--start-group $(LIBS) -Wl,--end-group -specs=$(SPECS)

ifeq ($(VERBOSE),1)
    V :=
else
    V := @
endif

# --- Targets ------------------------------------------------------------------------

.PHONY: all clean

all: $(ROM)

ifeq ($(strip $(GAME_SUBTITLE)),)
    GAME_FULL_TITLE := $(GAME_TITLE);$(GAME_AUTHOR)
else
    GAME_FULL_TITLE := $(GAME_TITLE);$(GAME_SUBTITLE);$(GAME_AUTHOR)
endif

ifneq ($(strip $(NITROFSDIR)),)
    NDSTOOL_ARGS := -d $(NITROFSDIR)
    $(ROM): $(NITROFSDIR)
endif

$(ROM): $(ELF)
	@echo "  NDSTOOL $@"
	$(V)$(NDSTOOL) -c $@ -7 $(ARM7ELF) -9 $(ELF) -b $(GAME_ICON) "$(GAME_FULL_TITLE)" $(NDSTOOL_ARGS)

$(ELF): $(OBJS)
	@echo "  LD      $@"
	$(V)$(CC) -o $@ $(OBJS) $(LDFLAGS)

$(BUILDDIR)/game/%.cpp.o: %.cpp
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	$(V)$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(BUILDDIR)/engine/%.cpp.o: $(DUALITY)/%.cpp
	@echo "  CXX     [duality] $*.cpp"
	@mkdir -p $(@D)
	$(V)$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

clean:
	@echo "  CLEAN"
	$(V)rm -rf $(BUILDDIR) $(ROM)

# Header dependencies recorded by the compiler (-MMD): changing a header
# rebuilds every file that includes it.
-include $(DEPS)
