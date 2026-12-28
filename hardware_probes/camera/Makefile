# DSi camera probe (E10a, docs/engine-pieces-plan.md): raw libnds, no engine. Its ARM7 is duality's own
# program (the one every DSi game links), with Wi-Fi: whether the cameras work beside both is one of
# the questions. Build with build.cmd in this folder.

NAME          := duality-camera-probe
GAME_TITLE    := Duality camera probe
GAME_SUBTITLE := Step E10a
GAME_AUTHOR   := duality
GAME_ICON     := ../../tools/icon.bmp

SOURCEDIRS    := source
INCLUDEDIRS   := ../..
ARM7ELF       := build/camera_probe_arm7.elf
# dswifi: the PC reads the log and the pictures over Wi-Fi (listen.py).
LIBS          := -ldswifi9 -lnds9
LIBDIRS       := $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

ARM7_SRCS := ../../third_party/blocksds_arm7/main.c ../../duality/platform/nds/arm7/dsi_system_arm7.c

$(ROM): $(ARM7ELF)

$(ARM7ELF): $(ARM7_SRCS)
	@echo "  CC7     $@"
	@mkdir -p $(@D)
	$(V)$(CC) -mthumb -mcpu=arm7tdmi -specs=$(BLOCKSDS)/sys/crts/ds_arm7.specs -std=gnu23 -O2 -Wall \
		-ffunction-sections -fdata-sections -DUSE_DSWIFI=1 -I../.. -I$(BLOCKSDS)/libs/libnds/include \
		-I$(BLOCKSDS)/libs/maxmod/include -I$(BLOCKSDS)/libs/dswifi/include -o $@ $(ARM7_SRCS) \
		-Wl,--start-group -L$(BLOCKSDS)/libs/libnds/lib -L$(BLOCKSDS)/libs/maxmod/lib \
		-L$(BLOCKSDS)/libs/dswifi/lib -ldswifi7 -lmm7 -lnds7 -lc -Wl,--end-group
