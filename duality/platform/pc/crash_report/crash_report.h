// What a crash handler collected, and the report's text made from it (docs/crash-reports-plan.md, R2).
// Plain C++, tested (tests/platform/test_crash_report.cpp).
//
// R3's tool (tools/crash_lines.sh) reads the report: keep the "name: value" lines and the frames, one
// address per line, as they are. An address only means something with the load address beside it:
// the system places the program at a different address each run.

#pragma once

#include "duality/platform/pc/crash_report/crash_text.h"

#include <cstdint>

struct CrashFacts
{
    const char *program = "";          // "duality editor", or the game's name
    const char *version = nullptr;     // the build (EDITOR_VERSION); nullptr leaves the line out
    const char *system = "";           // "Windows", "Linux", "macOS"
    const char *what = "";             // "SIGSEGV (invalid memory access)"
    std::uint64_t crashAddress = 0;    // the instruction that crashed; 0: not known
    bool hasFaultAddress = false;      // for invalid memory accesses and the like
    std::uint64_t faultAddress = 0;    // the memory address the instruction touched
    std::uint64_t loadAddress = 0;     // where the program's file starts in memory
    std::uint64_t secondsAfterStart = 0;
    const std::uint64_t *frames = nullptr; // return addresses, innermost first
    int frameCount = 0;
};

// Appends the report to `out`: a title line, "name: value" lines, then "frames:" and one address per line.
void formatCrashReport(const CrashFacts &facts, CrashText &out);
