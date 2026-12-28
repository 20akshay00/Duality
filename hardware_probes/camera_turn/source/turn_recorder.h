// Records the outer camera while the player turns, as small grey pictures, then writes them to the log for
// decode.py (README.md). One character is one pixel. The recording is saved on the SD card first, so after a
// crash or a restart B sends it again; it is sent again and again, from a different picture each time the
// program starts, and decode.py puts the lines together.

#pragma once

#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/live_camera.h"

#include <cstdint>
#include <cstdlib>
#include <iterator>

/// Shows the outer camera, records a guided turn and sends it to the PC.
class TurnRecorder : public Background2D
{
    DL_NODE(TurnRecorder, Background2D)

public:
    void ready() override
    {
        recording_ = static_cast<Recording *>(std::malloc(sizeof(Recording)));
        debug::log("turn: %s, %d KB for pictures %s, %s", camera::available() ? "camera there" : "NO CAMERA",
                   int(sizeof(Recording) / 1024), recording_ ? "reserved" : "NOT RESERVED",
                   recording_ && load() ? "one saved" : "none saved");
        camera::open(camera::Side::Outer);
    }

    void process() override
    {
        if (!recording_ || !camera::available())
            say("Can't record: see the log.");
        else if (state_ == State::Waiting)
        {
            say("A: record (25 seconds)");
            if (saved_)
                debug::printAt(12, 1, "B: send the saved recording");
            if (input::pressed(input::Button::A) && camera::pixels())
            {
                state_ = State::Recording;
                startedAt_ = platform::ticks();
                recording_->count = 0;
            }
            else if (saved_ && input::pressed(input::Button::B))
                startSending();
        }
        else if (state_ == State::Recording)
            record();
        else
            send();
    }

private:
    enum class State : uint8_t
    {
        Waiting,
        Recording,
        Sending,
    };
    struct Step
    {
        uint32_t untilMs;
        const char *text;
    };
    static constexpr Step STEPS[] = {
        {3000, "Hold still."},
        {15000, "Turn slowly, one full circle."},
        {20000, "Quickly left and right."},
        {25000, "Slowly up and down."},
    };
    static constexpr int WIDTH = camera::WIDTH / 2, HEIGHT = camera::HEIGHT / 2, PIXELS = WIDTH * HEIGHT;
    static constexpr int MAX_PICTURES = 240; // 28 s at 8.5 a second
    static constexpr int LINE = 192;         // pixels in a log line: a row and a half
    static constexpr int LINES_A_FRAME = 2;  // about 25 KB a second; at 50 the Wi-Fi library crashed once
    static constexpr const char *FILE_NAME = "turn.bin";

    struct Recording
    {
        int32_t count;
        uint32_t times[MAX_PICTURES];
        uint8_t pictures[MAX_PICTURES][PIXELS];
    };

    static void say(const char *text) { debug::printAt(10, 1, "%-30s", text); }

    bool load()
    {
        const int size = platform::readFile(FILE_NAME, reinterpret_cast<uint8_t *>(recording_), sizeof(Recording));
        saved_ = size == int(sizeof(Recording)) && recording_->count > 0 && recording_->count <= MAX_PICTURES;
        return saved_;
    }

    void startSending()
    {
        camera::close();
        debug::printAt(12, 1, "%-30s", "");
        picture_ = int(platform::ticks() % uint32_t(recording_->count));
        debug::log("turn: recorded %d pictures of %dx%d, sending from %d", int(recording_->count), WIDTH, HEIGHT,
                   picture_);
        state_ = State::Sending;
    }

    void record()
    {
        const uint32_t ms = platform::ticksToMicros(platform::ticks() - startedAt_) / 1000;
        const Step *step = STEPS;
        while (step != std::end(STEPS) && ms >= step->untilMs)
            step++;
        if (step == std::end(STEPS) || recording_->count == MAX_PICTURES)
        {
            const bool written = platform::writeFile(FILE_NAME, reinterpret_cast<const uint8_t *>(recording_),
                                                     sizeof(Recording));
            debug::log("turn: %s", written ? "saved on the SD card" : "NOT SAVED on the SD card");
            startSending();
            return;
        }
        say(step->text);
        if (!camera::newPicture())
            return;
        const uint16_t *from = camera::pixels();
        uint8_t *to = recording_->pictures[recording_->count];
        for (int y = 0; y < HEIGHT; y++, from += camera::WIDTH * 2)
            for (int x = 0; x < WIDTH; x++)
            {
                const uint16_t *p = from + x * 2;
                const int sum = green(p[0]) + green(p[1]) + green(p[camera::WIDTH]) + green(p[camera::WIDTH + 1]);
                *to++ = uint8_t(sum >> 1); // 0 to 62
            }
        recording_->times[recording_->count++] = ms;
    }

    void send()
    {
        debug::printAt(10, 1, "Sending %3d of %3d, round %d   ", picture_, int(recording_->count), round_);
        for (int n = 0; n < LINES_A_FRAME; n++)
        {
            char text[LINE + 1];
            const uint8_t *from = recording_->pictures[picture_] + line_ * LINE;
            for (int i = 0; i < LINE; i++)
                text[i] = char('0' + from[i]); // '0' to 'n'
            text[LINE] = '\0';
            debug::log("P %d %u %d %s", picture_, unsigned(recording_->times[picture_]), line_, text);
            if (++line_ < PIXELS / LINE)
                continue;
            line_ = 0;
            picture_ = (picture_ + 1) % recording_->count;
            if (++sent_ % recording_->count != 0)
                continue;
            debug::log("turn: round %d sent", round_++);
        }
    }

    static int green(uint16_t colour) { return colour >> 5 & 31; }

    State state_ = State::Waiting;
    Recording *recording_ = nullptr; // kept until the program ends
    bool saved_ = false;             // the SD card had one when the program started
    uint32_t startedAt_ = 0;
    int picture_ = 0, sent_ = 0, line_ = 0, round_ = 1;
};
