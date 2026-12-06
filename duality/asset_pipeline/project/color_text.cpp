#include "duality/asset_pipeline/project/color_text.h"

#include <cctype>
#include <cstdint>
#include <cstdio>

bool parseColor(const std::string &whole, Color &color)
{
    // Overbright: "#rrggbb[aa]+rrggbb", the part above 1 after the +.
    const size_t plus = whole.find('+');
    if (plus != std::string::npos)
    {
        Color base, boost;
        if (!parseColor(whole.substr(0, plus), base) || whole.size() - plus != 7 ||
            !parseColor("#" + whole.substr(plus + 1), boost))
            return false;
        color = Color(base.value, base.alpha, boost.value);
        return true;
    }
    const std::string &text = whole;
    if ((text.size() != 7 && text.size() != 9) || text[0] != '#')
        return false;
    const int count = text.size() == 9 ? 4 : 3;
    int channels[4] = {0, 0, 0, 255};
    for (int i = 0; i < count; i++)
    {
        int value = 0;
        for (int k = 0; k < 2; k++)
        {
            char c = char(std::tolower(uint8_t(text[size_t(1 + 2 * i + k)])));
            int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (digit < 0)
                return false;
            value = value * 16 + digit;
        }
        channels[i] = i == 3 ? value : (value * 31 + 127) / 255; // 0..255 -> 0..31, rounded; alpha as it is
    }
    color = Color(uint16_t(channels[0] | (channels[1] << 5) | (channels[2] << 10)), uint8_t(channels[3]));
    return true;
}

std::string colorText(Color color)
{
    char text[10];
    auto expand = [](int c) { return (c << 3) | (c >> 2); };
    std::snprintf(text, sizeof text, "#%02x%02x%02x", expand(color.red()), expand(color.green()), expand(color.blue()));
    if (color.alpha != 255)
        std::snprintf(text + 7, 3, "%02x", color.alpha);
    if (!color.boost)
        return text;
    char boost[8];
    const Color b(color.boost);
    std::snprintf(boost, sizeof boost, "%02x%02x%02x", expand(b.red()), expand(b.green()), expand(b.blue()));
    return std::string(text) + "+" + boost;
}
