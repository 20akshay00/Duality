#include "duality/asset_pipeline/sound/sound_folder.h"

#include "duality/asset_pipeline/art/art_import_settings.h" // importSettingsPath
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/sound/chip_sound_file.h"
#include "duality/asset_pipeline/sound/sound_converter.h"
#include "duality/asset_pipeline/sound/sound_import_settings.h"
#include "duality/asset_pipeline/sound/stream_encoder.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string upper(std::string s)
{
    for (char &c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Runs a command, its output into `log`; on Windows through cmd.exe, which needs
// the whole line quoted once more when it starts with a quoted program path.
int runCommand(std::string command, const std::string &log)
{
    command += " > \"" + log + "\" 2>&1";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif
    return std::system(command.c_str());
}

void append(std::vector<std::string> &to, const std::vector<std::string> &from)
{
    to.insert(to.end(), from.begin(), from.end());
}

} // namespace

GeneratedCpp makeSoundCpp(const std::string &root, const std::string &work, const std::string &mmutil,
                          const std::string &target, const std::string &streamOut)
{
    GeneratedCpp out;
    if (target != "ds" && target != "pc")
    {
        out.errors.push_back("dlscene: error: --sound-target must be ds or pc");
        return out;
    }
    std::vector<SoundFile> files = findSoundFiles(root);
    std::set<std::string> streamFiles; // written (or kept) this run; other .dls files are stale
    auto removeStaleStreams = [&] {
        std::error_code e;
        const fs::path dir = fs::path(streamOut) / "sounds";
        if (streamOut.empty() || !fs::is_directory(dir, e))
            return;
        std::vector<fs::path> stale;
        for (const fs::directory_entry &f : fs::recursive_directory_iterator(dir, e))
            if (f.is_regular_file() && f.path().extension() == ".dls" &&
                !streamFiles.count(f.path().lexically_normal().generic_string()))
                stale.push_back(f.path());
        for (const fs::path &p : stale)
            fs::remove(p, e);
    };
    if (files.empty())
    {
        removeStaleStreams();
        out.cpp = soundToCpp({}, {}, {});
        return out;
    }

    // Each file under a generated name in the work folder (emptied first).
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);
    std::vector<std::string> inputs, macros(files.size()); // mmutil's inputs; each file's ID in its header
    std::vector<uint16_t> lengths(files.size(), 0);         // effects: frames at 60 per second
    std::vector<ChipSound> chips;                            // the chip sounds, in file order
    std::vector<int> chipIndex(files.size(), -1);            // each chip sound's place in `chips`
    for (size_t i = 0; i < files.size(); i++)
    {
        const SoundFile &f = files[i];
        for (size_t j = 0; j < i; j++)
            if (files[j].name == f.name)
                out.errors.push_back(f.path + ": error: another file is also named '" + f.name +
                                     "' (only the extension differs)");
        char id[16];
        std::snprintf(id, sizeof id, "%c%04u", f.kind == SoundKind::Music ? 'm' : 's', unsigned(i));
        std::string to;
        if (f.kind == SoundKind::Chip) // a chip sound: its numbers, compiled; nothing for mmutil
        {
            std::vector<std::string> errors;
            ChipSoundSettings settings;
            if (!readChipSound(f.path, settings, errors))
            {
                append(out.errors, errors);
                continue;
            }
            chipIndex[i] = int(chips.size());
            chips.push_back(compileChipSound(settings));
            lengths[i] = uint16_t(chipSoundFrames(chips.back()));
            continue;
        }
        if (f.kind == SoundKind::Music) // a module: as it is
        {
            to = work + "/" + id + fs::path(f.path).extension().string();
            fs::copy_file(f.path, to, fs::copy_options::overwrite_existing, ec);
            if (ec)
            {
                out.errors.push_back(f.path + ": error: can't copy it to " + to);
                continue;
            }
            macros[i] = "MOD_" + upper(id);
        }
        else // a recording: an effect (decoded, mono, resampled, 16-bit) or a stream
        {
            std::vector<std::string> errors;
            SoundImportSettings settings;
            if (!readSoundImportSettings(f.path, settings, errors))
            {
                append(out.errors, errors);
                continue;
            }
            // A stream whose file is newer than the recording and its settings: kept as it is
            // (decoding a long MP3 takes a moment).
            const fs::path streamPath =
                (fs::path(streamOut) / "sounds" / (f.name + ".dls")).lexically_normal();
            if (!streamOut.empty() && settings.stream != 0 && fs::exists(streamPath, ec))
            {
                const auto made = fs::last_write_time(streamPath, ec);
                const std::string importPath = importSettingsPath(f.path);
                const bool fresh = made >= fs::last_write_time(f.path, ec) &&
                                   (!fs::exists(importPath, ec) || made >= fs::last_write_time(importPath, ec));
                if (fresh)
                {
                    files[i].kind = SoundKind::Stream;
                    streamFiles.insert(streamPath.generic_string());
                    continue;
                }
            }
            MultiPcm recording;
            if (!readRecording(f.path, recording, errors))
            {
                append(out.errors, errors);
                continue;
            }
            if (isStreamed(settings, recording.seconds()))
            {
                if (streamOut.empty())
                {
                    out.errors.push_back(f.path + ": error: a streamed recording, but dlscene has no --stream-out");
                    continue;
                }
                if (!writeStream(f.path, recording, settings, streamPath.generic_string(), errors))
                {
                    append(out.errors, errors);
                    continue;
                }
                files[i].kind = SoundKind::Stream;
                streamFiles.insert(streamPath.generic_string());
                continue;
            }
            Pcm pcm;
            pcm.rate = recording.rate;
            pcm.samples = toMono(recording.samples.data(), recording.frames(), recording.channels);
            const Pcm stored = resample(pcm, settings.rate ? std::min(settings.rate, MAX_SOUND_RATE) : MAX_SOUND_RATE);
            if (stored.seconds() > STREAM_SECONDS)
            {
                char warning[160];
                std::snprintf(warning, sizeof warning,
                              ": warning: %.1f s of audio, %d KB of RAM as an effect (its import settings say "
                              "\"stream\": false)",
                              stored.seconds(), int(stored.samples.size() * 2 / 1024));
                out.warnings.push_back(f.path + warning);
            }
            to = work + "/" + id + ".wav";
            if (!writeWav16(to, stored))
            {
                out.errors.push_back(f.path + ": error: can't write " + to);
                continue;
            }
            macros[i] = "SFX_" + upper(id);
            lengths[i] = effectLengthFrames(stored);
        }
        inputs.push_back(to);
    }
    if (!out.ok())
        return out;
    removeStaleStreams();
    if (inputs.empty()) // only streams and chip sounds: no soundbank
    {
        std::vector<SoundEntry> entries;
        std::vector<std::string> names;
        for (size_t i = 0; i < files.size(); i++)
        {
            const bool chip = files[i].kind == SoundKind::Chip;
            entries.push_back({nullptr, files[i].kind, uint16_t(chip ? chipIndex[i] : 0), chip ? lengths[i] : uint16_t(0)});
            names.push_back(files[i].name);
        }
        out.cpp = soundToCpp({}, entries, names, chips);
        return out;
    }

    // mmutil: the bank, and a header with the IDs it chose.
    const std::string bankPath = work + "/soundbank.bin", headerPath = work + "/soundbank.h";
    std::string command = "\"" + mmutil + "\" -y" + (target == "ds" ? " -d" : "") + " -o \"" + bankPath +
                          "\" -h \"" + headerPath + "\"";
    for (const std::string &in : inputs)
        command += " \"" + in + "\"";
    const std::string log = work + "/mmutil.log";
    std::string bankBytes, header, logText;
    if (runCommand(command, log) != 0 || !readTextFile(bankPath, bankBytes) || !readTextFile(headerPath, header))
    {
        readTextFile(log, logText);
        out.errors.push_back(logText + "\ndlscene: error: mmutil failed (" + mmutil + ")");
        return out;
    }
    const std::map<std::string, int> ids = parseSoundHeader(header);

    std::vector<SoundEntry> entries;
    std::vector<std::string> names;
    for (size_t i = 0; i < files.size(); i++)
    {
        if (files[i].kind == SoundKind::Stream)
        {
            entries.push_back({nullptr, SoundKind::Stream, 0, 0});
            names.push_back(files[i].name);
            continue;
        }
        if (files[i].kind == SoundKind::Chip)
        {
            entries.push_back({nullptr, SoundKind::Chip, uint16_t(chipIndex[i]), lengths[i]});
            names.push_back(files[i].name);
            continue;
        }
        auto it = ids.find(macros[i]);
        if (it == ids.end())
        {
            out.errors.push_back(files[i].path + ": error: mmutil gave it no ID (" + macros[i] +
                                 " isn't in its header)");
            return out;
        }
        entries.push_back({nullptr, files[i].kind, uint16_t(it->second), lengths[i]});
        names.push_back(files[i].name);
    }
    const std::vector<uint8_t> bank(bankBytes.begin(), bankBytes.end());
    out.cpp = soundToCpp(bank, entries, names, chips);
    return out;
}
