// Tests for ProjectWatcher (editor/project/game_folder/project_watcher.h): which outside changes it
// reports, and that it reports each once.

#include "editor/project/game_folder/project_watcher.h"
#include "tests/check.h"

#include <fstream>

namespace fs = std::filesystem;

namespace {

void write(const fs::path &p, const char *text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

// Moves the file's time on, as a save a moment later would.
void touchLater(const fs::path &p) { fs::last_write_time(p, fs::last_write_time(p) + std::chrono::seconds(2)); }

} // namespace

TEST(project_watcher_reports_outside_changes_once)
{
    const fs::path root = fs::temp_directory_path() / "dl_project_watcher";
    fs::remove_all(root);
    write(root / "scenes/world.scene.json", "{}");
    write(root / "art/robot.png", "x");
    write(root / "project.json", "{}");
    write(root / "source/walker.h", "x");
    ProjectWatcher w;
    w.watch(root.generic_string());
    CHECK(!w.scan().any());

    touchLater(root / "scenes/world.scene.json");
    ProjectChanges c = w.scan();
    CHECK(c.scenes.size() == 1 && c.scenes[0].find("world.scene.json") != std::string::npos && !c.assets);
    CHECK(!w.scan().any()); // reported once

    write(root / "art/characters/bat.png", "x"); // added, in a subfolder
    touchLater(root / "project.json");
    touchLater(root / "source/walker.h");        // the registry refresh's, not this
    c = w.scan();
    CHECK(c.assets && c.settings && c.scenes.empty() && !c.strings);

    fs::remove(root / "scenes/world.scene.json"); // removed
    CHECK(w.scan().scenes.size() == 1);

    write(root / "strings.csv", "key,en\n"); // the Strings panel's, not an asset
    c = w.scan();
    CHECK(c.strings && !c.assets && !c.settings);
}

TEST(project_watcher_skips_the_editors_own_moves)
{
    const fs::path root = fs::temp_directory_path() / "dl_project_watcher_moves";
    fs::remove_all(root);
    write(root / "scenes/world.scene.json", "{}");
    ProjectWatcher w;
    w.watch(root.generic_string());
    fs::rename(root / "scenes/world.scene.json", root / "scenes/level1.scene.json");
    w.markSeen({(root / "scenes/world.scene.json").generic_string(), (root / "scenes/level1.scene.json").generic_string()});
    CHECK(!w.scan().any());

    write(root / "models/sky.glb", "m"); // models and materials are assets too
    CHECK(w.scan().assets);
}

TEST(project_watcher_skips_the_editors_own_writes)
{
    // A scene's save and a chip sound's edit: marked seen, no reload (an asset's would convert them all).
    const fs::path root = fs::temp_directory_path() / "dl_project_watcher_writes";
    fs::remove_all(root);
    write(root / "scenes/world.scene.json", "{}");
    write(root / "sounds/blip.sfx.json", "{}");
    ProjectWatcher w;
    w.watch(root.generic_string());
    touchLater(root / "scenes/world.scene.json");
    touchLater(root / "sounds/blip.sfx.json");
    w.markSeen({(root / "scenes/world.scene.json").generic_string(), (root / "sounds/blip.sfx.json").generic_string()});
    CHECK(!w.scan().any());
    touchLater(root / "sounds/blip.sfx.json"); // not marked: an outside change
    CHECK(w.scan().assets);
}
