# inkcpp (README.md): the runtime that plays ink stories, in the ROM, the PC host and the tests, and
# its compiler, in dlstory (the PC tool that turns inklecate's JSON into the binary the runtime
# plays). Each includes this file with INKCPP_ROOT set to the duality folder ("." or $(DUALITY)).
#
# Vendored code is compiled as it is: no warnings, no UBSan. INKCPP_INCLUDES are -isystem, so the
# engine's own files that include inkcpp's headers don't see its warnings either.

# (Without "./" when the root is ".": the tests' object paths are made from these.)
INKCPP_DIR      := $(patsubst ./%,%,$(INKCPP_ROOT)/third_party/inkcpp)
INKCPP_INCLUDES := -isystem $(INKCPP_DIR)/inkcpp/include -isystem $(INKCPP_DIR)/shared/public
INKCPP_SRCS     := $(sort $(wildcard $(INKCPP_DIR)/inkcpp/*.cpp $(INKCPP_DIR)/inkcpp/collections/*.cpp)) \
                   $(INKCPP_DIR)/duality_ink_fail.cpp
# The runtime's flags, without the platform's (the including makefile adds them).
INKCPP_FLAGS    := -std=gnu++20 -O2 -w -I$(INKCPP_ROOT) -I$(INKCPP_DIR)/inkcpp -I$(INKCPP_DIR)/inkcpp/include \
                   -I$(INKCPP_DIR)/shared/public -I$(INKCPP_DIR)/shared/private

# (The compiler needs one runtime file: system.cpp, its name hashing.)
INKCPP_COMPILER_SRCS  := $(sort $(wildcard $(INKCPP_DIR)/inkcpp_compiler/*.cpp)) $(INKCPP_DIR)/inkcpp/system.cpp
INKCPP_COMPILER_FLAGS := -std=c++20 -O2 -w -DDUALITY_INK_COMPILER -I$(INKCPP_DIR)/inkcpp -I$(INKCPP_DIR)/inkcpp_compiler \
                         -I$(INKCPP_DIR)/inkcpp_compiler/include -I$(INKCPP_DIR)/shared/public \
                         -I$(INKCPP_DIR)/shared/private
