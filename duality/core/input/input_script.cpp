#include "duality/core/input/input_script.h"

#include "duality/core/input/button_names.h"

#include <charconv>
#include <climits>

namespace {

std::vector<std::string_view> words(std::string_view line)
{
    std::vector<std::string_view> out;
    size_t i = 0;
    while (i < line.size())
    {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r'))
            i++;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r')
            i++;
        if (i > start)
            out.push_back(line.substr(start, i - start));
    }
    return out;
}

// A whole word as a number from 0 to `max`; false otherwise.
bool number(std::string_view word, int max, int &value)
{
    const char *end = word.data() + word.size();
    const auto [ptr, ec] = std::from_chars(word.data(), end, value);
    return ec == std::errc() && ptr == end && value >= 0 && value <= max;
}

} // namespace

bool InputScript::parse(std::string_view text, InputScript &script, std::vector<std::string> &errors)
{
    const size_t errorsBefore = errors.size();
    script.lines_.clear();
    int lineNumber = 0;
    while (!text.empty())
    {
        lineNumber++;
        const size_t newline = text.find('\n');
        std::string_view line = text.substr(0, newline);
        text = newline == std::string_view::npos ? std::string_view() : text.substr(newline + 1);
        if (const size_t hash = line.find('#'); hash != std::string_view::npos)
            line = line.substr(0, hash);
        const std::vector<std::string_view> w = words(line);
        if (w.empty())
            continue;
        auto fail = [&](const std::string &what) {
            errors.push_back("line " + std::to_string(lineNumber) + ": " + what);
        };

        Line l;
        const std::string_view frames = w[0];
        const size_t dash = frames.find('-');
        if (!number(frames.substr(0, dash), INT_MAX, l.first) ||
            !number(dash == std::string_view::npos ? frames : frames.substr(dash + 1), INT_MAX, l.last))
        {
            fail("'" + std::string(frames) + "' is not a frame or a range of frames (60, 90-150)");
            continue;
        }
        if (l.last < l.first)
        {
            fail("the range " + std::string(frames) + " ends before it starts");
            continue;
        }
        if (w.size() == 1)
        {
            fail("nothing to hold on frames " + std::string(frames));
            continue;
        }
        for (size_t i = 1; i < w.size(); i++)
        {
            uint32_t bit = 0;
            if (input_names::buttonFromName(w[i], bit))
                l.buttons |= bit;
            else if (input_names::sameName(w[i], "lid"))
                l.lidClosed = true;
            else if (input_names::sameName(w[i], "touch"))
            {
                if (i + 2 >= w.size() || !number(w[i + 1], 255, l.touchX) || !number(w[i + 2], 191, l.touchY))
                {
                    fail("touch needs X (0-255) and Y (0-191) on the bottom screen");
                    break;
                }
                l.touching = true;
                l.toX = l.touchX;
                l.toY = l.touchY;
                i += 2;
                if (i + 1 < w.size() && w[i + 1] == "->")
                {
                    if (i + 3 >= w.size() || !number(w[i + 2], 255, l.toX) || !number(w[i + 3], 191, l.toY))
                    {
                        fail("touch X Y -> X Y needs the end point's X (0-255) and Y (0-191)");
                        break;
                    }
                    i += 3;
                }
            }
            else
                fail("unknown item '" + std::string(w[i]) +
                     "' (buttons A B X Y L R Start Select Up Down Left Right Mic, touch X Y [-> X Y], lid)");
        }
        script.lines_.push_back(l);
    }
    return errors.size() == errorsBefore;
}

void InputScript::apply(int frame, input::RawInput &raw) const
{
    raw = input::RawInput{};
    for (const Line &l : lines_)
    {
        if (frame < l.first || frame > l.last)
            continue;
        raw.buttons |= l.buttons & ~uint32_t(input::Button::Mic);
        if (l.buttons & uint32_t(input::Button::Mic))
            raw.micLevel = 4096; // the loudest: over any threshold (input::setMicThreshold)
        if (l.touching)
        {
            raw.touching = true;
            // A moving touch goes in a straight line, from its first frame to its last.
            const int span = l.last - l.first, done = frame - l.first;
            raw.touchX = span ? l.touchX + (l.toX - l.touchX) * done / span : l.touchX;
            raw.touchY = span ? l.touchY + (l.toY - l.touchY) * done / span : l.touchY;
        }
        raw.lidClosed = raw.lidClosed || l.lidClosed;
    }
    raw.touching = raw.touching && !raw.lidClosed; // as on the console: no stylus with the lid shut
}

bool InputScript::lidClosedAt(int frame) const
{
    input::RawInput raw;
    apply(frame, raw);
    return raw.lidClosed;
}

int InputScript::lastFrame() const
{
    int last = -1;
    for (const Line &l : lines_)
        last = l.last > last ? l.last : last;
    return last;
}
