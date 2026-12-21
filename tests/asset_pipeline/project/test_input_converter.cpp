// The input-map converter (step 8e): input.json -> registrations, and its errors.

#include "duality/asset_pipeline/project/input_converter.h"
#include "tests/check.h"

#include <string>
#include <vector>

TEST(input_map_becomes_registrations)
{
    std::string cpp;
    std::vector<std::string> errors;
    CHECK(convertInputMap("input.json", "// comment\n{ \"jump\": [\"A\", \"Up\"], \"ui_accept\": [\"Start\"] }",
                          cpp, errors));
    CHECK(errors.empty());
    CHECK(cpp.find("dlAction0{\"jump\", uint32_t(input::Button::A) | uint32_t(input::Button::Up)}") !=
          std::string::npos);
    CHECK(cpp.find("dlAction1{\"ui_accept\", uint32_t(input::Button::Start)}") != std::string::npos);
    CHECK(convertInputMap("input.json", "{ \"blow\": [\"Mic\", \"X\"] }", cpp, errors)); // the microphone
    CHECK(cpp.find("uint32_t(input::Button::Mic) | uint32_t(input::Button::X)") != std::string::npos);
}

TEST(input_map_reports_every_mistake)
{
    std::string cpp;
    std::vector<std::string> errors;
    CHECK(!convertInputMap("input.json", "{ \"jump\": [\"A\", \"Z\"], \"bad name\": [\"B\"], \"run\": [] }", cpp,
                           errors));
    CHECK(errors.size() == 3);
    CHECK(errors.size() == 3 && errors[0].find("unknown button \"Z\"") != std::string::npos);
    errors.clear();
    CHECK(!convertInputMap("input.json", "[1, 2]", cpp, errors) && errors.size() == 1);
    errors.clear();
    CHECK(!convertInputMap("input.json", "{ \"jump\": ", cpp, errors) && errors.size() == 1);
}

TEST(input_map_gesture_thresholds_become_a_registration)
{
    std::string cpp;
    std::vector<std::string> errors;
    CHECK(convertInputMap("input.json", "{ \"jump\": [\"A\"] }", cpp, errors));
    CHECK(cpp.find("GestureSettingsRegistration") == std::string::npos); // defaults: nothing
    CHECK(convertInputMap("input.json", "{ \"gestures\": { \"deadZone\": 6, \"tapTime\": 0.5 } }", cpp, errors));
    CHECK(cpp.find("dlGestures{{.deadZone = 6, .tapTime = fx12::fromRaw(2048), ") != std::string::npos);
}
