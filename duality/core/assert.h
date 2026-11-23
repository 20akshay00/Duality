// Assertions and the crash screen.
//
//   DL_ASSERT(cond, "fmt", args...)   if cond is false: stop with a crash screen
//   DL_PANIC("fmt", args...)          stop unconditionally
//
// The message is printf-style; the crash screen also shows file and line.
// panic() is declared here but implemented per platform (platform/nds/panic.cpp).
//
// In a constexpr function evaluated at compile time, a failing DL_ASSERT is a
// compile error (panic is not constexpr), so the same check covers both cases.

#pragma once

namespace core {

[[noreturn]] void panic(const char *file, int line, const char *fmt, ...)
    __attribute__((format(printf, 3, 4))); // lets the compiler check the format string

} // namespace core

#define DL_PANIC(...) ::core::panic(__FILE__, __LINE__, __VA_ARGS__)

// do { } while (0) makes the macro behave like one statement, e.g. after an `if`.
#define DL_ASSERT(cond, ...)                                  \
    do                                                        \
    {                                                         \
        if (!(cond)) [[unlikely]]                             \
            ::core::panic(__FILE__, __LINE__, __VA_ARGS__);   \
    } while (0)
