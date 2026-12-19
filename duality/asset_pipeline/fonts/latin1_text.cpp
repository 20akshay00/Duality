#include "duality/asset_pipeline/fonts/latin1_text.h"

#include <cstdint>
#include <cstdio>

bool latin1FromUtf8(const std::string &utf8, std::string &latin1, std::string &error)
{
    latin1.clear();
    latin1.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();)
    {
        const uint8_t b = uint8_t(utf8[i]);
        if (b < 0x80)
        {
            latin1 += char(b);
            i++;
            continue;
        }
        // The sequence's length from its first byte, and the code point.
        const int length = (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 0;
        uint32_t code = length == 2 ? b & 0x1Fu : length == 3 ? b & 0x0Fu : b & 0x07u;
        bool ok = length > 0 && i + size_t(length) <= utf8.size();
        for (int k = 1; ok && k < length; k++)
        {
            const uint8_t c = uint8_t(utf8[i + size_t(k)]);
            ok = (c & 0xC0) == 0x80;
            code = (code << 6) | (c & 0x3Fu);
        }
        const std::string at = "character " + std::to_string(latin1.size() + 1);
        if (!ok)
        {
            error = "the text isn't UTF-8 (" + at + "): save the file as UTF-8";
            return false;
        }
        if (code > 0xFF || code < 0xA0)
        {
            char hex[16];
            std::snprintf(hex, sizeof hex, "U+%04X", unsigned(code));
            error = "'" + utf8.substr(i, size_t(length)) + "' (" + hex + ", " + at +
                    ") isn't a Latin-1 letter: the DS's fonts have ASCII and Latin-1 (accented Latin letters) only";
            return false;
        }
        latin1 += char(code);
        i += size_t(length);
    }
    return true;
}

std::string utf8FromLatin1(const std::string &latin1)
{
    std::string out;
    out.reserve(latin1.size());
    for (const char ch : latin1)
    {
        const uint8_t c = uint8_t(ch);
        if (c < 0x80)
            out += ch;
        else
        {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}
