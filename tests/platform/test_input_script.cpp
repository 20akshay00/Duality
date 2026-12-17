// The PC host's input scripts (--input) and their recorder (--record).

#include "duality/core/input/input_script.h"
#include "duality/platform/pc/input_script/input_recorder.h"
#include "tests/check.h"

using input::Button;

namespace {

InputScript parsed(const char *text)
{
    InputScript s;
    std::vector<std::string> errors;
    CHECK(InputScript::parse(text, s, errors));
    CHECK(errors.empty());
    return s;
}

std::vector<std::string> errorsOf(const char *text)
{
    InputScript s;
    std::vector<std::string> errors;
    CHECK(!InputScript::parse(text, s, errors));
    return errors;
}

uint32_t buttonsAt(const InputScript &s, int frame)
{
    input::RawInput raw;
    s.apply(frame, raw);
    return raw.buttons;
}

} // namespace

TEST(an_input_script_holds_buttons_on_its_frames_inclusive)
{
    const InputScript s = parsed("# a comment\n0-59 Right\n\n60 a   # case doesn't matter\n90-150 A Up\r\n");
    CHECK(buttonsAt(s, 0) == uint32_t(Button::Right));
    CHECK(buttonsAt(s, 59) == uint32_t(Button::Right));
    CHECK(buttonsAt(s, 60) == uint32_t(Button::A));
    CHECK(buttonsAt(s, 61) == 0);
    CHECK(buttonsAt(s, 150) == (uint32_t(Button::A) | uint32_t(Button::Up)));
    CHECK(buttonsAt(s, 151) == 0);
    CHECK(s.lastFrame() == 150);
}

TEST(overlapping_lines_combine)
{
    const InputScript s = parsed("0-10 Left\n5-20 B\n");
    CHECK(buttonsAt(s, 7) == (uint32_t(Button::Left) | uint32_t(Button::B)));
    CHECK(buttonsAt(s, 15) == uint32_t(Button::B));
}

TEST(an_input_script_touches_closes_the_lid_and_blows)
{
    const InputScript s = parsed("10 touch 128 96\n20-30 lid\n25 touch 1 1\n40 Mic\n");
    input::RawInput raw;
    s.apply(10, raw);
    CHECK(raw.touching && raw.touchX == 128 && raw.touchY == 96 && !raw.lidClosed);
    s.apply(25, raw);
    CHECK(raw.lidClosed && !raw.touching); // no stylus through a shut lid
    CHECK(s.lidClosedAt(30) && !s.lidClosedAt(31));
    s.apply(40, raw);
    CHECK(raw.micLevel == 4096 && raw.buttons == 0);
    s.apply(41, raw);
    CHECK(raw.micLevel == 0); // apply replaces what was there
}

TEST(an_input_script_moves_the_stylus_in_a_straight_line)
{
    const InputScript s = parsed("10-20 touch 40 96 -> 140 46 A\n");
    input::RawInput raw;
    s.apply(10, raw);
    CHECK(raw.touching && raw.touchX == 40 && raw.touchY == 96);
    s.apply(15, raw);
    CHECK(raw.touchX == 90 && raw.touchY == 71);
    s.apply(20, raw);
    CHECK(raw.touchX == 140 && raw.touchY == 46 && raw.buttons == uint32_t(Button::A));
    CHECK(errorsOf("5-9 touch 10 10 -> 300 10\n").size() == 1);
    CHECK(errorsOf("5-9 touch 10 10 ->\n").size() == 1);
}

TEST(a_bad_input_script_says_which_line)
{
    std::vector<std::string> e = errorsOf("0 A\n9-3 B\n");
    CHECK(e.size() == 1 && e[0].rfind("line 2:", 0) == 0);
    CHECK(errorsOf("x A\n").size() == 1);
    CHECK(errorsOf("5\n").size() == 1);
    CHECK(errorsOf("5 Jump\n").size() == 1);
    CHECK(errorsOf("5 touch 300 10\n").size() == 1);
    CHECK(errorsOf("5 touch 10\n").size() == 1);
    CHECK(errorsOf("-5 A\n").size() == 1);
}

TEST(a_recording_joins_equal_frames_and_reads_back)
{
    InputRecorder r(2048);
    input::RawInput raw;
    for (int f = 0; f < 3; f++)
        r.add(raw); // nothing held: left out
    raw.buttons = uint32_t(Button::Right) | uint32_t(Button::A);
    for (int f = 3; f < 6; f++)
        r.add(raw);
    raw = {};
    raw.touching = true;
    raw.touchX = 5;
    raw.touchY = 6;
    r.add(raw); // frame 6
    raw = {};
    raw.micLevel = 3000;
    raw.lidClosed = true;
    r.add(raw); // frame 7, the last: still written
    CHECK(r.text() == "# recorded by the PC host (--record); replay with --input\n"
                      "3-5 A Right\n"
                      "6 touch 5 6\n"
                      "7 Mic lid\n");

    const InputScript s = parsed(r.text().c_str());
    CHECK(buttonsAt(s, 2) == 0);
    CHECK(buttonsAt(s, 4) == (uint32_t(Button::Right) | uint32_t(Button::A)));
    input::RawInput back;
    s.apply(7, back);
    CHECK(back.lidClosed && back.micLevel > 0);
}
