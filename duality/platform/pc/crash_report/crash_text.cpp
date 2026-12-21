#include "duality/platform/pc/crash_report/crash_text.h"

void CrashText::put(char c)
{
    if (size_ < CAPACITY)
    {
        buffer_[size_++] = c;
        buffer_[size_] = '\0';
    }
}

CrashText &CrashText::text(const char *s)
{
    if (s)
        while (*s)
            put(*s++);
    return *this;
}

CrashText &CrashText::hex(std::uint64_t value)
{
    const char *DIGITS = "0123456789abcdef";
    put('0');
    put('x');
    for (int shift = 60; shift >= 0; shift -= 4)
        put(DIGITS[(value >> shift) & 0xf]);
    return *this;
}

CrashText &CrashText::decimal(std::uint64_t value)
{
    char digits[20]; // 2^64 has 20 decimal digits
    int count = 0;
    do
    {
        digits[count++] = char('0' + value % 10);
        value /= 10;
    } while (value != 0);
    while (count > 0)
        put(digits[--count]);
    return *this;
}

void CrashText::clear()
{
    size_ = 0;
    buffer_[0] = '\0';
}
