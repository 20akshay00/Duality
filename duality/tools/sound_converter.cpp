#include "duality/tools/sound_converter.h"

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

bool isEffectExtension(const std::string &ext) { return ext == ".wav" || ext == ".ogg"; }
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

bool readEffect(const std::string &path, Pcm &out, std::vector<std::string> &errors)
{
    const std::string ext = lower(fs::path(path).extension().string());
    out = Pcm{};
    if (ext == ".wav")
    {
        unsigned channels = 0, rate = 0;
        drwav_uint64 frames = 0;
        float *data = drwav_open_file_and_read_pcm_frames_f32(path.c_str(), &channels, &rate, &frames, nullptr);
        if (!data)
        {
            errors.push_back(path + ": error: can't read the WAV file");
            return false;
        }
        out.rate = int(rate);
        out.samples = toMono(data, size_t(frames), int(channels));
        drwav_free(data, nullptr);
    }
    else if (ext == ".ogg")
    {
        int channels = 0, rate = 0;
        short *data = nullptr;
        const int frames = stb_vorbis_decode_filename(path.c_str(), &channels, &rate, &data);
        if (frames < 0 || !data)
        {
            errors.push_back(path + ": error: can't read the OGG file (only Ogg Vorbis is supported)");
            return false;
        }
        std::vector<float> f(size_t(frames) * size_t(channels));
        for (size_t i = 0; i < f.size(); i++)
            f[i] = float(data[i]) / 32768.0f;
        std::free(data);
        out.rate = rate;
        out.samples = toMono(f.data(), size_t(frames), channels);
    }
    else
    {
        errors.push_back(path + ": error: not an effect file (.wav, .ogg)");
        return false;
    }
    if (out.samples.empty() || out.rate <= 0)
    {
        errors.push_back(path + ": error: the file has no audio");
        return false;
    }
    return true;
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
                       const std::vector<std::string> &names)
{
    std::ostringstream o;
    o << "// Generated by dlscene from the game's sounds (docs/sound.html). Do not edit.\n\n"
         "#include \"duality/audio/audio.h\"\n\n#include <cstdint>\n";
    if (entries.empty())
    {
        o << "\n// No sounds: no soundbank.\n";
        return o.str();
    }
    o << "\n// The soundbank (mmutil), " << bank.size() << " bytes.\n";
    o << "alignas(4) static const uint8_t dlSoundBank[] = {";
    for (size_t i = 0; i < bank.size(); i++)
    {
        char hex[8];
        std::snprintf(hex, sizeof hex, "0x%02X,", bank[i]);
        o << (i % 16 == 0 ? "\n    " : " ") << hex;
    }
    o << "\n};\n\nstatic const SoundEntry dlSoundEntries[] = {\n";
    for (size_t i = 0; i < entries.size(); i++)
        o << "    {\"" << cString(names[i]) << "\", SoundKind::"
          << (entries[i].kind == SoundKind::Music ? "Music" : "Effect") << ", " << entries[i].id << ", "
          << entries[i].frames << "},\n";
    o << "};\n\nstatic const SoundBankData dlSoundBankData{dlSoundBank, " << bank.size()
      << "u, dlSoundEntries, " << entries.size() << "};\n"
      << "static const audio::BankRegistration dlSoundRegistration(dlSoundBankData);\n";
    return o.str();
}
