# inkcpp feasibility probe: code size, RAM and time per line on the DS. Throwaway.
# BASELINE=1 builds the same program without ink, for the code-size difference.

ifeq ($(BASELINE),1)
NAME          := inkprobe-baseline
DEFINES       := -DBASELINE
else
NAME          := inkprobe
endif
GAME_TITLE    := ink probe
SOURCEDIRS    := source
INCLUDEDIRS   := include source/ink source/ink/include
BINDIRS       := data
DEFINES       += -DINKCPP_BUILD_CLIB -DINKCPP_NO_EXCEPTIONS -DINKCPP_NO_RTTI
CXXFLAGS      := -std=gnu++20 -Wno-all -include time.h
LDFLAGS       := -Wl,--gc-sections

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
