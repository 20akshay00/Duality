# dlrun.nds, the receiver (step R1 of docs/remote-run.html): BlocksDS's default ARM9 ROM Makefile
# with the Wi-Fi ARM7 core and library. Build with build.cmd in this folder; copy dlrun.nds to the
# SD card (anywhere TWiLight Menu++ lists it) and start it from there.

NAME          := dlrun
GAME_TITLE    := duality receiver
GAME_SUBTITLE := Builds over Wi-Fi
GAME_AUTHOR   := duality
GAME_ICON     := ../../tools/icon.bmp

SOURCEDIRS    := source
INCLUDEDIRS   := ../..
ARM7ELF       := $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf
LIBS          := -ldswifi9 -lnds9
LIBDIRS       := $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
