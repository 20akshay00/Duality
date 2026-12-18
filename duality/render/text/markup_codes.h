// Markup codes: how a RichTextLabel's markup is stored in its text (docs/dialogue-plan.md, D2).
//
// A writer types BBCode-style tags; the PC tools (asset_pipeline/fonts/markup_baker.h, run by the
// scene converter and by dlstory on ink stories) turn each tag into a few bytes below 0x20, so the
// DS never parses a tag. A code starts with a byte below 0x20 that isn't '\n'; its other bytes are
// found by its length (codeLength), never read as characters. No byte is 0, so baked text stays a
// C string:
//
//   [color=#ffd040] ... [/color]   COLOR r g b ... COLOR_END   (r, g, b: ARG_BASE + 0..31)
//   [wait=0.5]                     WAIT frames                 (frames: 1..255, at 60 a second;
//                                                               a longer wait is several)
//   [speed=2] ... [/speed]         SPEED sixteenths ... SPEED_END  (the reveal speed times 1/16..255/16)
//   [event=door]                   EVENT d o o r EVENT_END     (letters, digits and '_')
//
// Colours don't nest: [/color] goes back to the label's own colour.
#pragma once

#include <cstdint>

namespace markup {

constexpr char COLOR = 0x01;
constexpr char COLOR_END = 0x02;
constexpr char WAIT = 0x03;
constexpr char SPEED = 0x04;
constexpr char SPEED_END = 0x05;
constexpr char EVENT = 0x06;
constexpr char EVENT_END = 0x07;

constexpr int ARG_BASE = 0x40; // a colour channel's byte: 0x40 + 0..31, never 0 or '\n'

constexpr int MAX_EVENT_NAME = 23; // characters in an event's name

// A code's length in bytes, from its first byte; 0 for a character (a byte >= 0x20 or '\n').
// An event's length is found by its end byte.
inline int codeLength(const char *p)
{
    switch (*p)
    {
    case COLOR: return 4;
    case COLOR_END: return 1;
    case WAIT: return 2;
    case SPEED: return 2;
    case SPEED_END: return 1;
    case EVENT:
    {
        int n = 1;
        while (p[n] && p[n] != EVENT_END)
            n++;
        return p[n] ? n + 1 : n;
    }
    default: return 0;
    }
}

// A character the reveal counts: a printable byte (line breaks and codes aren't).
inline bool isShownCharacter(char c) { return uint8_t(c) >= 0x20; }

// The rgb15 colour of a COLOR code starting at p.
inline uint16_t colorOf(const char *p)
{
    return uint16_t((p[1] - ARG_BASE) | ((p[2] - ARG_BASE) << 5) | ((p[3] - ARG_BASE) << 10));
}

} // namespace markup
