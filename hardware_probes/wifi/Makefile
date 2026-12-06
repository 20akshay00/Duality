# Wi-Fi probe (step R0 of docs/learning/remote-run.html): BlocksDS's default ARM9 ROM Makefile with the
# Wi-Fi ARM7 core and library. Build with build.cmd in this folder.

NAME          := duality-wifi-probe
GAME_TITLE    := Duality Wi-Fi probe
GAME_SUBTITLE := Step R0
GAME_AUTHOR   := duality
GAME_ICON     := ../../tools/icon.bmp

SOURCEDIRS    := source
ARM7ELF       := $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf
LIBS          := -ldswifi9 -lnds9
LIBDIRS       := $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
