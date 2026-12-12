// Tests for the project list (editor/project/project_list/project_list.h): the scan for games, the
// rows' order and filter, tags, and rename and duplicate on disk.

#include "editor/project/project_list/project_list.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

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

void game(const fs::path &folder, const std::string &name, const std::string &title)
{
    write(folder / "project.json", "{ \"name\": \"" + name + "\", \"title\": \"" + title + "\" }\n");
}

std::string text(const fs::path &p) { return normalProjectFolder(utf8Text(p)); }

ProjectListRow row(const std::string &folder, const std::string &title, int64_t opened, bool favourite = false,
                   std::vector<std::string> tags = {})
{
    ProjectListRow r;
    r.known = {folder, opened, favourite, tags};
    r.title = title;
    return r;
}

} // namespace

TEST(project_list_scan_finds_games_only)
{
    const fs::path root = fs::temp_directory_path() / "dl_project_list_scan";
    fs::remove_all(root);
    game(root / "a", "a", "A");
    game(root / "deep/er/b", "b", "B");
    game(root / "a/inner", "inner", "Inside a game");    // not looked for: inside a game
    game(root / "c/build/x", "x", "In a build folder");  // skipped
    game(root / ".hidden/y", "y", "In a dot folder");    // skipped
    write(root / "other/project.json", "{ \"unrelated\": 1 }"); // not a duality project
    const std::vector<std::string> found = scanForProjects({utf8Text(root), utf8Text(root / "missing")});
    CHECK(found == (std::vector<std::string>{text(root / "a"), text(root / "deep/er/b")}));
    fs::remove_all(root);
}

TEST(project_list_scan_on_a_thread)
{
    const fs::path root = fs::temp_directory_path() / "dl_project_list_thread";
    fs::remove_all(root);
    game(root / "a", "a", "A");
    ProjectScan scan;
    scan.start({utf8Text(root)});
    CHECK(scan.running());
    std::optional<std::vector<std::string>> found;
    for (int i = 0; i < 1000 && !found; ++i)
    {
        found = scan.poll();
        if (!found)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(found && *found == (std::vector<std::string>{text(root / "a")}));
    CHECK(!scan.running() && !scan.poll());
    fs::remove_all(root);
}

TEST(project_list_scan_keeps_removed_out)
{
    std::vector<KnownProject> known{{"C:/g/a", 100, false, {}}};
    CHECK(addScannedProjects(known, {"C:/g/a", "C:/g/b", "C:/g/c"}, {"C:/g/c"}));
    CHECK(known.size() == 2 && known[1].folder == "C:/g/b" && known[1].lastOpened == 0);
    CHECK(!addScannedProjects(known, {"C:/g/a", "C:/g/b"}, {}));
}

TEST(project_list_order_puts_favourites_first)
{
    const std::vector<ProjectListRow> rows{row("C:/g/zeta", "Zeta", 300), row("C:/g/alpha", "alpha", 0),
                                           row("C:/g/mid", "Mid", 500, true), row("C:/g/old", "Beta", 100)};
    CHECK(projectListOrder(rows, ProjectListSort::LastOpened, "", "") == (std::vector<size_t>{2, 0, 3, 1}));
    CHECK(projectListOrder(rows, ProjectListSort::Title, "", "") == (std::vector<size_t>{2, 1, 3, 0}));
    CHECK(projectListOrder(rows, ProjectListSort::Folder, "", "") == (std::vector<size_t>{2, 1, 3, 0}));
}

TEST(project_list_filter_by_text_and_tag)
{
    const std::vector<ProjectListRow> rows{row("C:/g/zeta", "Zeta", 0, false, {"3d"}), row("C:/g/a", "Plat", 0),
                                           row("C:/games/b", "Other", 0, false, {"3d", "jam"})};
    CHECK(projectListOrder(rows, ProjectListSort::Folder, "ZET", "") == (std::vector<size_t>{0}));
    CHECK(projectListOrder(rows, ProjectListSort::Folder, "games", "") == (std::vector<size_t>{2}));
    CHECK(projectListOrder(rows, ProjectListSort::Folder, "", "3d") == (std::vector<size_t>{0, 2}));
    CHECK(projectListOrder(rows, ProjectListSort::Folder, "", "jam") == (std::vector<size_t>{2}));
    CHECK(projectListTags({rows[0].known, rows[2].known}) == (std::vector<std::string>{"3d", "jam"}));
}

TEST(project_list_parse_tags_and_folders)
{
    CHECK(parseProjectTags(" a, b ,, a,c ") == (std::vector<std::string>{"a", "b", "c"}));
    CHECK(parseProjectTags("  ").empty());
    CHECK(normalProjectFolder("c:\\games\\x\\") == "C:/games/x");
    CHECK(normalProjectFolder("C:/") == "C:/");
}

TEST(project_list_reads_rows)
{
    const fs::path root = fs::temp_directory_path() / "dl_project_list_rows";
    fs::remove_all(root);
    write(root / "g/project.json", "{ \"name\": \"g\", \"title\": \"Game\", \"icon\": \"art/i.bmp\", \"console\": \"DSi\" }");
    write(root / "g/art/i.bmp", "BM");
    const ProjectListRow r = readProjectListRow({text(root / "g"), 0, false, {}});
    CHECK(!r.missing && r.title == "Game" && r.console == "DSi" && r.iconPath == text(root / "g/art/i.bmp"));
    const ProjectListRow gone = readProjectListRow({text(root / "gone"), 0, false, {}});
    CHECK(gone.missing && gone.title == "gone");
    fs::remove_all(root);
}

TEST(project_list_rename_and_duplicate)
{
    const fs::path root = fs::temp_directory_path() / "dl_project_list_files";
    fs::remove_all(root);
    write(root / "g/project.json", "// kept\n{ \"name\": \"g\", \"title\": \"Game\" }");
    write(root / "g/scenes/main.scene.json", "{}");
    write(root / "g/build/big.o", "x");
    CHECK(renameProjectTitle(utf8Text(root / "g"), "New title").empty());
    CHECK(read(root / "g/project.json").find("\"New title\"") != std::string::npos);
    CHECK(read(root / "g/project.json").rfind("// kept", 0) == 0);
    CHECK(!renameProjectTitle(utf8Text(root / "g"), "").empty());

    std::string copy;
    CHECK(duplicateProject(text(root / "g"), copy).empty());
    CHECK(copy == text(root / "g-copy"));
    CHECK(fs::exists(root / "g-copy/scenes/main.scene.json") && !fs::exists(root / "g-copy/build"));
    CHECK(read(root / "g-copy/project.json").find("\"g_copy\"") != std::string::npos);
    CHECK(read(root / "g-copy/project.json").find("\"New title (copy)\"") != std::string::npos);
    CHECK(duplicateProject(text(root / "g"), copy).empty() && copy == text(root / "g-copy2"));
    CHECK(read(root / "g-copy2/project.json").find("\"g_copy2\"") != std::string::npos);
    CHECK(!duplicateProject(text(root / "none"), copy).empty());
    fs::remove_all(root);
}
