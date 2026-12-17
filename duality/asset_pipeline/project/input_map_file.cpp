#include "duality/asset_pipeline/project/input_map_file.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace {

using json = nlohmann::ordered_json;

bool isButton(const std::string &name)
{
    const std::vector<std::string> &all = inputButtonNames();
    return std::find(all.begin(), all.end(), name) != all.end();
}

// The comment lines before the opening brace, as written (trailing blank space trimmed,
// one newline kept).
std::string commentBefore(const std::string &text)
{
    const size_t brace = text.find('{');
    std::string before = text.substr(0, brace == std::string::npos ? 0 : brace);
    while (!before.empty() && std::isspace(static_cast<unsigned char>(before.back())))
        before.pop_back();
    return before.empty() ? "" : before + "\n";
}

// Where each of gestureSettingFields() lives in the struct: an int or an fx12 (seconds).
struct GestureMember
{
    int input::GestureSettings::*pixels;
    fx12 input::GestureSettings::*seconds;
};
constexpr GestureMember GESTURE_MEMBERS[] = {
    {&input::GestureSettings::deadZone, nullptr},
    {nullptr, &input::GestureSettings::tapTime},
    {nullptr, &input::GestureSettings::doubleTapTime},
    {&input::GestureSettings::doubleTapDistance, nullptr},
    {nullptr, &input::GestureSettings::longPressTime},
    {&input::GestureSettings::flickSpeed, nullptr},
};

const GestureMember &memberOf(const GestureSettingField &f)
{
    return GESTURE_MEMBERS[&f - gestureSettingFields().data()];
}

bool sameGestures(const input::GestureSettings &a, const input::GestureSettings &b)
{
    for (const GestureSettingField &f : gestureSettingFields())
        if (gestureSettingValue(a, f) != gestureSettingValue(b, f))
            return false;
    return true;
}

void readGestures(const json &value, input::GestureSettings &out, std::vector<std::string> &errors)
{
    if (!value.is_object())
    {
        errors.push_back("gestures: expected an object, such as { \"deadZone\": 6 }");
        return;
    }
    for (auto it = value.begin(); it != value.end(); ++it)
    {
        const auto &fields = gestureSettingFields();
        const auto f = std::find_if(fields.begin(), fields.end(),
                                    [&](const GestureSettingField &g) { return it.key() == g.key; });
        std::string keys;
        for (const GestureSettingField &g : fields)
            keys += std::string(keys.empty() ? "" : " ") + g.key;
        if (f == fields.end())
            errors.push_back("gestures: unknown threshold \"" + it.key() + "\" (" + keys + ")");
        else if (!it.value().is_number() || it.value().get<double>() < f->min || it.value().get<double>() > f->max ||
                 (!f->seconds && !it.value().is_number_integer()))
        {
            char range[64];
            std::snprintf(range, sizeof range, "%g to %g", f->min, f->max);
            errors.push_back("gestures: " + it.key() + " must be " + (f->seconds ? "a number of seconds, " : "a whole number, ") +
                             range);
        }
        else
            setGestureSettingValue(out, *f, it.value().get<double>());
    }
}

} // namespace

const std::vector<GestureSettingField> &gestureSettingFields()
{
    // Same order as GESTURE_MEMBERS.
    static const std::vector<GestureSettingField> fields{
        {"deadZone", "Dead zone (px)", false, 0, 64,
         "How far the stylus may wander before a touch becomes a drag; below it, the screen's jitter is not movement."},
        {"tapTime", "Tap time (s)", true, 0.02, 2, "The longest a touch may last to count as a tap."},
        {"doubleTapTime", "Double tap time (s)", true, 0.02, 2,
         "The most time between a tap and the next touch for a double tap."},
        {"doubleTapDistance", "Double tap distance (px)", false, 0, 256,
         "The farthest the second tap of a double tap may be from the first."},
        {"longPressTime", "Long press time (s)", true, 0.1, 10, "How long the stylus must stay still for a long press."},
        {"flickSpeed", "Flick speed (px/s)", false, 1, 20000,
         "The slowest a drag may end to be a flick, measured over its last 4 frames."},
    };
    return fields;
}

double gestureSettingValue(const input::GestureSettings &s, const GestureSettingField &f)
{
    const GestureMember &m = memberOf(f);
    return m.pixels ? double(s.*m.pixels) : double((s.*m.seconds).raw()) / 4096;
}

void setGestureSettingValue(input::GestureSettings &s, const GestureSettingField &f, double value)
{
    const GestureMember &m = memberOf(f);
    if (m.pixels)
        s.*m.pixels = int(std::lround(value));
    else
        s.*m.seconds = fx12::fromRaw(int32_t(std::lround(value * 4096)));
}

const InputActionBinding *InputMapFile::find(const std::string &name) const
{
    for (const InputActionBinding &a : actions)
        if (a.name == name)
            return &a;
    return nullptr;
}

const std::vector<std::string> &inputButtonNames()
{
    static const std::vector<std::string> names{"A", "B", "X", "Y", "L", "R", "Start", "Select",
                                                "Up", "Down", "Left", "Right", "Mic"};
    return names;
}

const std::vector<InputActionBinding> &builtInInputActions()
{
    static const std::vector<InputActionBinding> actions{
        {"ui_accept", {"A", "Start"}}, {"ui_cancel", {"B"}},   {"ui_up", {"Up"}},
        {"ui_down", {"Down"}},         {"ui_left", {"Left"}}, {"ui_right", {"Right"}},
    };
    return actions;
}

std::string inputActionNameProblem(const InputMapFile &map, const std::string &name, int except)
{
    if (name.empty())
        return "an action needs a name";
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
            return "an action's name is letters, digits and '_'";
    if (name == "gestures")
        return "\"gestures\" holds the stylus gesture thresholds, not an action";
    for (size_t i = 0; i < map.actions.size(); ++i)
        if (int(i) != except && map.actions[i].name == name)
            return "there is already an action '" + name + "'";
    return "";
}

bool readInputMapFile(const std::string &text, InputMapFile &out, std::vector<std::string> &errors, int maxActions)
{
    out = InputMapFile{};
    json doc;
    try
    {
        doc = json::parse(text, nullptr, true, true); // allow comments
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(std::string("not valid JSON: ") + e.what());
        return false;
    }
    if (!doc.is_object())
    {
        errors.push_back("expected an object, { \"action\": [\"A\", ...], ... }");
        return false;
    }
    out.leadingComment = commentBefore(text);
    const size_t before = errors.size();
    for (auto it = doc.begin(); it != doc.end(); ++it)
    {
        const std::string &name = it.key();
        if (name == "gestures")
        {
            readGestures(it.value(), out.gestures, errors);
            continue;
        }
        if (const std::string problem = inputActionNameProblem(out, name); !problem.empty())
        {
            errors.push_back(name + ": " + problem);
            continue;
        }
        if (!it.value().is_array() || it.value().empty())
        {
            errors.push_back(name + ": expected a list of buttons, such as [\"A\", \"Up\"]");
            continue;
        }
        InputActionBinding action{name, {}};
        for (const json &b : it.value())
        {
            if (b.is_string() && isButton(b.get<std::string>()))
                action.buttons.push_back(b.get<std::string>());
            else
                errors.push_back(name + ": unknown button " + b.dump() + " (A B X Y L R Start Select Up Down Left Right Mic)");
        }
        out.actions.push_back(std::move(action));
    }
    int count = int(builtInInputActions().size());
    for (const InputActionBinding &a : out.actions)
        if (std::none_of(builtInInputActions().begin(), builtInInputActions().end(),
                         [&](const InputActionBinding &b) { return b.name == a.name; }))
            ++count;
    if (count > maxActions)
        errors.push_back(std::to_string(count) + " actions with the built-in ones: at most " +
                         std::to_string(maxActions) + " (Project Settings > Engine limits > Input actions)");
    return errors.size() == before;
}

std::string writeInputMapFile(const InputMapFile &map)
{
    std::string out = map.leadingComment + "{";
    for (size_t i = 0; i < map.actions.size(); ++i)
    {
        const InputActionBinding &a = map.actions[i];
        out += std::string(i ? "," : "") + "\n  " + json(a.name).dump() + ": [";
        for (size_t b = 0; b < a.buttons.size(); ++b)
            out += (b ? ", " : "") + json(a.buttons[b]).dump();
        out += "]";
    }
    bool any = !map.actions.empty();
    if (!sameGestures(map.gestures, input::GestureSettings{}))
    {
        // Only the thresholds that differ from the engine's defaults.
        out += std::string(any ? "," : "") + "\n  \"gestures\": {";
        bool first = true;
        for (const GestureSettingField &f : gestureSettingFields())
        {
            const double v = gestureSettingValue(map.gestures, f);
            if (v == gestureSettingValue(input::GestureSettings{}, f))
                continue;
            char number[32];
            if (f.seconds)
                std::snprintf(number, sizeof number, "%.3g", v); // fx12 seconds: 0.3 reads back as 0.3
            else
                std::snprintf(number, sizeof number, "%d", int(v));
            out += std::string(first ? " " : ", ") + "\"" + f.key + "\": " + number;
            first = false;
        }
        out += " }";
        any = true;
    }
    out += any ? "\n}\n" : "}\n";
    return out;
}
