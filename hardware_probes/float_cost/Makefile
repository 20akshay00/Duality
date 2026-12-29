# Float cost probe: raw libnds, no engine code but core/math/scalar/fixed.h. Build with build.cmd here.

NAME          := duality-float-cost
GAME_TITLE    := Duality float cost
GAME_SUBTITLE := fx12 against float
GAME_AUTHOR   := duality
GAME_ICON     := ../../tools/icon.bmp

SOURCEDIRS    := source
INCLUDEDIRS   := ../..
CXXFLAGS      := -std=gnu++20
# The operands and results are in DTCM; the default 4 KB of data there is too small for them.
LDFLAGS       := -Wl,--defsym,__dtcm_data_size=8192
ARM7ELF       := $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf
# dswifi: the PC reads the results over Wi-Fi (../power_button/listen.py).
LIBS          := -ldswifi9 -lnds9
LIBDIRS       := $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
