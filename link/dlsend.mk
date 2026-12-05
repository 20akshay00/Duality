# tools/dlsend (the PC side of the link, docs/remote-run.html), built by tools/dlsend.cmd from the
# repository root in the UCRT64 environment. Static, so it runs without MSYS2's DLLs.

DLSEND := build/tools/dlsend.exe
LINK_PC_SRCS := link/sender.cpp link/pc_socket.cpp link/dsi_watcher.cpp link/watch_stream.cpp

$(DLSEND): tools/dlsend/main.cpp $(LINK_PC_SRCS) link/sender.h link/pc_socket.h link/dsi_watcher.h \
           link/watch_stream.h link/protocol.h duality/core/hash.h
	@echo "  HOSTLD  $(notdir $@)"
	@mkdir -p $(@D)
	g++ -std=c++20 -O1 -Wall -Wextra -I. -static -o $@ $(filter %.cpp,$^) -lws2_32 -liphlpapi
