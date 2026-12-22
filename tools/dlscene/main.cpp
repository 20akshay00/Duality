// dlscene: the scene converter program, run by the build (duality.mk).
//
//   dlscene --out build/scenes.cpp [--registry build/registry.json] [--start NAME] [--start-other NAME]
//           [--low-processor-mode 1]
//           scenes/*.scene.json
//           [--fonts-out build/fonts.cpp fonts/*.font.json] [--art-root art]
//   dlscene --art-out build/art.cpp --art-root art
//   dlscene --sound-out build/sound.cpp --sound-root sounds --sound-work build/sounds
//           --mmutil PATH --sound-target ds|pc
//   dlscene --input-out build/input.cpp [--input input.json]
//   dlscene --tables-out build/tables --data data   (writes tables.h and tables.cpp)
//   dlscene --maps-out build/maps.cpp --map-root maps
//   dlscene --materials-out build/materials.cpp --material-root materials [--art-root art]
//   dlscene --models-out build/models.cpp --model-root models [--art-root art] [--texture-cache DIR]
//   (also writes build/models.costs.json, the meshes' and textures' sizes; --texture-cache: where 3D
//   textures' slow encodings are kept between runs; any run that bakes them)
//   dlscene --effects-out build/effects.cpp --effect-root effects [--art-root art]
//   dlscene --keyframes-out build/keyframes.cpp --keyframe-root animations
//   dlscene --strings-out build/nitrofs/strings --strings strings.csv
//   dlscene --stories-out build/dialogue/source --dialogue dialogue [--data data]
//   (the story sources inklecate compiles: the folder copied with the item and flag functions declared,
//   and ink's literal item and flag names checked against data/items.json and data/flags.json; duality/asset_pipeline/stories/story_sources.h)
//   (the ROM's string tables, duality/asset_pipeline/strings/string_table_builder.h; the scene run
//   takes --strings too, to check Label text shaped like a key)
//   (scene runs take --material-root, --model-root, --effect-root and --keyframe-root too: scenes name materials,
//   meshes, models' scenes and effects; and --model-costs build/models.costs.json for their
//   budgets; material runs take --model-root: models bring materials)
//   dlscene --format scenes/*.scene.json      (rewrites them in the canonical layout)
//   dlscene --registry build/registry.json    (the types only, for the editor)
//
// It is compiled per game, on the PC, from the engine's platform-neutral code
// plus the game's own sources, so it knows the game's node types, properties
// and textures (docs/learning/scenes.html, section 6). For each scene file it reports
// every problem as "file: node: message" and fails the build, or writes the
// binaries into one generated .cpp:
//
//     static const uint8_t level1_bytes[] = { ... };
//     DL_SCENE(level1, level1_bytes);
//     extern const char *const dlStartScene = "level1";   // used by the engine's main()
//
// Fonts (*.font.json, duality/asset_pipeline/fonts/font_converter.h) are baked into a second
// generated .cpp, one global Font each; Font properties in the scenes are
// checked against them. The PC host, which reads scene files itself, runs
// dlscene with fonts only (--fonts-out without --out).
//
// Art (duality/asset_pipeline/art/art_converter.h): with --art-out, every .aseprite / .ase /
// .png under --art-root is converted into a third generated .cpp, one Texture
// each, named by its path there ("characters/robot"); nothing else is done in
// that run. With --out, --art-root only gives the names, so scenes may name
// those textures.
//
// Sounds (duality/asset_pipeline/sound/sound_converter.h): with --sound-out, every effect and
// module under --sound-root is prepared in --sound-work and packed by mmutil
// (Maxmod's utility, from BlocksDS) into a soundbank for the DS (--sound-target ds)
// or for the PC host's headless Maxmod (pc); the bank and a name -> ID table go
// into a fourth generated .cpp. Streamed recordings are written under --stream-out
// (the ROM's files: build/nitrofs), as sounds/NAME.dls, re-encoded only when their
// file or import settings changed. Nothing else is done in that run.
//
// Maps (duality/asset_pipeline/maps/map_converter.h): with --maps-out, every Tiled map under
// --map-root gives its tile sets' images, TileSets and TileMapData, in one more
// generated .cpp (the DS and the PC host both compile it in); large layers go to
// --stream-out's maps/chunks.bin instead, read as the camera nears them. With --out,
// --map-root adds the maps' scenes to the scene run (compiled into scenes.cpp with
// the scene files: their objects may be instances of scene files, and scene files
// may instance maps; docs/learning/scenes.html, section 8), and their layers' names for
// TileMap properties.
//
// Reference docs (docs.json, beside registry.json) are dldoc's (tools/dldoc), not
// dlscene's: they need libclang, which a ROM build doesn't.
//
// Input map (duality/asset_pipeline/project/input_converter.h): with --input-out, the game's
// input.json (if --input names one that exists) becomes a generated .cpp that
// binds its actions at start-up. Nothing else is done in that run.
// Data tables (duality/asset_pipeline/tables/tables_converter.h): with --tables-out, the game's data/
// folder becomes tables.h (a typed struct per table, scripts include it) and tables.cpp (the rows, and
// the items table registering the engine's item kinds). The build runs it as dltables, this program
// linked without the game's sources: those include tables.h, so they can't be built before it.
//
// The outputs are only rewritten when their contents change, so an unchanged
// scene doesn't trigger a rebuild of the ROM.
//
// The conversions themselves live in duality/asset_pipeline/, one make...Cpp function per run (the
// tests call them); this file only reads the flags, prints the messages and writes the files.

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/art/texture_3d_converter.h"
#include "duality/asset_pipeline/fonts/font_converter.h"
#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/models/effect_converter.h"
#include "duality/asset_pipeline/scenes/keyframe_converter.h"
#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/project/input_converter.h"
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/scenes/scene_file.h"
#include "duality/asset_pipeline/scenes/scene_folder.h"
#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/asset_pipeline/sound/sound_folder.h"
#include "duality/asset_pipeline/stories/story_sources.h"
#include "duality/asset_pipeline/tables/tables_converter.h"
#include "duality/nodes/object/registry.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

bool endsWith(const std::string &s, const std::string &suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

int usage()
{
    std::fprintf(stderr, "usage: dlscene [--out FILE.cpp] [--registry FILE.json] [--start NAME] [--fonts-out FILE.cpp]\n"
                         "               [--art-root DIR] SCENE.scene.json... FONT.font.json...\n"
                         "       dlscene --art-out FILE.cpp --art-root DIR\n"
                         "       dlscene --sound-out FILE.cpp --sound-root DIR --sound-work DIR --mmutil PATH\n"
                         "               --sound-target ds|pc [--stream-out DIR]\n"
                         "       dlscene --input-out FILE.cpp [--input input.json]\n"
                         "       dlscene --models-out FILE.cpp --model-root DIR [--art-root DIR] [--texture-cache DIR]\n"
                         "       dlscene --format SCENE.scene.json...\n"
                         "       dlscene --registry FILE.json\n");
    return 2;
}

// Prints a run's messages and writes its .cpp; `what` names the run in the count of errors
// ("in the art"; empty for the scene run).
int finish(const GeneratedCpp &run, const std::string &path, const char *what)
{
    for (const std::string &w : run.warnings)
        std::fprintf(stderr, "%s\n", w.c_str());
    for (const std::string &e : run.errors)
        std::fprintf(stderr, "%s\n", e.c_str());
    if (!run.ok())
    {
        const size_t n = run.errors.size();
        std::fprintf(stderr, "dlscene: %d error%s%s%s\n", int(n), n == 1 ? "" : "s", *what ? " in the " : "", what);
        return 1;
    }
    std::string old;
    if (!run.report.empty() && (!readTextFile(path, old) || old != run.cpp))
        for (const std::string &line : run.report)
            std::printf("%s\n", line.c_str());
    writeTextIfChanged(path, run.cpp);
    return 0;
}

// --format: each scene file rewritten in the canonical layout (scene_file.h), its
// comments kept. Files already in it are left untouched.
int formatScenes(const std::vector<std::string> &paths)
{
    int failed = 0;
    for (const std::string &path : paths)
    {
        std::string text;
        if (!readTextFile(path, text))
        {
            std::fprintf(stderr, "%s: error: can't read it\n", path.c_str());
            failed++;
            continue;
        }
        std::string error;
        const std::string out = canonicalSceneText(text, error);
        if (!error.empty())
        {
            std::fprintf(stderr, "%s: error: %s\n", path.c_str(), error.c_str());
            failed++;
            continue;
        }
        if (out == text)
            continue;
        writeTextIfChanged(path, out);
        std::printf("formatted %s\n", path.c_str());
    }
    return failed ? 1 : 0;
}

} // namespace

int main(int argc, char **argv)
{
    SceneRunInputs scenes;
    std::string out, registryOut, fontsOut, artOut;
    std::string soundOut, soundWork, mmutil, soundTarget, streamOut;
    std::string lowProcessorMode; // "1": idle frames from the start
    std::string inputOut, inputFile, tablesOut, dataDir, mapsOut, materialsOut, modelsOut, effectsOut, keyframesOut, textureCache;
    std::string stringsOut, storiesOut, dialogueDir;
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
        const std::string arg = argv[i];
        std::string *value = arg == "--out"             ? &out
                             : arg == "--registry"      ? &registryOut
                             : arg == "--start"         ? &scenes.start
                             : arg == "--start-other"   ? &scenes.startOther
                             : arg == "--low-processor-mode" ? &lowProcessorMode
                             : arg == "--fonts-out"     ? &fontsOut
                             : arg == "--art-out"       ? &artOut
                             : arg == "--art-root"      ? &scenes.artRoot
                             : arg == "--sound-out"     ? &soundOut
                             : arg == "--sound-root"    ? &scenes.soundRoot
                             : arg == "--sound-work"    ? &soundWork
                             : arg == "--mmutil"        ? &mmutil
                             : arg == "--sound-target"  ? &soundTarget
                             : arg == "--stream-out"    ? &streamOut
                             : arg == "--input-out"     ? &inputOut
                             : arg == "--input"         ? &inputFile
                             : arg == "--tables-out"    ? &tablesOut
                             : arg == "--data"          ? &dataDir
                             : arg == "--maps-out"      ? &mapsOut
                             : arg == "--map-root"      ? &scenes.mapRoot
                             : arg == "--materials-out" ? &materialsOut
                             : arg == "--material-root" ? &scenes.materialRoot
                             : arg == "--models-out"    ? &modelsOut
                             : arg == "--model-root"    ? &scenes.modelRoot
                             : arg == "--effects-out"   ? &effectsOut
                             : arg == "--model-costs"   ? &scenes.modelCosts
                             : arg == "--effect-root"   ? &scenes.effectRoot
                             : arg == "--keyframes-out" ? &keyframesOut
                             : arg == "--keyframe-root" ? &scenes.keyframeRoot
                             : arg == "--texture-cache" ? &textureCache
                             : arg == "--strings-out"   ? &stringsOut
                             : arg == "--strings"       ? &scenes.stringsFile
                             : arg == "--stories-out"   ? &storiesOut
                             : arg == "--dialogue"      ? &dialogueDir
                                                        : nullptr;
        if (arg == "--format")
            format = true;
        else if (value && i + 1 < argc)
            *value = argv[++i];
        else if (arg.rfind("--", 0) == 0)
            return usage();
        else if (endsWith(arg, ".font.json"))
            scenes.fontFiles.push_back(arg);
        else
            scenes.sceneFiles.push_back(arg);
    }
    scenes.lowProcessorMode = lowProcessorMode == "1";
    if (format)
        return formatScenes(scenes.sceneFiles);
    if (!inputOut.empty())
        return finish(makeInputCpp(inputFile), inputOut, "input map");
    if (!tablesOut.empty())
    {
        const GeneratedTables tables = makeTablesCode(dataDir);
        if (tables.source.ok())
            writeTextIfChanged(tablesOut + "/tables.h", tables.header);
        return finish(tables.source, tablesOut + "/tables.cpp", "data tables");
    }
    if (!storiesOut.empty())
    {
        const std::vector<StorySourceProblem> problems = prepareStorySources(dialogueDir, storiesOut, dataDir);
        for (const StorySourceProblem &p : problems)
            std::fprintf(stderr, "%s\n", p.text().c_str());
        return problems.empty() ? 0 : 1;
    }
    if (!stringsOut.empty())
    {
        std::vector<std::string> errors, warnings;
        const bool ok = writeStringFiles(scenes.stringsFile, stringsOut, errors, warnings);
        for (const std::string &w : warnings)
            std::fprintf(stderr, "%s\n", w.c_str());
        for (const std::string &e : errors)
            std::fprintf(stderr, "%s\n", e.c_str());
        return ok ? 0 : 1;
    }
    if (!soundOut.empty())
    {
        if (scenes.soundRoot.empty() || soundWork.empty() || mmutil.empty())
            return usage();
        return finish(makeSoundCpp(scenes.soundRoot, soundWork, mmutil, soundTarget, streamOut), soundOut, "sounds");
    }
    if (out.empty() && fontsOut.empty() && artOut.empty() && mapsOut.empty() && materialsOut.empty() &&
        modelsOut.empty() && effectsOut.empty() && keyframesOut.empty() && registryOut.empty())
        return usage();

    registry::verify(); // the same check the game runs at start-up

    // Only the type registry: the editor's refresh after a source file changes
    // (docs/editor-plan.md, section 5.11; dldoc writes the docs beside it). Scenes aren't
    // read, so one that already uses a property being added doesn't stop it.
    if (out.empty() && fontsOut.empty() && artOut.empty() && mapsOut.empty() && materialsOut.empty() &&
        modelsOut.empty() && effectsOut.empty() && keyframesOut.empty())
    {
        writeTextIfChanged(registryOut, registryJson());
        return 0;
    }

    setTexture3DCacheFolder(textureCache);
    if (!artOut.empty())
        return finish(makeArtCpp(scenes.artRoot), artOut, "art");
    if (!mapsOut.empty())
        return finish(makeMapsCpp(scenes.mapRoot, streamOut), mapsOut, "maps");
    if (!modelsOut.empty())
    {
        AssetCosts costs;
        const GeneratedCpp run = makeModelsCpp(scenes.modelRoot, scenes.artRoot, &costs);
        if (run.ok())
            writeTextIfChanged(assetCostsPath(modelsOut), assetCostsJson(costs));
        return finish(run, modelsOut, "models");
    }
    if (!effectsOut.empty())
        return finish(makeEffectsCpp(scenes.effectRoot, scenes.artRoot), effectsOut, "effects");
    if (!keyframesOut.empty())
        return finish(makeKeyframesCpp(scenes.keyframeRoot), keyframesOut, "keyframe animations");
    if (!materialsOut.empty())
        return finish(makeMaterialsCpp(scenes.materialRoot, scenes.artRoot, scenes.modelRoot), materialsOut,
                      "materials");
    if (out.empty()) // fonts only (the PC host)
    {
        std::vector<std::string> fontNames;
        return finish(makeFontsCpp(scenes.fontFiles, fontNames), fontsOut, "");
    }

    std::string fontsCpp;
    if (finish(makeScenesCpp(scenes, fontsCpp), out, "") != 0)
        return 1;
    if (!fontsOut.empty())
        writeTextIfChanged(fontsOut, fontsCpp);
    if (!registryOut.empty())
        writeTextIfChanged(registryOut, registryJson());
    return 0;
}
