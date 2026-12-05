# tools/dlsend (the PC side of the link, docs/remote-run.html), built by tools/dlsend.cmd from the
# repository root in the UCRT64 environment. Static, so it runs without MSYS2's DLLs.

DLSEND := build/tools/dlsend.exe

$(DLSEND): tools/dlsend/main.cpp link/sender.cpp link/sender.h link/protocol.h duality/core/hash.h
	@echo "  HOSTLD  $(notdir $@)"
	@mkdir -p $(@D)
	g++ -std=c++20 -O1 -Wall -Wextra -I. -static -o $@ $(filter %.cpp,$^) -lws2_32 -liphlpapi
