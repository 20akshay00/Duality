// The button names input scripts use, shared by the reader (input_script.h) and the
// recorder (input_recorder.h) so a recording always reads back.

#pragma once

#include "duality/core/input/input.h"

#include <cstdint>
#include <string_view>

namespace input_names {

struct ButtonName
{
    const char *name;
    input::Button button;
};

// In the order the recorder writes them.
inline constexpr ButtonName BUTTON_NAMES[] = {
    {"A", input::Button::A},         {"B", input::Button::B},         {"X", input::Button::X},
    {"Y", input::Button::Y},         {"L", input::Button::L},         {"R", input::Button::R},
    {"Start", input::Button::Start}, {"Select", input::Button::Select}, {"Up", input::Button::Up},
    {"Down", input::Button::Down},   {"Left", input::Button::Left},   {"Right", input::Button::Right},
    {"Mic", input::Button::Mic},
};

// Equal ignoring ASCII case.
inline bool sameName(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
    {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? char(a[i] + 32) : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? char(b[i] + 32) : b[i];
        if (x != y)
            return false;
    }
    return true;
}

inline bool buttonFromName(std::string_view name, uint32_t &bit)
{
    for (const ButtonName &b : BUTTON_NAMES)
        if (sameName(name, b.name))
        {
            bit = uint32_t(b.button);
            return true;
        }
    return false;
}

} // namespace input_names
