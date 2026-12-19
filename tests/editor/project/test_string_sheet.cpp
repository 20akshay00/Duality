// Tests for the Strings panel's table (editor/project/strings/string_sheet.h) and the key rename that
// follows into scenes and is reported in code (editor/project/strings/key_rename.h).

#include "editor/project/strings/key_rename.h"
#include "editor/project/strings/string_sheet.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

void write(const fs::path &p, const std::string &text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string read(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

bool isLabel(const std::string &type) { return type == "Label" || type == "RichTextLabel"; }

} // namespace

TEST(string_sheet_edits_undo_and_save)
{
    const fs::path root = fs::temp_directory_path() / "dl_string_sheet";
    fs::remove_all(root);
    write(root / "strings.csv", "key,en,fr\nMENU_START,Start,Commencer\nMENU_QUIT,Quit,\n");
    StringSheet sheet;
    std::vector<std::string> errors;
    CHECK(sheet.load((root / "strings.csv").string(), errors) && errors.empty());
    CHECK(sheet.rowCount() == 2 && sheet.languageCount() == 2 && !sheet.isDirty());
    CHECK(sheet.missing(1, 1) && !sheet.missing(0, 1));

    const uint32_t before = sheet.revision();
    sheet.setText(1, 1, "Quitter");
    CHECK(sheet.isDirty() && sheet.revision() != before && !sheet.missing(1, 1));
    sheet.setText(1, 1, "Quitter"); // the same text: no step
    CHECK(sheet.undoLabel() == "Edit MENU_QUIT");

    CHECK(!sheet.keyProblem("MENU_START").empty()); // taken
    CHECK(sheet.keyProblem("MENU_START", 0).empty()); // its own name
    CHECK(!sheet.keyProblem("menu").empty());
    CHECK(sheet.keyProblem("TITLE").empty());
    const int title = sheet.addKey("TITLE");
    CHECK(title == 2 && sheet.missing(title, 0) && sheet.missing(title, 1));

    CHECK(!sheet.languageProblem("fr").empty() && !sheet.languageProblem("French").empty());
    CHECK(sheet.languageProblem("pt_BR").empty());
    sheet.addLanguage("de");
    CHECK(sheet.languageCount() == 3 && sheet.missing(0, 2));
    sheet.removeLanguage(2);
    sheet.renameKey(0, "MENU_BEGIN");
    sheet.removeKey(2);
    CHECK(sheet.rowOf("MENU_BEGIN") == 0 && sheet.rowOf("TITLE") == -1);

    sheet.undo(); // the removal
    CHECK(sheet.rowOf("TITLE") == 2);
    sheet.undo(); // the rename
    CHECK(sheet.rowOf("MENU_START") == 0);
    sheet.redo();
    CHECK(sheet.rowOf("MENU_BEGIN") == 0 && sheet.canRedo());

    std::string error;
    CHECK(sheet.save(error) && !sheet.isDirty());
    CHECK(read(root / "strings.csv") == "key,en,fr\nMENU_BEGIN,Start,Commencer\nMENU_QUIT,Quit,Quitter\nTITLE,,\n");
    sheet.undo(); // back past the save: unsaved again
    CHECK(sheet.isDirty());
}

TEST(string_sheet_refuses_a_file_it_cant_read)
{
    const fs::path root = fs::temp_directory_path() / "dl_string_sheet_bad";
    fs::remove_all(root);
    write(root / "strings.csv", "key,en\nmenu start,Start\n");
    StringSheet sheet;
    std::vector<std::string> errors;
    CHECK(!sheet.load((root / "strings.csv").string(), errors) && !sheet.isOpen());
    CHECK(errors.size() == 1 && errors[0].find("strings.csv:2") != std::string::npos);

    sheet.create((root / "new.csv").string()); // a new table is written by its first save
    CHECK(sheet.isOpen() && sheet.isDirty() && sheet.languageCount() == 1);
    std::string error;
    CHECK(sheet.save(error) && read(root / "new.csv") == "key,en\n");
}

TEST(key_rename_follows_labels_in_scenes)
{
    const fs::path root = fs::temp_directory_path() / "dl_key_rename";
    fs::remove_all(root);
    write(root / "scenes/menu.scene.json",
          "{\n  \"nodes\": [\n"
          "    { \"name\": \"Menu\", \"type\": \"Node2D\" },\n"
          "    { \"name\": \"Title\", \"type\": \"Label\", \"parent\": \".\", \"props\": { \"text\": \"OLD_KEY\" } },\n"
          "    { \"name\": \"Note\", \"type\": \"Sprite2D\", \"parent\": \".\", \"props\": { \"text\": \"OLD_KEY\" } },\n"
          "    { \"name\": \"Box\", \"instance\": \"box\", \"parent\": \".\", \"overrides\": { \"Caption\": { \"text\": \"OLD_KEY\" } } }\n"
          "  ]\n}\n");
    write(root / "scenes/other.scene.json",
          "{\n  \"nodes\": [\n    { \"name\": \"Other\", \"type\": \"Label\", \"props\": { \"text\": \"OTHER\" } }\n  ]\n}\n");
    write(root / "scenes/open.scene.json",
          "{\n  \"nodes\": [\n    { \"name\": \"Open\", \"type\": \"Label\", \"props\": { \"text\": \"OLD_KEY\" } }\n  ]\n}\n");
    write(root / "source/menu.h", "// OLD_KEY in a comment isn't a literal\ntitle->setText(\"OLD_KEY\");\n");

    const std::string other = read(root / "scenes/other.scene.json");
    std::vector<std::string> errors;
    const std::vector<std::string> changed =
        renameKeyInSceneFiles(root.string(), "OLD_KEY", "NEW_KEY", isLabel, {"open"}, errors);
    CHECK(errors.empty() && changed == std::vector<std::string>{"menu"});
    const std::string menu = read(root / "scenes/menu.scene.json");
    CHECK(menu.find("\"text\": \"NEW_KEY\" } },") != std::string::npos);          // the Label
    CHECK(menu.find("\"Note\", \"type\": \"Sprite2D\", \"parent\": \".\", \"props\": { \"text\": \"OLD_KEY\"") !=
          std::string::npos);                                                    // not a Label: left alone
    CHECK(menu.find("\"Caption\": { \"text\": \"NEW_KEY\" }") != std::string::npos); // an instance's inner Label
    CHECK(read(root / "scenes/other.scene.json") == other);                       // nothing to change: not written
    CHECK(read(root / "scenes/open.scene.json").find("OLD_KEY") != std::string::npos); // skipped (open)

    // The undoable command an open scene gets, applied and reverted.
    SceneFile file;
    std::string error;
    CHECK(readSceneFile(read(root / "scenes/open.scene.json"), file, error));
    std::unique_ptr<CommandGroup> command = keyRenameCommand(file, "OLD_KEY", "NEW_KEY", isLabel);
    CHECK(command && command->size() == 1);
    command->apply(file);
    CHECK(file.nodes[0].value["props"]["text"] == "NEW_KEY");
    command->revert(file);
    CHECK(file.nodes[0].value["props"]["text"] == "OLD_KEY");
    CHECK(!keyRenameCommand(file, "NOT_THERE", "X_Y", isLabel));

    CHECK(keyLiterals(root.string(), "OLD_KEY") == std::vector<std::string>{"source/menu.h:2"});
}
