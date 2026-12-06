// findToolchain (toolchain_finder.h) on this machine: its environment, the MSYS2 installs Windows
// lists, and a probe that looks at the real files and runs ARM GCC. Takes a moment (one program
// run per place tried), so the editor runs it at start and when asked, not every frame.

#pragma once

#include "editor/project/builds/toolchain_finder.h"

ToolchainReport findToolchainHere(const std::string &engineFolder, const ToolchainPaths &settings);
