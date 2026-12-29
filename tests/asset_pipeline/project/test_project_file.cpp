// Tests for ProjectFile (duality/asset_pipeline/project/project_file.h): project.json in, checked,
// and the Makefile assignments dlproject writes.

#include "duality/asset_pipeline/project/project_file.h"
#include "duality/core/memory/engine_limits.h"
#include "tests/check.h"

#include <string>
#include <vector>

namespace {

bool hasError(const std::vector<std::string> &errors, const char *part)
{
    for (const std::string &e : errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

} // namespace

TEST(project_file_reads_settings_and_writes_make_assignments)
{
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(R"({
        // comments are allowed
        "name": "platformer", "title": "Duality: #1 $game", "startScene": "world",
        "collisionLayers": ["world", "player", ""] })",
                          p, errors));
    CHECK(p.name == "platformer" && p.startScene == "world" && p.subtitle.empty());
    CHECK(p.collisionLayers.size() == 3 && p.collisionLayers[1] == "player");
    const std::string mk = projectMakefile(p);
    CHECK(mk.find("NAME := platformer\n") != std::string::npos);
    CHECK(mk.find("GAME_TITLE := Duality: \\#1 $$game\n") != std::string::npos); // escaped for make
    CHECK(mk.find("START_SCENE := world\n") != std::string::npos);
    CHECK(mk.find("GAME_SUBTITLE") == std::string::npos); // unset: duality.mk's default
}

TEST(project_file_reports_every_problem)
{
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(!readProjectFile(R"({ "name": "My Game", "titel": "x", "author": 3,
                                "collisionLayers": [1], "meshLayers": 3 })",
                           p, errors));
    CHECK(hasError(errors, "needs \"title\""));
    CHECK(hasError(errors, "unknown key 'titel'"));
    CHECK(hasError(errors, "lower-case letters"));
    CHECK(hasError(errors, "\"author\" must be text"));
    CHECK(hasError(errors, "each layer is a name"));
    CHECK(hasError(errors, "\"meshLayers\": a list of at most 32 names"));
    CHECK(!readProjectFile(R"({ "name": "a", "title": "x;y" })", p, errors) && hasError(errors, "no ';'"));
    CHECK(!readProjectFile("{ \"name\": ", p, errors) && hasError(errors, "not JSON"));
}

TEST(project_file_writes_back_what_it_read)
{
    const std::string text = "// The platformer's settings.\n{\n  \"name\": \"platformer\",\n  \"title\": \"Duality: Platformer\",\n"
                             "  \"startScene\": \"world\",\n  \"collisionLayers\": [\"world\", \"player\"],\n"
                             "  \"meshLayers\": [\"world\", \"\", \"cave\"]\n}\n";
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(text, p, errors));
    CHECK(p.meshLayers.size() == 3 && p.meshLayers[2] == "cave");
    CHECK(p.leadingComment == "// The platformer's settings.\n");
    CHECK(writeProjectFile(p) == text);

    // Empty optional values and unnamed last layers are left out; quotes are escaped.
    p.leadingComment.clear();
    p.title = R"(A \ B)";
    p.startScene.clear();
    p.collisionLayers = {"world", "", ""};
    ProjectFile again;
    CHECK(readProjectFile(writeProjectFile(p), again, errors));
    CHECK(again.title == R"(A \ B)" && again.startScene.empty() && again.collisionLayers.size() == 1);
}

TEST(project_file_checks_fields_for_the_editor)
{
    ProjectFile p;
    p.name = "My Game";
    p.title = "Title;";
    std::vector<std::string> errors;
    checkProjectFile(p, errors);
    CHECK(errors.size() == 2 && hasError(errors, "lower-case") && hasError(errors, "no ';'"));
}

TEST(project_file_has_a_start_scene_for_the_other_screen)
{
    const std::string text = "{\n  \"name\": \"screens\",\n  \"title\": \"Two screens\",\n"
                             "  \"startScene\": \"level\",\n  \"startSceneOther\": \"inventory\"\n}\n";
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(text, p, errors) && p.startSceneOther == "inventory");
    CHECK(writeProjectFile(p) == text);
    CHECK(projectMakefile(p).find("START_SCENE_OTHER := inventory\n") != std::string::npos);
}

TEST(project_file_turns_on_idle_frames)
{
    const std::string text = "{\n  \"name\": \"menu\",\n  \"title\": \"Menu\",\n  \"lowProcessorMode\": true\n}\n";
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(text, p, errors) && p.lowProcessorMode);
    CHECK(writeProjectFile(p) == text);
    CHECK(projectMakefile(p).find("LOW_PROCESSOR_MODE := 1\n") != std::string::npos);
    p.lowProcessorMode = false; // the default: left out
    CHECK(writeProjectFile(p).find("lowProcessorMode") == std::string::npos);
    CHECK(projectMakefile(p).find("LOW_PROCESSOR_MODE") == std::string::npos);
    CHECK(!readProjectFile("{ \"name\": \"m\", \"title\": \"M\", \"lowProcessorMode\": \"yes\" }", p, errors));
}

TEST(project_file_names_its_console)
{
    const std::string text = "{\n  \"name\": \"big\",\n  \"title\": \"Big\",\n  \"console\": \"DSi\"\n}\n";
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(text, p, errors) && p.console == "DSi");
    CHECK(writeProjectFile(p) == text);
    CHECK(projectMakefile(p).find("CONSOLE := DSi\n") != std::string::npos);

    // The default (DS) isn't written; anything else is an error.
    p.console = "DS";
    CHECK(writeProjectFile(p).find("console") == std::string::npos);
    p.console = "3DS";
    checkProjectFile(p, errors);
    CHECK(hasError(errors, "\"console\""));
}

TEST(project_file_marks_the_receiver)
{
    const std::string text = "{\n  \"name\": \"dlreceive\",\n  \"title\": \"dlreceive\",\n  \"link\": \"receiver\"\n}\n";
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(text, p, errors) && p.link == "receiver");
    CHECK(writeProjectFile(p) == text);
    CHECK(projectMakefile(p).find("LINK := receiver\n") != std::string::npos);

    // Left out by default (not written, no LINK line); anything else is an error.
    p.link = "";
    CHECK(writeProjectFile(p).find("link") == std::string::npos);
    CHECK(projectMakefile(p).find("LINK") == std::string::npos);
    p.link = "sender";
    checkProjectFile(p, errors);
    CHECK(hasError(errors, "\"link\""));
}

TEST(project_file_names_its_vram_recipe)
{
    const std::string text = "{\n  \"name\": \"cube\",\n  \"title\": \"Cube\",\n"
                             "  \"screenPlan\": {\"BG0\":\"3D\",\"BG1\":\"Labels\",\"BG2\":\"Off\",\"BG3\":\"Off\"},\n"
                             "  \"vramRecipe\": \"3D\"\n}\n";
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(readProjectFile(text, p, errors) && p.hasVramRecipe && p.vramRecipe == VramRecipe::threeD());
    CHECK(writeProjectFile(p) == text);

    // A game's own is written as its banks, and read back the same.
    p.vramRecipe.banks[4] = BankSetting{BankUse::Cpu, 0};
    ProjectFile again;
    CHECK(readProjectFile(writeProjectFile(p), again, errors) && again.vramRecipe == p.vramRecipe);
    CHECK(writeProjectFile(p).find("\"E\":\"Cpu\"") != std::string::npos);

    // The standard plan's Image layers don't fit the 3D recipe's main screen.
    CHECK(!readProjectFile(R"({ "name": "a", "title": "A", "vramRecipe": "3D" })", p, errors));
    CHECK(hasError(errors, "no Image layers"));
}

TEST(project_file_sets_engine_limits)
{
    ProjectFile p;
    std::vector<std::string> errors;
    // A value equal to the default is dropped: the file and the build only carry changes.
    CHECK(readProjectFile(R"({ "name": "a", "title": "A",
        "limits": { "labels": 200, "sceneMemory": 262144, "tweens": 32 } })",
                          p, errors));
    CHECK(p.limits.size() == 2 && p.limits.at("labels") == 200);
    CHECK(projectLimit(p, "labels") == 200 && projectLimit(p, "tweens") == DL_TWEENS_DEFAULT);
    // Written in the table's order, one per line; the Makefile gets the flags in the same order.
    CHECK(writeProjectFile(p).find("\"limits\": {\n    \"sceneMemory\": 262144,\n    \"labels\": 200\n  }") !=
          std::string::npos);
    CHECK(projectMakefile(p).find("LIMIT_DEFINES := -DDL_SCENE_MEMORY=262144 -DDL_LABELS=200\n") != std::string::npos);
    ProjectFile again;
    CHECK(readProjectFile(writeProjectFile(p), again, errors) && again.limits == p.limits);
    // No changes: no "limits" and no flags.
    CHECK(readProjectFile(R"({ "name": "a", "title": "A" })", p, errors));
    CHECK(writeProjectFile(p).find("limits") == std::string::npos);
    CHECK(projectMakefile(p).find("LIMIT_DEFINES") == std::string::npos);
}

TEST(project_file_refuses_bad_engine_limits)
{
    ProjectFile p;
    std::vector<std::string> errors;
    CHECK(!readProjectFile(R"({ "name": "a", "title": "A",
        "limits": { "lables": 200, "labels": 5, "particles": 100, "tweens": "many" } })",
                           p, errors));
    CHECK(hasError(errors, "unknown limit 'lables'"));
    CHECK(hasError(errors, "Labels: between 8 and 1024"));
    CHECK(hasError(errors, "Particles: a multiple of 32"));
    CHECK(hasError(errors, "'tweens' must be a whole number"));
    p = ProjectFile{};
    p.name = "a";
    p.title = "A";
    p.limits["labels"] = 100000; // as the editor might hold it
    errors.clear();
    checkProjectFile(p, errors);
    CHECK(hasError(errors, "Labels: between"));
}
