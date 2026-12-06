#include "duality/asset_pipeline/sound/chip_sound_file.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/audio/chip_voice.h"
#include "duality/platform/pc/ds_sound/psg_channel.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

using S = ChipSoundSettings;

std::string number(double v)
{
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", v);
    std::string s = text;
    while (s.back() == '0')
        s.pop_back();
    if (s.back() == '.')
        s.pop_back();
    return s == "-0" ? "0" : s;
}

template <typename T> T roundTo(double v, double lo, double hi) { return T(std::lround(std::clamp(v, lo, hi))); }

} // namespace

const std::vector<ChipSoundParameter> &chipSoundParameters()
{
    static const std::vector<ChipSoundParameter> params = {
        {"volume", "Volume", &S::volume, 0, 1, "", "How loud: 1 is the channel's full volume (loud; 0.5 is plenty).", false, false},
        {"frequency", "Frequency", &S::frequency, 32, 8000, "Hz",
         "The pitch at the start. For noise: how fast it changes (low: a rumble, high: a hiss).", false, false},
        {"slide", "Slide", &S::slide, -200, 200, "semitones/s", "How fast the pitch moves: up (+) or down (-). 12 is an octave.", false, false},
        {"slideChange", "Slide change", &S::slideChange, -400, 400, "semitones/s\xC2\xB2",
         "How fast the slide itself changes: a curve instead of a straight line.", false, false},
        {"vibratoDepth", "Vibrato depth", &S::vibratoDepth, 0, 12, "semitones", "How far the pitch wobbles either way.", false, false},
        {"vibratoSpeed", "Vibrato speed", &S::vibratoSpeed, 0, 30, "Hz", "How often it wobbles, a second.", false, false},
        {"arpeggio", "Arpeggio", &S::arpeggio, -24, 24, "semitones",
         "A jump in pitch partway through (a coin's two notes): 12 is an octave, 7 a fifth, 4 a major third.", false, false},
        {"arpeggioTime", "Arpeggio time", &S::arpeggioTime, 0, 2, "s", "When the jump happens (0: no jump).", false, false},
        {"repeat", "Repeat", &S::repeat, 0, 2, "s",
         "Pitch, slide, duty and arpeggio start over this often (a power-up's rising steps; 0: never).", false, false},
        {"duty", "Duty", &S::duty, 1, 7, "/8",
         "Eighths of each period the wave is high: 4 is a true square, 2 or 6 nasal, 1 or 7 thin.", true, true},
        {"dutySweep", "Duty sweep", &S::dutySweep, -20, 20, "/8 per s", "How fast the duty changes: a moving, phasing tone.", true, false},
        {"attack", "Attack", &S::attack, 0, 2, "s", "Seconds rising from silence.", false, false},
        {"sustain", "Sustain", &S::sustain, 0, 2, "s", "Seconds at full volume.", false, false},
        {"punch", "Punch", &S::punch, 0, 1, "", "The sustain starts this much louder (1: twice), falling to full: a hit.", false, false},
        {"decay", "Decay", &S::decay, 0, 4, "s", "Seconds falling to silence.", false, false},
    };
    return params;
}

bool parseChipSound(const std::string &text, const std::string &path, ChipSoundSettings &out,
                    std::vector<std::string> &errors)
{
    using json = nlohmann::json;
    out = {};
    json doc;
    try
    {
        doc = json::parse(text, nullptr, true, true); // comments allowed
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(path + ": error: not JSON: " + e.what());
        return false;
    }
    if (!doc.is_object())
    {
        errors.push_back(path + ": error: expected { \"wave\": \"square\", \"frequency\": 440, ... }");
        return false;
    }
    const size_t before = errors.size();
    for (auto it = doc.begin(); it != doc.end(); ++it)
    {
        const std::string &key = it.key();
        const json &v = it.value();
        if (key == "wave")
        {
            if (v == "square")
                out.wave = ChipWave::Square;
            else if (v == "noise")
                out.wave = ChipWave::Noise;
            else
                errors.push_back(path + ": error: \"wave\" is \"square\" or \"noise\"");
            continue;
        }
        const ChipSoundParameter *p = nullptr;
        for (const ChipSoundParameter &q : chipSoundParameters())
            if (key == q.key)
                p = &q;
        if (!p)
        {
            std::string keys = "wave";
            for (const ChipSoundParameter &q : chipSoundParameters())
                keys += std::string(", ") + q.key;
            errors.push_back(path + ": error: unknown key '" + key + "' (" + keys + ")");
            continue;
        }
        if (!v.is_number() || v.get<double>() < p->min || v.get<double>() > p->max ||
            (p->whole && !v.is_number_integer()))
        {
            errors.push_back(path + ": error: \"" + key + "\" is " + (p->whole ? "a whole number, " : "") +
                             number(p->min) + " to " + number(p->max) + (*p->unit ? std::string(" (") + p->unit + ")" : ""));
            continue;
        }
        out.*(p->value) = v.get<double>();
    }
    return errors.size() == before;
}

bool readChipSound(const std::string &path, ChipSoundSettings &out, std::vector<std::string> &errors)
{
    std::ifstream in(utf8Path(path), std::ios::binary);
    if (!in)
    {
        out = {};
        errors.push_back(path + ": error: can't read it");
        return false;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return parseChipSound(text.str(), path, out, errors);
}

std::string writeChipSound(const ChipSoundSettings &s)
{
    std::string o = "{\n    \"wave\": \"";
    o += s.wave == ChipWave::Noise ? "noise" : "square";
    o += "\"";
    for (const ChipSoundParameter &p : chipSoundParameters())
        o += std::string(",\n    \"") + p.key + "\": " + number(s.*(p.value));
    return o + "\n}\n";
}

ChipSound compileChipSound(const ChipSoundSettings &s)
{
    constexpr double NOTE0_HZ = 8.17579891564371;
    ChipSound c;
    c.wave = s.wave;
    c.pitch = roundTo<int32_t>(12 * std::log2(std::max(s.frequency, 1.0) / NOTE0_HZ) * 65536, -1e9, 1e9);
    c.slide = roundTo<int32_t>(s.slide / 60 * 65536, -1e9, 1e9);
    c.slideChange = roundTo<int32_t>(s.slideChange / 3600 * 65536, -1e9, 1e9);
    c.vibratoDepth = roundTo<int32_t>(s.vibratoDepth * 65536, 0, 1e9);
    c.vibratoSpeed = roundTo<uint16_t>(s.vibratoSpeed * 32768 / 60, 0, 16384);
    if (s.arpeggio != 0 && s.arpeggioTime > 0)
    {
        c.arpeggioFrame = roundTo<uint16_t>(s.arpeggioTime * 60, 1, 65535);
        c.arpeggio = roundTo<int32_t>(s.arpeggio * 65536, -1e9, 1e9);
    }
    c.repeatFrames = roundTo<uint16_t>(s.repeat * 60, 0, 65535);
    c.duty = roundTo<int16_t>(s.duty * 256, 256, 7 * 256);
    c.dutySweep = roundTo<int16_t>(s.dutySweep * 256 / 60, -32768, 32767);
    c.attack = roundTo<uint16_t>(s.attack * 60, 0, 65535);
    c.sustain = roundTo<uint16_t>(s.sustain * 60, 0, 65535);
    c.decay = roundTo<uint16_t>(s.decay * 60, 0, 65535);
    c.punch = roundTo<uint16_t>(s.punch * 4096, 0, 4096);
    c.volume = roundTo<uint16_t>(s.volume * 4096, 0, 4096);
    return c;
}

Pcm renderChipSound(const ChipSound &sound, int rate)
{
    Pcm out;
    out.rate = rate;
    ChipVoice voice;
    voice.start(sound, 1, 1);
    PsgChannel channel;
    for (int frame = 0;; frame++)
    {
        const ChipVoice::Frame f = voice.step();
        if (!f.playing)
            break;
        if (frame == 0)
            channel.start(sound.wave == ChipWave::Noise, f.rate, f.volume, f.duty);
        else
            channel.set(f.rate, f.volume, f.duty);
        const int64_t from = int64_t(frame) * rate / 60, to = int64_t(frame + 1) * rate / 60;
        for (int64_t i = from; i < to; i++)
            out.samples.push_back(float(channel.next(rate)) / 32768.0f);
    }
    return out;
}

bool isChipSoundFile(const std::string &path)
{
    std::string lower = path;
    for (char &c : lower)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return lower.size() > 9 && lower.compare(lower.size() - 9, 9, ".sfx.json") == 0;
}
