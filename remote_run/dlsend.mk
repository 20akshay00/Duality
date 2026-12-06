# tools/dlsend (the PC side of the link, docs/remote-run.html), built by tools/dlsend.cmd from the
# repository root in the UCRT64 environment. Static, so it runs without MSYS2's DLLs.

DLSEND := build/tools/dlsend.exe
LINK_PC_SRCS := remote_run/sender.cpp remote_run/pc_socket.cpp remote_run/dsi_watcher.cpp remote_run/watch_stream.cpp

$(DLSEND): tools/dlsend/main.cpp $(LINK_PC_SRCS) remote_run/sender.h remote_run/pc_socket.h remote_run/dsi_watcher.h \
           remote_run/watch_stream.h remote_run/protocol.h duality/core/hash.h
	@echo "  HOSTLD  $(notdir $@)"
	@mkdir -p $(@D)
	g++ -std=c++20 -O1 -Wall -Wextra -I. -static -o $@ $(filter %.cpp,$^) -lws2_32 -liphlpapi
