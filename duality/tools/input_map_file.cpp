#include "duality/tools/input_map_file.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>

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

} // namespace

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
    for (size_t i = 0; i < map.actions.size(); ++i)
        if (int(i) != except && map.actions[i].name == name)
            return "there is already an action '" + name + "'";
    return "";
}

bool readInputMapFile(const std::string &text, InputMapFile &out, std::vector<std::string> &errors)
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
    if (count > MAX_INPUT_ACTIONS)
        errors.push_back(std::to_string(count) + " actions with the built-in ones: at most " +
                         std::to_string(MAX_INPUT_ACTIONS));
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
    out += map.actions.empty() ? "}\n" : "\n}\n";
    return out;
}
