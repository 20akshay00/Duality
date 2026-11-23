# Incremental build of the PC test program (run through tools/test.sh).
#
# Every engine source EXCEPT duality/platform/nds/, plus tests/, compiled with
# an ordinary PC compiler; one object per source, rebuilt only when it or a
# header it includes changes (-MMD). The exclusion doubles as a tripwire: engine
# code outside platform/ that includes DS-only headers breaks this build.

HOST_CXX ?= C:/MinGW64/bin/g++.exe
OUT      := build/tests

SRCS := $(shell find duality -name '*.cpp' -not -path 'duality/platform/nds/*') \
        $(shell find tests -name '*.cpp')
OBJS := $(patsubst %.cpp,$(OUT)/obj/%.o,$(SRCS))

CXXFLAGS := -std=c++20 -O1 -g -Wall -Wextra -I.

# -static: the test program carries its own C++ runtime, so it runs without
# the compiler's DLLs on PATH.
$(OUT)/host_tests.exe: $(OBJS)
	@echo "  LD      $@"
	@$(HOST_CXX) -static -o $@ $(OBJS)

$(OUT)/obj/%.o: %.cpp
	@echo "  CXX     $<"
	@mkdir -p $(@D)
	@$(HOST_CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

-include $(OBJS:.o=.d)
