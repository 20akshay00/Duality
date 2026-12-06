#include "duality/asset_pipeline/sound/sound_converter.h"

#include "duality/asset_pipeline/sound/chip_sound_file.h"

#include "third_party/dr_mp3/dr_mp3.h"
#include "third_party/dr_wav/dr_wav.h"
#define STB_VORBIS_HEADER_ONLY
#include "third_party/stb_vorbis/stb_vorbis.c" // declarations only (the code is in sound_libraries.cpp)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s)
{
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isEffectExtension(const std::string &ext) { return ext == ".wav" || ext == ".ogg" || ext == ".mp3"; }
bool isMusicExtension(const std::string &ext)
{
    return ext == ".xm" || ext == ".it" || ext == ".s3m" || ext == ".mod";
}

std::string cString(const std::string &text)
{
    std::string out;
    for (char c : text)
        out += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    return out;
}

} // namespace

std::vector<SoundFile> findSoundFiles(const std::string &root)
{
    std::vector<SoundFile> files;
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return files;
    for (const fs::directory_entry &e : fs::recursive_directory_iterator(root, ec))
    {
        if (!e.is_regular_file())
            continue;
        if (isChipSoundFile(e.path().generic_string()))
        {
            std::string rel = e.path().lexically_relative(root).generic_string();
            rel.resize(rel.size() - 9); // ".sfx.json"
            files.push_back({e.path().generic_string(), rel, SoundKind::Chip});
            continue;
        }
        const std::string ext = lower(e.path().extension().string());
        if (!isEffectExtension(ext) && !isMusicExtension(ext))
            continue;
        fs::path rel = e.path().lexically_relative(root);
        rel.replace_extension();
        files.push_back({e.path().generic_string(), rel.generic_string(),
                         isMusicExtension(ext) ? SoundKind::Music : SoundKind::Effect});
    }
    std::sort(files.begin(), files.end(), [](const SoundFile &a, const SoundFile &b) { return a.path < b.path; });
    return files;
}

std::vector<float> toMono(const float *interleaved, size_t frames, int channels)
{
    std::vector<float> mono(frames);
    for (size_t i = 0; i < frames; i++)
    {
        float sum = 0;
        for (int c = 0; c < channels; c++)
            sum += interleaved[i * size_t(channels) + size_t(c)];
        mono[i] = sum / float(channels);
    }
    return mono;
}

bool isRecordingFile(const std::string &path) { return isEffectExtension(lower(fs::path(path).extension().string())); }

bool readRecording(const std::string &path, MultiPcm &out, std::vector<std::string> &errors)
{
    const std::string ext = lower(fs::path(path).extension().string());
    out = MultiPcm{};
    std::vector<float> data; // interleaved, `channels`
    int channels = 0;
    if (ext == ".wav")
    {
        unsigned c = 0, rate = 0;
        drwav_uint64 frames = 0;
        float *f = drwav_open_file_and_read_pcm_frames_f32(path.c_str(), &c, &rate, &frames, nullptr);
        if (!f)
        {
            errors.push_back(path + ": error: can't read the WAV file");
            return false;
        }
        data.assign(f, f + size_t(frames) * c);
        drwav_free(f, nullptr);
        channels = int(c);
        out.rate = int(rate);
    }
    else if (ext == ".mp3")
    {
        drmp3_config config{};
        drmp3_uint64 frames = 0;
        float *f = drmp3_open_file_and_read_pcm_frames_f32(path.c_str(), &config, &frames, nullptr);
        if (!f)
        {
            errors.push_back(path + ": error: can't read the MP3 file");
            return false;
        }
        data.assign(f, f + size_t(frames) * config.channels);
        drmp3_free(f, nullptr);
        channels = int(config.channels);
        out.rate = int(config.sampleRate);
    }
    else if (ext == ".ogg")
    {
        int c = 0, rate = 0;
        short *s = nullptr;
        const int frames = stb_vorbis_decode_filename(path.c_str(), &c, &rate, &s);
        if (frames < 0 || !s)
        {
            errors.push_back(path + ": error: can't read the OGG file (only Ogg Vorbis is supported)");
            return false;
        }
        data.resize(size_t(frames) * size_t(c));
        for (size_t i = 0; i < data.size(); i++)
            data[i] = float(s[i]) / 32768.0f;
        std::free(s);
        channels = c;
        out.rate = rate;
    }
    else
    {
        errors.push_back(path + ": error: not a recording (.wav, .ogg, .mp3)");
        return false;
    }
    if (data.empty() || out.rate <= 0 || channels <= 0)
    {
        errors.push_back(path + ": error: the file has no audio");
        return false;
    }
    if (channels <= 2)
    {
        out.channels = channels;
        out.samples = std::move(data);
    }
    else
    {
        out.channels = 1;
        out.samples = toMono(data.data(), data.size() / size_t(channels), channels);
    }
    return true;
}

bool readEffect(const std::string &path, Pcm &out, std::vector<std::string> &errors)
{
    out = Pcm{};
    MultiPcm in;
    if (!readRecording(path, in, errors))
        return false;
    out.rate = in.rate;
    out.samples = toMono(in.samples.data(), in.frames(), in.channels);
    return true;
}

MultiPcm toMono(const MultiPcm &in)
{
    MultiPcm out;
    out.rate = in.rate;
    out.samples = toMono(in.samples.data(), in.frames(), in.channels);
    return out;
}

MultiPcm resample(const MultiPcm &in, int maxRate)
{
    if (in.rate <= maxRate)
        return in;
    MultiPcm out;
    out.rate = maxRate;
    out.channels = in.channels;
    for (int c = 0; c < in.channels; c++)
    {
        Pcm one;
        one.rate = in.rate;
        one.samples.resize(in.frames());
        for (size_t i = 0; i < one.samples.size(); i++)
            one.samples[i] = in.samples[i * size_t(in.channels) + size_t(c)];
        const Pcm r = resample(one, maxRate);
        if (c == 0)
            out.samples.assign(r.samples.size() * size_t(in.channels), 0);
        for (size_t i = 0; i < r.samples.size(); i++)
            out.samples[i * size_t(in.channels) + size_t(c)] = r.samples[i];
    }
    return out;
}

Pcm resample(const Pcm &in, int maxRate)
{
    if (in.rate <= maxRate)
        return in;
    Pcm out;
    out.rate = maxRate;
    const size_t n = std::max<size_t>(1, size_t(double(in.samples.size()) * maxRate / in.rate));
    out.samples.resize(n);
    const double step = double(in.rate) / maxRate; // input samples per output sample
    for (size_t i = 0; i < n; i++)
    {
        size_t a = size_t(double(i) * step), b = size_t(double(i + 1) * step);
        b = std::min(std::max(b, a + 1), in.samples.size());
        float sum = 0;
        for (size_t k = a; k < b; k++)
            sum += in.samples[k];
        out.samples[i] = b > a ? sum / float(b - a) : 0;
    }
    return out;
}

bool writeWav16(const std::string &path, const Pcm &pcm)
{
    std::vector<int16_t> s(pcm.samples.size());
    for (size_t i = 0; i < s.size(); i++)
        s[i] = int16_t(std::clamp(int(std::lround(pcm.samples[i] * 32767.0f)), -32768, 32767));
    drwav_data_format format{};
    format.container = drwav_container_riff;
    format.format = DR_WAVE_FORMAT_PCM;
    format.channels = 1;
    format.sampleRate = unsigned(pcm.rate);
    format.bitsPerSample = 16;
    drwav wav;
    if (!drwav_init_file_write(&wav, path.c_str(), &format, nullptr))
        return false;
    const drwav_uint64 written = drwav_write_pcm_frames(&wav, s.size(), s.data());
    drwav_uninit(&wav);
    return written == s.size();
}

uint16_t effectLengthFrames(const Pcm &pcm)
{
    if (pcm.rate <= 0)
        return 0;
    const uint64_t frames = (uint64_t(pcm.samples.size()) * 60 + uint64_t(pcm.rate) - 1) / uint64_t(pcm.rate);
    return uint16_t(std::min<uint64_t>(frames, 65535));
}

std::map<std::string, int> parseSoundHeader(const std::string &text)
{
    std::map<std::string, int> ids;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        std::string define, name;
        int value = 0;
        if (words >> define >> name >> value && define == "#define")
            ids[name] = value;
    }
    return ids;
}

std::string soundToCpp(const std::vector<uint8_t> &bank, const std::vector<SoundEntry> &entries,
                       const std::vector<std::string> &names, const std::vector<ChipSound> &chips)
{
    std::ostringstream o;
    o << "// Generated by dlscene from the game's sounds (docs/learning/sound.html). Do not edit.\n\n"
         "#include \"duality/audio/audio.h\"\n";
    const bool streams = std::any_of(entries.begin(), entries.end(),
                                     [](const SoundEntry &e) { return e.kind == SoundKind::Stream; });
    if (streams)
        o << "#include \"duality/audio/music_stream.h\"\n";
    o << "\n#include <cstdint>\n";
    if (entries.empty())
    {
        o << "\n// No sounds: no soundbank.\n";
        return o.str();
    }
    if (!bank.empty())
    {
        o << "\n// The soundbank (mmutil), " << bank.size() << " bytes.\n";
        o << "alignas(4) static const uint8_t dlSoundBank[] = {";
        for (size_t i = 0; i < bank.size(); i++)
        {
            char hex[8];
            std::snprintf(hex, sizeof hex, "0x%02X,", bank[i]);
            o << (i % 16 == 0 ? "\n    " : " ") << hex;
        }
        o << "\n};\n";
    }
    else
        o << "\n// No soundbank: only streamed recordings and chip sounds.\n";
    o << "\nstatic const SoundEntry dlSoundEntries[] = {\n";
    for (size_t i = 0; i < entries.size(); i++)
        o << "    {\"" << cString(names[i]) << "\", SoundKind::"
          << (entries[i].kind == SoundKind::Music    ? "Music"
              : entries[i].kind == SoundKind::Stream ? "Stream"
              : entries[i].kind == SoundKind::Chip   ? "Chip"
                                                     : "Effect")
          << ", " << entries[i].id << ", " << entries[i].frames << "},\n";
    o << "};\n";
    if (!chips.empty())
    {
        o << "\n// The chip sounds (audio/chip_sound.h), from sounds/*.sfx.json.\nstatic const ChipSound dlChipSounds[] = {\n";
        for (const ChipSound &c : chips)
            o << "    {.wave = ChipWave::" << (c.wave == ChipWave::Noise ? "Noise" : "Square") << ", .pitch = " << c.pitch
              << ", .slide = " << c.slide << ", .slideChange = " << c.slideChange
              << ",\n     .vibratoDepth = " << c.vibratoDepth << ", .vibratoSpeed = " << c.vibratoSpeed
              << ", .arpeggioFrame = " << c.arpeggioFrame << ", .arpeggio = " << c.arpeggio
              << ", .repeatFrames = " << c.repeatFrames << ",\n     .duty = " << c.duty << ", .dutySweep = " << c.dutySweep
              << ", .attack = " << c.attack << ", .sustain = " << c.sustain << ", .decay = " << c.decay
              << ", .punch = " << c.punch << ", .volume = " << c.volume << "},\n";
        o << "};\n";
    }
    o << "\nstatic const SoundBankData dlSoundBankData{" << (bank.empty() ? "nullptr" : "dlSoundBank") << ", "
      << bank.size() << "u, dlSoundEntries, " << entries.size();
    if (!chips.empty())
        o << ", dlChipSounds, " << chips.size();
    o << "};\n"
      << "static const audio::BankRegistration dlSoundRegistration(dlSoundBankData);\n";
    if (streams)
        o << "\n// The streamed recordings' ring (audio/music_stream.h): only in games that have them.\n"
             "alignas(4) static uint8_t dlStreamRing[music_stream::RING_BYTES];\n"
             "static const music_stream::BufferRegistration dlStreamBuffer(dlStreamRing, sizeof dlStreamRing);\n";
    return o.str();
}
