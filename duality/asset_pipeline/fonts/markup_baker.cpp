#include "duality/asset_pipeline/fonts/markup_baker.h"

#include "duality/asset_pipeline/project/color_text.h"
#include "duality/render/text/markup_codes.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {

struct NamedColor
{
    const char *name;
    const char *hex;
};

constexpr NamedColor COLOR_NAMES[] = {
    {"white", "#ffffff"},  {"black", "#000000"},  {"gray", "#808080"},  {"red", "#ff4040"},
    {"green", "#40d040"},  {"blue", "#4080ff"},   {"yellow", "#ffff40"}, {"gold", "#ffd040"},
    {"orange", "#ff9020"}, {"purple", "#b060ff"}, {"cyan", "#40e0ff"},  {"pink", "#ff80c0"},
};

// A decimal number, all of `text`; false if it isn't one.
bool parseNumber(const std::string &text, double &value)
{
    if (text.empty())
        return false;
    char *end = nullptr;
    value = std::strtod(text.c_str(), &end);
    return end == text.c_str() + text.size() && std::isfinite(value);
}

char arg(int v) { return char(markup::ARG_BASE + v); }

// One tag's text (between the brackets) -> its codes; "" in `error` if it was fine.
std::string bakeTag(const std::string &tag, std::string &error)
{
    if (tag == "lb")
        return "[";
    if (tag == "rb")
        return "]";
    if (tag == "/color")
        return std::string(1, markup::COLOR_END);
    if (tag == "/speed")
        return std::string(1, markup::SPEED_END);
    const size_t eq = tag.find('=');
    const std::string name = tag.substr(0, eq), value = eq == std::string::npos ? "" : tag.substr(eq + 1);
    if (eq == std::string::npos || value.empty())
    {
        error = "unknown tag [" + tag + "] (tags: color, wait, speed, event; [lb] and [rb] for brackets)";
        return "";
    }
    if (name == "color")
    {
        std::string hex = value;
        for (const NamedColor &c : COLOR_NAMES)
            if (value == c.name)
                hex = c.hex;
        Color color;
        if (!parseColor(hex, color) || hex.size() != 7)
        {
            error = "[color=" + value + "]: a colour like #ffd040, or one of white, black, gray, red, green, "
                    "blue, yellow, gold, orange, purple, cyan, pink";
            return "";
        }
        return std::string{markup::COLOR, arg(color.red()), arg(color.green()), arg(color.blue())};
    }
    double v = 0;
    if (name == "wait")
    {
        if (!parseNumber(value, v) || v <= 0 || v > 60)
        {
            error = "[wait=" + value + "]: seconds, more than 0 and at most 60";
            return "";
        }
        std::string codes;
        for (int frames = int(std::lround(v * 60)) > 0 ? int(std::lround(v * 60)) : 1; frames > 0; frames -= 255)
            codes += std::string{markup::WAIT, char(frames < 255 ? frames : 255)}; // longer: several waits
        return codes;
    }
    if (name == "speed")
    {
        const long sixteenths = parseNumber(value, v) ? std::lround(v * 16) : 0;
        if (sixteenths < 1 || sixteenths > 255)
        {
            error = "[speed=" + value + "]: a factor from 0.0625 (1/16) to 15.9";
            return "";
        }
        return std::string{markup::SPEED, char(sixteenths)};
    }
    if (name == "event")
    {
        bool ok = value.size() <= size_t(markup::MAX_EVENT_NAME);
        for (char c : value)
            ok = ok && (std::isalnum(uint8_t(c)) || c == '_');
        if (!ok)
        {
            error = "[event=" + value + "]: a name of letters, digits and '_', at most " +
                    std::to_string(markup::MAX_EVENT_NAME) + " characters";
            return "";
        }
        return std::string(1, markup::EVENT) + value + markup::EVENT_END;
    }
    error = "unknown tag [" + tag + "] (tags: color, wait, speed, event; [lb] and [rb] for brackets)";
    return "";
}

} // namespace

bool bakeMarkup(const std::string &source, std::string &baked, std::string &error)
{
    baked.clear();
    error.clear();
    for (size_t i = 0; i < source.size(); i++)
    {
        const char c = source[i];
        if (uint8_t(c) < 0x20 && c != '\n')
        {
            error = "a control character (byte " + std::to_string(int(uint8_t(c))) + ") in the text";
            return false;
        }
        if (c == ']')
        {
            error = "a ']' outside a tag (write [rb] for the character)";
            return false;
        }
        if (c != '[')
        {
            baked += c;
            continue;
        }
        const size_t close = source.find(']', i);
        if (close == std::string::npos)
        {
            error = "a '[' with no ']' (write [lb] for the character)";
            return false;
        }
        baked += bakeTag(source.substr(i + 1, close - i - 1), error);
        if (!error.empty())
            return false;
        i = close;
    }
    return true;
}

std::string unbakeMarkup(const std::string &baked)
{
    std::string out;
    for (size_t i = 0; i < baked.size(); i++)
    {
        const char *p = baked.c_str() + i;
        const int n = markup::codeLength(p);
        switch (*p)
        {
        case '[': out += "[lb]"; break;
        case ']': out += "[rb]"; break;
        case markup::COLOR:
        {
            const uint16_t rgb = markup::colorOf(p);
            out += "[color=" + colorText(Color(rgb)) + "]";
            break;
        }
        case markup::COLOR_END: out += "[/color]"; break;
        case markup::WAIT:
        {
            char number[16];
            std::snprintf(number, sizeof number, "%g", uint8_t(p[1]) / 60.0);
            out += std::string("[wait=") + number + "]";
            break;
        }
        case markup::SPEED:
        {
            char number[16];
            std::snprintf(number, sizeof number, "%g", uint8_t(p[1]) / 16.0);
            out += std::string("[speed=") + number + "]";
            break;
        }
        case markup::SPEED_END: out += "[/speed]"; break;
        case markup::EVENT: out += "[event=" + baked.substr(i + 1, size_t(n - 2)) + "]"; break;
        default: out += *p; break;
        }
        if (n > 0)
            i += size_t(n - 1);
    }
    return out;
}
