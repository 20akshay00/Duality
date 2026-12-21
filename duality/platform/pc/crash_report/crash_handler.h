// The crash handler of the editor and the PC host (docs/crash-reports-plan.md, R2). SDL-free.
//
// install() makes the system call it on a hard crash: SIGSEGV, SIGILL, SIGFPE, SIGBUS and SIGABRT on
// Linux and macOS (on a stack of its own, so a stack overflow is caught too), an unhandled exception
// on Windows (and SIGABRT, which abort() and an uncaught C++ exception raise). The handler writes a
// report (crash_report.h) to stderr and, when a report path is set, to that file, followed by the
// log's last lines. Then it calls `afterReport`, if set, and the program ends.
//
// The handler runs in a program whose state is unknown: it uses only system calls (write, open,
// CreateFileW, ...) on buffers prepared by install(), never the heap, stdio or SDL. Code added
// to it must keep to that.

#pragma once

#include <string>

namespace crash_handler {

struct Setup
{
    std::string program = "duality";  // the report's "program:" line
    const char *version = nullptr;    // the report's "version:" line; must outlive the program
    std::string reportPath;           // UTF-8; the file is made only when a crash happens. "": stderr only
    std::string logPath;              // UTF-8; its last lines are copied into the report. "": none
    void (*afterReport)(const char *what) = nullptr; // after the report; may end the program itself
};

// Call once, early, on the main thread (the separate stack for stack overflows is that thread's).
void install(const Setup &setup);

// Writes through a null pointer: the editor's --crash-test (tools/crash_test.sh).
void crashTestNullWrite();

} // namespace crash_handler
