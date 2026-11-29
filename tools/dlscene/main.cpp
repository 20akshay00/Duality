// dlscene: the scene converter program, run by the build (duality.mk).
//
//   dlscene --out build/scenes.cpp [--registry build/registry.json] [--start NAME] [--start-other NAME]
//           scenes/*.scene.json
//           [--fonts-out build/fonts.cpp fonts/*.font.json] [--art-root art]
//   dlscene --art-out build/art.cpp --art-root art
//   dlscene --sound-out build/sound.cpp --sound-root sounds --sound-work build/sounds
//           --mmutil PATH --sound-target ds|pc
//   dlscene --input-out build/input.cpp [--input input.json]
//   dlscene --maps-out build/maps.cpp --map-root maps
//   dlscene --format scenes/*.scene.json      (rewrites them in the canonical layout)
//   with --out: [--docs build/docs.json --engine-root DUALITY/duality --doc-root source ...]
//
// It is compiled per game, on the PC, from the engine's platform-neutral code
// plus the game's own sources, so it knows the game's node types, properties
// and textures (docs/scenes.html, section 6). For each scene file it reports
// every problem as "file: node: message" and fails the build, or writes the
// binaries into one generated .cpp:
//
//     static const uint8_t level1_bytes[] = { ... };
//     DL_SCENE(level1, level1_bytes);
//     extern const char *const dlStartScene = "level1";   // used by the engine's main()
//
// Fonts (*.font.json, duality/tools/font_converter.h) are baked into a second
// generated .cpp, one global Font each; Font properties in the scenes are
// checked against them. The PC host, which reads scene files itself, runs
// dlscene with fonts only (--fonts-out without --out).
//
// Art (duality/tools/art_converter.h): with --art-out, every .aseprite / .ase /
// .png under --art-root is converted into a third generated .cpp, one Texture
// each, named by its path there ("characters/robot"); nothing else is done in
// that run. With --out, --art-root only gives the names, so scenes may name
// those textures.
//
// Sounds (duality/tools/sound_converter.h): with --sound-out, every effect and
// module under --sound-root is prepared in --sound-work and packed by mmutil
// (Maxmod's utility, from BlocksDS) into a soundbank for the DS (--sound-target ds)
// or for the PC host's headless Maxmod (pc); the bank and a name -> ID table go
// into a fourth generated .cpp. Streamed recordings are written under --stream-out
// (the ROM's files: build/nitrofs), as sounds/NAME.dls, re-encoded only when their
// file or import settings changed. Nothing else is done in that run.
//
// Maps (duality/tools/map_converter.h): with --maps-out, every Tiled map under
// --map-root gives its tile sets' images, TileSets and TileMapData, in one more
// generated .cpp (the DS and the PC host both compile it in). With --out,
// --map-root adds the maps' scenes to the scene run (compiled into scenes.cpp with
// the scene files: their objects may be instances of scene files, and scene files
// may instance maps; docs/scenes.html, section 8), and their layers' names for
// TileMap properties.
//
// Reference docs (duality/tools/doc_extractor.h): with --docs, the `///` comments of
// every registered type in --engine-root and each --doc-root (the game's sources)
// become docs.json, beside registry.json, for the editor. A game type or member
// without a doc is a warning (the engine's own are checked by its tests).
//
// Input map (duality/tools/input_converter.h): with --input-out, the game's
// input.json (if --input names one that exists) becomes a generated .cpp that
// binds its actions at start-up. Nothing else is done in that run.
//
// The outputs are only rewritten when their contents change, so an unchanged
// scene doesn't trigger a rebuild of the ROM.

#include "duality/render/texture.h"
#include "duality/nodes/object/registry.h"
#include "duality/tools/art_converter.h"
#include "duality/tools/doc_extractor.h"
#include "duality/tools/font_converter.h"
#include "duality/tools/input_converter.h"
#include "duality/tools/map_converter.h"
#include "duality/tools/scene_converter.h"
#include "duality/tools/scene_file.h"
#include "duality/tools/art_import_settings.h"
#include "duality/tools/chip_sound_file.h"
#include "duality/tools/sound_converter.h"
#include "duality/tools/sound_import_settings.h"
#include "duality/tools/stream_encoder.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

bool readFile(const std::string &path, std::string &out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::stringstream s;
    s << in.rdbuf();
    out = s.str();
    return true;
}

void writeIfChanged(const std::string &path, const std::string &contents)
{
    std::string old;
    if (readFile(path, old) && old == contents)
        return;
    std::ofstream(path, std::ios::binary) << contents;
}

// "scenes/level1.scene.json" -> "level1"
std::string sceneName(const std::string &path)
{
    size_t slash = path.find_last_of("/\\");
    std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const std::string suffix = ".scene.json";
    if (file.size() > suffix.size() && file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0)
        return file.substr(0, file.size() - suffix.size());
    return "";
}

bool endsWith(const std::string &s, const std::string &suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isIdentifier(const std::string &s)
{
    if (s.empty() || !(std::isalpha(uint8_t(s[0])) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(std::isalnum(uint8_t(c)) || c == '_'))
            return false;
    return true;
}

int usage()
{
    std::fprintf(stderr, "usage: dlscene [--out FILE.cpp] [--registry FILE.json] [--start NAME] [--fonts-out FILE.cpp]\n"
                         "               [--art-root DIR] SCENE.scene.json... FONT.font.json...\n"
                         "       dlscene --art-out FILE.cpp --art-root DIR\n"
                         "       dlscene --sound-out FILE.cpp --sound-root DIR --sound-work DIR --mmutil PATH\n"
                         "               --sound-target ds|pc [--stream-out DIR]\n"
                         "       dlscene --input-out FILE.cpp [--input input.json]\n"
                         "       dlscene --format SCENE.scene.json...\n"
                         "       dlscene --registry FILE.json [--docs FILE.json --engine-root DIR --doc-root DIR...]\n");
    return 2;
}

// The art run: every image under `root` into one generated .cpp.
int convertArt(const std::string &root, const std::string &artOut)
{
    std::vector<BakedArt> art;
    int errorCount = 0;
    for (const std::string &file : findArtFiles(root))
    {
        BakedArt baked;
        std::vector<std::string> errors, warnings;
        if (convertArtFile(root, file, baked, errors, warnings))
        {
            for (const BakedArt &other : art)
                if (other.name == baked.name)
                    errors.push_back(file + ": error: another file is also named '" + baked.name +
                                     "' (only the extension differs)");
            const Texture *t = Texture::find(baked.name.c_str());
            if (t && baked.name == t->name())
                errors.push_back(file + ": error: the game's code already makes a texture named '" + baked.name + "'");
            if (errors.empty())
                art.push_back(std::move(baked));
        }
        for (const std::string &w : warnings)
            std::fprintf(stderr, "%s\n", w.c_str());
        for (const std::string &e : errors)
            std::fprintf(stderr, "%s\n", e.c_str());
        errorCount += int(errors.size());
    }
    if (errorCount)
    {
        std::fprintf(stderr, "dlscene: %d error%s in the art\n", errorCount, errorCount == 1 ? "" : "s");
        return 1;
    }
    writeIfChanged(artOut, artToCpp(art));
    return 0;
}

// The map run: every Tiled map under `root` into one generated .cpp.
int convertMaps(const std::string &root, const std::string &out)
{
    std::vector<MapTileSet> tileSets;
    std::vector<ConvertedMap> maps;
    std::vector<std::string> errors, warnings;
    for (const std::string &file : findMapFiles(root))
    {
        ConvertedMap m;
        if (convertMapFile(root, file, m, tileSets, errors, warnings))
            maps.push_back(std::move(m));
    }
    for (const MapTileSet &t : tileSets)
    {
        const Texture *existing = Texture::find((t.name + "/image").c_str());
        if (existing && t.name + "/image" == existing->name())
            errors.push_back(t.source + ": error: a texture named '" + t.name + "/image' exists already");
    }
    // (The maps' scenes are compiled by the scene run, with the other scenes: their
    // objects may be instances of them.)
    for (const std::string &w : warnings)
        std::fprintf(stderr, "%s\n", w.c_str());
    for (const std::string &e : errors)
        std::fprintf(stderr, "%s\n", e.c_str());
    if (!errors.empty())
    {
        std::fprintf(stderr, "dlscene: %d error%s in the maps\n", int(errors.size()), errors.size() == 1 ? "" : "s");
        return 1;
    }
    writeIfChanged(out, "// Generated by dlscene from the maps folder. Do not edit; edit the maps in Tiled.\n\n" +
                            mapsToCpp(tileSets, maps));
    return 0;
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

std::string upper(std::string s)
{
    for (char &c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// The sound run: every sound under `root` into one generated .cpp (docs/sound.html).
int convertSounds(const std::string &root, const std::string &work, const std::string &mmutil,
                  const std::string &target, const std::string &soundOut, const std::string &streamOut)
{
    namespace fs = std::filesystem;
    if (target != "ds" && target != "pc")
    {
        std::fprintf(stderr, "dlscene: error: --sound-target must be ds or pc\n");
        return 2;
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
        writeIfChanged(soundOut, soundToCpp({}, {}, {}));
        return 0;
    }

    // Each file under a generated name in the work folder (emptied first).
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);
    int errorCount = 0;
    std::vector<std::string> inputs, macros(files.size()); // mmutil's inputs; each file's ID in its header
    std::vector<uint16_t> lengths(files.size(), 0);         // effects: frames at 60 per second
    std::vector<ChipSound> chips;                            // the chip sounds, in file order
    std::vector<int> chipIndex(files.size(), -1);            // each chip sound's place in `chips`
    for (size_t i = 0; i < files.size(); i++)
    {
        const SoundFile &f = files[i];
        for (size_t j = 0; j < i; j++)
            if (files[j].name == f.name)
            {
                std::fprintf(stderr, "%s: error: another file is also named '%s' (only the extension differs)\n",
                             f.path.c_str(), f.name.c_str());
                errorCount++;
            }
        char id[16];
        std::snprintf(id, sizeof id, "%c%04u", f.kind == SoundKind::Music ? 'm' : 's', unsigned(i));
        std::string to;
        if (f.kind == SoundKind::Chip) // a chip sound: its numbers, compiled; nothing for mmutil
        {
            std::vector<std::string> errors;
            ChipSoundSettings settings;
            if (!readChipSound(f.path, settings, errors))
            {
                for (const std::string &e : errors)
                    std::fprintf(stderr, "%s\n", e.c_str());
                errorCount += int(errors.size());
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
                std::fprintf(stderr, "%s: error: can't copy it to %s\n", f.path.c_str(), to.c_str());
                errorCount++;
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
                for (const std::string &e : errors)
                    std::fprintf(stderr, "%s\n", e.c_str());
                errorCount += int(errors.size());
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
                for (const std::string &e : errors)
                    std::fprintf(stderr, "%s\n", e.c_str());
                errorCount += int(errors.size());
                continue;
            }
            if (isStreamed(settings, recording.seconds()))
            {
                if (streamOut.empty())
                {
                    std::fprintf(stderr, "%s: error: a streamed recording, but dlscene has no --stream-out\n",
                                 f.path.c_str());
                    errorCount++;
                    continue;
                }
                if (!writeStream(f.path, recording, settings, streamPath.generic_string(), errors))
                {
                    for (const std::string &e : errors)
                        std::fprintf(stderr, "%s\n", e.c_str());
                    errorCount += int(errors.size());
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
                std::fprintf(stderr, "%s: warning: %.1f s of audio, %d KB of RAM as an effect (its import settings "
                                     "say \"stream\": false)\n",
                             f.path.c_str(), stored.seconds(), int(stored.samples.size() * 2 / 1024));
            to = work + "/" + id + ".wav";
            if (!writeWav16(to, stored))
            {
                std::fprintf(stderr, "%s: error: can't write %s\n", f.path.c_str(), to.c_str());
                errorCount++;
                continue;
            }
            macros[i] = "SFX_" + upper(id);
            lengths[i] = effectLengthFrames(stored);
        }
        inputs.push_back(to);
    }
    if (errorCount)
    {
        std::fprintf(stderr, "dlscene: %d error%s in the sounds\n", errorCount, errorCount == 1 ? "" : "s");
        return 1;
    }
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
        writeIfChanged(soundOut, soundToCpp({}, entries, names, chips));
        return 0;
    }

    // mmutil: the bank, and a header with the IDs it chose.
    const std::string bankPath = work + "/soundbank.bin", headerPath = work + "/soundbank.h";
    std::string command = "\"" + mmutil + "\" -y" + (target == "ds" ? " -d" : "") + " -o \"" + bankPath +
                          "\" -h \"" + headerPath + "\"";
    for (const std::string &in : inputs)
        command += " \"" + in + "\"";
    const std::string log = work + "/mmutil.log";
    std::string bankBytes, header, logText;
    if (runCommand(command, log) != 0 || !readFile(bankPath, bankBytes) || !readFile(headerPath, header))
    {
        readFile(log, logText);
        std::fprintf(stderr, "%s\ndlscene: error: mmutil failed (%s)\n", logText.c_str(), mmutil.c_str());
        return 1;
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
            std::fprintf(stderr, "%s: error: mmutil gave it no ID (%s isn't in its header)\n", files[i].path.c_str(),
                         macros[i].c_str());
            return 1;
        }
        entries.push_back({nullptr, files[i].kind, uint16_t(it->second), lengths[i]});
        names.push_back(files[i].name);
    }
    const std::vector<uint8_t> bank(bankBytes.begin(), bankBytes.end());
    writeIfChanged(soundOut, soundToCpp(bank, entries, names, chips));
    return 0;
}

// The input run: the game's input.json (optional) into a generated .cpp.
int convertInput(const std::string &file, const std::string &out)
{
    std::string text, cpp;
    if (file.empty() || !std::filesystem::exists(file))
    {
        writeIfChanged(out, emptyInputMap());
        return 0;
    }
    if (!readFile(file, text))
    {
        std::fprintf(stderr, "%s: error: can't read it\n", file.c_str());
        return 1;
    }
    std::vector<std::string> errors;
    if (!convertInputMap(file, text, cpp, errors))
    {
        for (const std::string &e : errors)
            std::fprintf(stderr, "%s\n", e.c_str());
        return 1;
    }
    writeIfChanged(out, cpp);
    return 0;
}

// --format: each scene file rewritten in the canonical layout (scene_file.h), its
// comments kept. Files already in it are left untouched.
int formatScenes(const std::vector<std::string> &paths)
{
    int failed = 0;
    for (const std::string &path : paths)
    {
        std::ifstream in(path, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        if (!in)
        {
            std::fprintf(stderr, "%s: error: can't read it\n", path.c_str());
            failed++;
            continue;
        }
        std::string error;
        const std::string out = canonicalSceneText(text.str(), error);
        if (!error.empty())
        {
            std::fprintf(stderr, "%s: error: %s\n", path.c_str(), error.c_str());
            failed++;
            continue;
        }
        if (out == text.str())
            continue;
        std::ofstream(path, std::ios::binary) << out;
        std::printf("formatted %s\n", path.c_str());
    }
    return failed ? 1 : 0;
}

} // namespace

// docs.json from the engine's and the game's headers; the game's gaps are warnings.
void writeDocs(const std::string &out, const std::string &engineRoot, const std::vector<std::string> &gameRoots)
{
    std::vector<std::string> files = findSourceFiles(engineRoot), gameFiles;
    for (const std::string &root : gameRoots)
        for (const std::string &f : findSourceFiles(root))
            gameFiles.push_back(f);
    files.insert(files.end(), gameFiles.begin(), gameFiles.end());
    std::vector<std::string> errors;
    const DocSet docs = extractDocs(files, errors);
    for (const std::string &e : errors)
        std::fprintf(stderr, "dlscene: warning: %s\n", e.c_str());
    // One line for all of them, naming the first few: a game in progress has many.
    std::vector<std::string> missing;
    for (const std::string &root : gameRoots)
        for (const std::string &name : undocumented(docs, root))
            missing.push_back(name);
    if (!missing.empty())
    {
        std::string list;
        for (size_t i = 0; i < missing.size() && i < 4; i++)
            list += (i ? ", " : "") + missing[i];
        std::fprintf(stderr, "dlscene: warning: %d game types and members have no /// doc (%s%s); the editor's "
                             "tooltips show them\n",
                     int(missing.size()), list.c_str(), missing.size() > 4 ? ", ..." : "");
    }
    writeIfChanged(out, docsJson(docs));
}

int main(int argc, char **argv)
{
    std::string out, registryOut, start, fontsOut, artOut, artRoot;
    std::string soundOut, soundRoot, soundWork, mmutil, soundTarget, streamOut;
    std::string inputOut, inputFile;
    std::string mapsOut, mapRoot;
    std::string docsOut, engineRoot;
    std::vector<std::string> inputs, fontInputs, docRoots;
    std::string startOther; // START_SCENE_OTHER: a one-screen scene for the other screen
    bool format = false;
    // The scenes' default screen plan: project.json's, in the game folder (the current one).
    {
        std::vector<std::string> planErrors;
        if (!loadProjectScreenPlan(".", planErrors))
        {
            for (const std::string &e : planErrors)
                std::fprintf(stderr, "dlscene: error: %s\n", e.c_str());
            return 1;
        }
    }
    for (int i = 1; i < argc; i++)
    {
        std::string arg = argv[i];
        if (arg == "--format")
            format = true;
        else if (arg == "--start-other" && i + 1 < argc)
            startOther = argv[++i];
        else if ((arg == "--out" || arg == "--registry" || arg == "--start" || arg == "--fonts-out" ||
             arg == "--art-out" || arg == "--art-root") &&
            i + 1 < argc)
            (arg == "--out"        ? out
             : arg == "--registry" ? registryOut
             : arg == "--start"    ? start
             : arg == "--fonts-out" ? fontsOut
             : arg == "--art-out"  ? artOut
                                   : artRoot) = argv[++i];
        else if ((arg == "--sound-out" || arg == "--sound-root" || arg == "--sound-work" || arg == "--mmutil" ||
                  arg == "--sound-target") &&
                 i + 1 < argc)
            (arg == "--sound-out"    ? soundOut
             : arg == "--sound-root" ? soundRoot
             : arg == "--sound-work" ? soundWork
             : arg == "--mmutil"     ? mmutil
                                     : soundTarget) = argv[++i];
        else if (arg == "--stream-out" && i + 1 < argc)
            streamOut = argv[++i];
        else if ((arg == "--input-out" || arg == "--input") && i + 1 < argc)
            (arg == "--input-out" ? inputOut : inputFile) = argv[++i];
        else if ((arg == "--maps-out" || arg == "--map-root") && i + 1 < argc)
            (arg == "--maps-out" ? mapsOut : mapRoot) = argv[++i];
        else if ((arg == "--docs" || arg == "--engine-root") && i + 1 < argc)
            (arg == "--docs" ? docsOut : engineRoot) = argv[++i];
        else if (arg == "--doc-root" && i + 1 < argc)
            docRoots.push_back(argv[++i]);
        else if (arg.rfind("--", 0) == 0)
            return usage();
        else if (endsWith(arg, ".font.json"))
            fontInputs.push_back(arg);
        else
            inputs.push_back(arg);
    }
    if (format)
        return formatScenes(inputs);
    if (!inputOut.empty())
        return convertInput(inputFile, inputOut);
    if (!soundOut.empty())
    {
        if (soundRoot.empty() || soundWork.empty() || mmutil.empty())
            return usage();
        return convertSounds(soundRoot, soundWork, mmutil, soundTarget, soundOut, streamOut);
    }
    if (out.empty() && fontsOut.empty() && artOut.empty() && mapsOut.empty() && registryOut.empty())
        return usage();

    registry::verify(); // the same check the game runs at start-up

    // Only the type registry and its docs: the editor's refresh after a source file
    // changes (docs/editor-plan.md, section 5.11). Scenes aren't read, so one that already
    // uses a property being added doesn't stop it.
    if (out.empty() && fontsOut.empty() && artOut.empty() && mapsOut.empty())
    {
        writeIfChanged(registryOut, registryJson());
        if (!docsOut.empty())
            writeDocs(docsOut, engineRoot, docRoots);
        return 0;
    }

    if (!artOut.empty())
        return convertArt(artRoot, artOut);
    if (!mapsOut.empty())
        return convertMaps(mapRoot, mapsOut);

    // The game's imported textures and sounds, by name: scenes may name them.
    std::vector<std::string> artNames, soundNames;
    if (!artRoot.empty())
        for (const std::string &file : findArtFiles(artRoot))
            artNames.push_back(artName(artRoot, file));
    if (!soundRoot.empty())
        for (const SoundFile &f : findSoundFiles(soundRoot))
            soundNames.push_back(f.name);

    // Fonts first: scenes name them.
    int fontErrors = 0;
    std::vector<std::string> fontNames;
    std::string fontsCpp = "// Generated by dlscene from the .font.json files. Do not edit.\n\n"
                           "#include \"duality/render/font.h\"\n\n#include <cstdint>\n";
    for (const std::string &input : fontInputs)
    {
        BakedFont font;
        std::vector<std::string> errors;
        if (convertFontFile(input, font, errors))
        {
            bool duplicate = false;
            for (const std::string &n : fontNames)
                duplicate = duplicate || n == font.name;
            if (duplicate)
                errors.push_back(input + ": error: a font named '" + font.name + "' exists already (the engine's fonts "
                                 "are in fonts/)");
            else
            {
                fontNames.push_back(font.name);
                fontsCpp += fontToCpp(font);
            }
        }
        for (const std::string &e : errors)
            std::fprintf(stderr, "%s\n", e.c_str()); // "file: error: message"
        fontErrors += int(errors.size());
    }
    if (out.empty()) // fonts only (the PC host)
    {
        if (fontErrors)
        {
            std::fprintf(stderr, "dlscene: %d error%s\n", fontErrors, fontErrors == 1 ? "" : "s");
            return 1;
        }
        writeIfChanged(fontsOut, fontsCpp);
        return 0;
    }

    std::string cpp = "// Generated by dlscene from the scene files. Do not edit; edit the .scene.json files.\n\n"
                      "#include \"duality/nodes/io/scene_data.h\"\n\n#include <cstdint>\n";
    std::vector<std::string> names;
    int errors = fontErrors;

    // Every scene's name, so Scene properties ("fruitScene": "fruit") can be checked;
    // the maps are scenes too, and their layers' names. Every scene's source, for
    // instances (docs/scenes.html, section 8): the files, and the maps' scenes.
    std::vector<std::string> allNames, mapLayers;
    std::map<std::string, std::string> sourceFiles; // scene name -> file
    std::vector<std::pair<std::string, std::string>> maps; // map name -> its scene (JSON)
    for (const std::string &input : inputs)
    {
        allNames.push_back(sceneName(input));
        sourceFiles[sceneName(input)] = input;
    }
    if (!mapRoot.empty())
    {
        std::vector<std::string> mapErrors; // the map run reports them
        maps = mapScenes(mapRoot);
        for (const auto &[name, json] : maps)
        {
            if (sourceFiles.count(name))
            {
                std::fprintf(stderr, "%s: error: map '%s' and scene file '%s' have the same name\n", mapRoot.c_str(),
                             name.c_str(), sourceFiles[name].c_str());
                errors++;
            }
            allNames.push_back(name);
        }
        mapLayers = mapLayerNames(mapRoot, mapErrors);
    }
    const SceneSource sources = [&](const std::string &name) -> std::optional<std::string> {
        auto file = sourceFiles.find(name);
        std::string text;
        if (file != sourceFiles.end() && readFile(file->second, text))
            return text;
        for (const auto &[mapScene, json] : maps)
            if (mapScene == name)
                return json;
        return std::nullopt;
    };

    // The scene files, then the maps' scenes.
    std::vector<std::pair<std::string, std::string>> toConvert; // (where, scene name)
    for (const std::string &input : inputs)
        toConvert.push_back({input, sceneName(input)});
    for (const auto &[name, json] : maps)
        toConvert.push_back({mapRoot + "/" + name + ".tmj", name});
    for (const auto &[input, name] : toConvert)
    {
        if (!isIdentifier(name))
        {
            std::fprintf(stderr, "%s: error: scene files are named NAME.scene.json, NAME being letters, "
                                 "digits and _\n", input.c_str());
            errors++;
            continue;
        }
        std::optional<std::string> text = sources(name);
        if (!text)
        {
            std::fprintf(stderr, "%s: error: can't read the file\n", input.c_str());
            errors++;
            continue;
        }
        ConvertResult r = convertScene(*text, allNames, fontNames, artNames, soundNames, mapLayers, sources);
        for (const std::string &e : r.errors)
            std::fprintf(stderr, "%s: error: %s\n", input.c_str(), e.c_str());
        errors += int(r.errors.size());
        if (!r.ok())
            continue;

        names.push_back(name);
        cpp += "\n// " + input + " (" + std::to_string(r.bytes.size()) + " bytes)\n";
        cpp += "static const uint8_t " + name + "_bytes[] = {";
        for (size_t i = 0; i < r.bytes.size(); i++)
        {
            char hex[8];
            std::snprintf(hex, sizeof hex, "0x%02x,", r.bytes[i]);
            cpp += (i % 16 == 0 ? "\n    " : " ") + std::string(hex);
        }
        cpp += "\n};\nDL_SCENE(" + name + ", " + name + "_bytes);\n";
    }

    // The scene main() starts in: --start, or the only scene there is.
    if (start.empty() && names.size() == 1)
        start = names[0];
    if (errors == 0)
    {
        bool known = false;
        for (const std::string &n : names)
            known = known || n == start;
        if (start.empty())
        {
            std::fprintf(stderr, "dlscene: error: several scenes; set START_SCENE in the Makefile "
                                 "(or: build START_SCENE=name)\n");
            errors++;
        }
        else if (!known)
        {
            std::string list;
            for (const std::string &n : names)
                list += " " + n;
            std::fprintf(stderr, "dlscene: error: START_SCENE '%s' is not a scene (scenes:%s)\n",
                         start.c_str(), list.c_str());
            errors++;
        }
        bool otherKnown = startOther.empty();
        for (const std::string &n : names)
            otherKnown = otherKnown || n == startOther;
        if (!otherKnown)
        {
            std::fprintf(stderr, "dlscene: error: START_SCENE_OTHER '%s' is not a scene\n", startOther.c_str());
            errors++;
        }
    }
    if (errors)
    {
        std::fprintf(stderr, "dlscene: %d error%s\n", errors, errors == 1 ? "" : "s");
        return 1;
    }

    cpp += "\n// The scene the game starts in (START_SCENE); read by the engine's main().\n";
    cpp += "extern const char *const dlStartScene = \"" + start + "\";\n";
    cpp += "// A one-screen scene on the other screen at start (START_SCENE_OTHER; \"\": none).\n";
    cpp += "extern const char *const dlStartSceneOther = \"" + startOther + "\";\n";
    writeIfChanged(out, cpp);
    if (!fontsOut.empty())
        writeIfChanged(fontsOut, fontsCpp);
    if (!registryOut.empty())
        writeIfChanged(registryOut, registryJson());
    if (!docsOut.empty())
        writeDocs(docsOut, engineRoot, docRoots);
    return 0;
}
