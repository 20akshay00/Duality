// Tests for InputMapFile (duality/asset_pipeline/project/input_map_file.h): input.json read, written
// back, checked; the built-in actions as the engine has them.

#include "duality/asset_pipeline/project/input_map_file.h"
#include "duality/core/input/input.h"
#include "tests/check.h"

namespace {

uint32_t bitsOf(const std::vector<std::string> &buttons)
{
    static const input::Button order[] = {input::Button::A,     input::Button::B,      input::Button::X,
                                          input::Button::Y,     input::Button::L,      input::Button::R,
                                          input::Button::Start, input::Button::Select, input::Button::Up,
                                          input::Button::Down,  input::Button::Left,   input::Button::Right};
    uint32_t bits = 0;
    for (const std::string &b : buttons)
        for (size_t i = 0; i < inputButtonNames().size(); ++i)
            if (inputButtonNames()[i] == b)
                bits |= uint32_t(order[i]);
    return bits;
}

} // namespace

TEST(input_map_file_writes_back_what_it_read)
{
    const std::string text = "// Bricks' input actions.\n{\n  \"move_left\": [\"Left\"],\n  \"launch\": [\"A\", \"Up\"]\n}\n";
    InputMapFile map;
    std::vector<std::string> errors;
    CHECK(readInputMapFile(text, map, errors) && errors.empty());
    CHECK(map.actions.size() == 2 && map.actions[1].name == "launch" && map.actions[1].buttons.size() == 2);
    CHECK(writeInputMapFile(map) == text);
    CHECK(writeInputMapFile(InputMapFile{}) == "{}\n");
}

TEST(input_map_file_checks_names_and_counts)
{
    InputMapFile map;
    map.actions = {{"jump", {"A"}}};
    CHECK(inputActionNameProblem(map, "run").empty());
    CHECK(!inputActionNameProblem(map, "jump").empty() && inputActionNameProblem(map, "jump", 0).empty());
    CHECK(!inputActionNameProblem(map, "no spaces").empty() && !inputActionNameProblem(map, "").empty());

    std::string text = "{";
    for (int i = 0; i < 27; ++i)
        text += std::string(i ? "," : "") + "\"a" + std::to_string(i) + "\": [\"A\"]";
    text += ", \"ui_accept\": [\"B\"]}"; // a built-in one rebound doesn't count again
    std::vector<std::string> errors;
    CHECK(!readInputMapFile(text, map, errors)); // 6 + 27 = 33
    CHECK(errors.size() == 1 && errors[0].find("at most 32") != std::string::npos);
    // A project that raised the limit (Project Settings > Engine limits) accepts them.
    CHECK(readInputMapFile(text, map, errors, 40));
}

TEST(input_map_file_built_in_actions_are_the_engines)
{
    input::resetActions();
    for (const InputActionBinding &a : builtInInputActions())
        CHECK(input::buttons(input::Action::named(a.name.c_str())) == bitsOf(a.buttons));
}

TEST(input_map_file_reads_and_writes_gesture_thresholds)
{
    const std::string text = "{\n  \"jump\": [\"A\"],\n  \"gestures\": { \"deadZone\": 6, \"longPressTime\": 0.4 }\n}\n";
    InputMapFile map;
    std::vector<std::string> errors;
    CHECK(readInputMapFile(text, map, errors) && errors.empty());
    CHECK(map.actions.size() == 1); // "gestures" is not an action
    CHECK(map.gestures.deadZone == 6 && map.gestures.longPressTime == fx12::fromRaw(1638));
    CHECK(map.gestures.tapTime == input::GestureSettings{}.tapTime); // left out: the default
    CHECK(writeInputMapFile(map) == text);

    // Only gestures, and defaults: nothing written for them.
    map.actions.clear();
    CHECK(writeInputMapFile(map) == "{\n  \"gestures\": { \"deadZone\": 6, \"longPressTime\": 0.4 }\n}\n");
    map.gestures = {};
    CHECK(writeInputMapFile(map) == "{}\n");

    // Unknown keys, wrong kinds and values out of range.
    CHECK(!readInputMapFile("{ \"gestures\": { \"speed\": 3 } }", map, errors));
    errors.clear();
    CHECK(!readInputMapFile("{ \"gestures\": { \"deadZone\": 2.5, \"tapTime\": 99 } }", map, errors));
    CHECK(errors.size() == 2);
    errors.clear();
    CHECK(!readInputMapFile("{ \"gestures\": [] }", map, errors));
    CHECK(inputActionNameProblem(InputMapFile{}, "gestures") != "");
}
