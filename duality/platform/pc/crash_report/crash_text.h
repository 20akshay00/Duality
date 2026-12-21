// CrashText: a crash report's text, built inside a crash handler (docs/crash-reports-plan.md, R2).
// Plain C++, tested (tests/platform/test_crash_report.cpp).
//
// A handler runs in a program whose state is unknown: the heap may be corrupt, and the C library's
// formatting (snprintf) may wait on a lock the crashed thread held. So the text is built in a fixed
// buffer with its own number formatting, and nothing here allocates or calls the C library.

#pragma once

#include <cstddef>
#include <cstdint>

class CrashText
{
public:
    static constexpr std::size_t CAPACITY = 8192;

    // Each appends; text past CAPACITY is dropped.
    CrashText &text(const char *s);
    CrashText &hex(std::uint64_t value); // "0x" and 16 digits: one width for every address
    CrashText &decimal(std::uint64_t value);

    const char *data() const { return buffer_; }
    std::size_t size() const { return size_; }
    void clear();

private:
    void put(char c);

    char buffer_[CAPACITY + 1] = {}; // + 1: data() is always NUL-terminated
    std::size_t size_ = 0;
};
