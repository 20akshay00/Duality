# tools/dlsend (the PC side of the link, docs/learning/remote-run.html), built from the repository root:
# `make -f dsi_link/send/dlsend.mk` (on Windows tools/dlsend.cmd does it in the UCRT64 environment).
# On Windows static, so it runs without MSYS2's DLLs; macOS can't link a static program.

HOST_CXX ?= g++
ifeq ($(OS),Windows_NT)
    DLSEND      := build/tools/dlsend.exe
    DLSEND_LIBS := -static -lws2_32 -liphlpapi
else
    DLSEND      := build/tools/dlsend
    DLSEND_LIBS :=
endif
LINK_PC_SRCS := dsi_link/send/sender.cpp dsi_link/send/pc_socket.cpp dsi_link/send/dsi_watcher.cpp dsi_link/send/watch_stream.cpp

$(DLSEND): tools/dlsend/main.cpp $(LINK_PC_SRCS) dsi_link/send/sender.h dsi_link/send/pc_socket.h dsi_link/send/dsi_watcher.h \
           dsi_link/send/watch_stream.h dsi_link/protocol.h duality/core/hash.h
	@echo "  HOSTLD  $(notdir $@)"
	@mkdir -p $(@D)
	$(HOST_CXX) -std=c++20 -O1 -Wall -Wextra -I. -o $@ $(filter %.cpp,$^) $(DLSEND_LIBS) -pthread
