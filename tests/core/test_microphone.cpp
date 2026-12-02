// The microphone as input (core/input/input.h, mic_level.h): the level of a stretch of samples,
// the Mic button with its hysteresis, actions that use it, and when the engine powers it.

#include "duality/core/input/input.h"
#include "duality/core/input/mic_level.h"
#include "tests/check.h"

#include <vector>

using input::Button;

namespace {

input::RawInput mic(int level)
{
    input::RawInput raw;
    raw.micLevel = level;
    return raw;
}

std::vector<int8_t> square(int amplitude, int offset = 0)
{
    std::vector<int8_t> s(256);
    for (size_t i = 0; i < s.size(); i++)
        s[i] = int8_t(offset + ((i / 8) % 2 ? amplitude : -amplitude));
    return s;
}

} // namespace

TEST(mic_level_ignores_the_offset_and_measures_the_swing)
{
    std::vector<int8_t> quiet(256, 0), offset(256, 40);
    CHECK(micLevelOf(quiet.data(), 256) == 0);
    CHECK(micLevelOf(offset.data(), 256) == 0);          // a constant offset isn't sound
    CHECK(micLevelOf(square(32).data(), 256) == 2048);    // a quarter of full scale: 0.5
    CHECK(micLevelOf(square(32, 50).data(), 256) == 2048); // the same, offset
    CHECK(micLevelOf(square(127).data(), 256) == 4096);    // full: clipped at 1
    CHECK(micLevelOf(nullptr, 0) == 0);
}

TEST(mic_button_holds_from_the_threshold_to_three_quarters_of_it)
{
    input::resetActions();
    input::setMicThreshold(fx12::fromRaw(2048));
    input::update(mic(0));
    input::update(mic(2000)); // below the threshold
    CHECK(!input::held(Button::Mic));
    input::update(mic(2048));
    CHECK(input::pressed(Button::Mic) && input::held(Button::Mic));
    input::update(mic(1600)); // above 3/4 (1536): still held
    CHECK(input::held(Button::Mic) && !input::pressed(Button::Mic));
    input::update(mic(1500));
    CHECK(input::released(Button::Mic) && !input::held(Button::Mic));
    input::update(mic(1600)); // not again until the threshold
    CHECK(!input::held(Button::Mic));
    CHECK(input::micLevel() == fx12::fromRaw(1600));
    input::update(input::RawInput{.buttons = uint32_t(Button::Mic)}); // a platform can't fake it
    CHECK(!input::held(Button::Mic));
}

TEST(mic_actions_and_when_it_is_powered)
{
    input::resetActions();
    CHECK(!input::micWanted());
    input::bind("blow", {Button::Mic, Button::X});
    CHECK(input::micWanted()); // an action uses it
    input::update(mic(0));
    input::update(mic(4096));
    CHECK(input::pressed("blow"));
    input::setMuted(true);
    CHECK(!input::held("blow") && input::micLevel() == 0);
    input::setMuted(false);

    input::resetActions();
    CHECK(!input::micWanted());
    input::micLevel(); // asking for the level uses it
    CHECK(input::micWanted());
    input::update({});
    CHECK(input::micWanted()); // asked last frame
    input::update({});
    CHECK(!input::micWanted()); // not since: off
    input::resetActions();
}

TEST(an_actions_strength_follows_the_microphone_while_no_button_is_down)
{
    input::resetActions();
    input::bind("blow", {Button::Mic, Button::X});
    input::update({});
    input::update(mic(1024)); // a quarter: below the threshold, still a strength
    CHECK(!input::held("blow") && input::strength("blow") == fx12::fromRaw(1024));
    input::RawInput withX = mic(1024);
    withX.buttons = uint32_t(Button::X);
    input::update(withX); // a button: full strength
    CHECK(input::strength("blow") == fx12(1));
    input::update({});
    input::resetActions();
}
