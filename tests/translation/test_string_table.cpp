// The strings in the current language (duality/translation/string_table.h), and the nodes that follow
// a language change: a Label whose text is a key, and a game node's onLanguageChanged.

#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/translation/string_table.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>

namespace {

const char *const CSV = "key,en,fr\n"
                        "MENU_START,Start,Commencer\n"
                        "MENU_QUIT,Quit,Quitter\n"
                        "HUD_SCORE,Score: %d,Score : %d\n"
                        "CAFE,Cafe,Caf\xC3\xA9\n";

// The table's files where openRomFile finds them, then translation::init() with the console in `console`.
void startWith(os::Language console, const char *csv = CSV)
{
    StringTable table;
    StringFiles files;
    std::vector<std::string> errors, warnings;
    CHECK(parseStringTable(csv, table, errors) && buildStringFiles(table, files, errors, warnings));
    auto &rom = host_platform::counters().romFiles;
    for (auto it = rom.begin(); it != rom.end();)
        it = it->first.rfind("strings/", 0) == 0 ? rom.erase(it) : std::next(it);
    rom["strings/languages.bin"] = files.languages;
    for (const auto &[code, bytes] : files.tables)
        rom["strings/" + code + ".bin"] = bytes;
    host_platform::console().settings.language = console;
    os::init();
    translation::init();
}

bool same(const char *a, const char *b) { return a && b && std::strcmp(a, b) == 0; }

struct Listener : Node
{
    int heard = 0;
    void onLanguageChanged() override { heard++; }
};

} // namespace

TEST(translation_takes_the_consoles_language_or_the_first)
{
    startWith(os::Language::French);
    CHECK(translation::languageCount() == 2 && same(translation::languageAt(1), "fr"));
    CHECK(same(translation::language(), "fr"));
    CHECK(same(translation::find("MENU_START"), "Commencer") && same(translation::tr("CAFE"), "Caf\xE9"));
    CHECK(translation::find("NOPE") == nullptr && same(translation::tr("NOPE"), "NOPE"));
    CHECK(same(Node::tr("MENU_QUIT"), "Quitter"));

    startWith(os::Language::German); // the table has no de: the first column
    CHECK(same(translation::language(), "en") && same(translation::tr("MENU_START"), "Start"));
    translation::reset();
}

TEST(translation_changes_language_at_the_start_of_a_frame)
{
    startWith(os::Language::English);
    const uint16_t before = translation::revision();
    CHECK(!translation::setLanguage("de")); // not in the table: nothing changes
    CHECK(translation::setLanguage("fr"));
    CHECK(same(translation::language(), "en") && translation::revision() == before); // asked, not yet done
    CHECK(translation::applyLanguageChange());
    CHECK(same(translation::language(), "fr") && translation::revision() != before);
    CHECK(same(translation::tr("MENU_QUIT"), "Quitter"));
    CHECK(!translation::applyLanguageChange()); // nothing asked
    translation::reset();
}

TEST(no_strings_table_translates_nothing)
{
    host_platform::counters().romFiles.erase("strings/languages.bin");
    translation::init();
    CHECK(translation::languageCount() == 0 && same(translation::language(), ""));
    CHECK(!translation::setLanguage("en") && same(translation::tr("MENU_START"), "MENU_START"));
}

TEST(a_label_whose_text_is_a_key_follows_the_language)
{
    startWith(os::Language::English);
    Node2D root;
    Label title, plain, fixed;
    Listener listener;
    title.setText("MENU_START");
    plain.setText("Game over");
    fixed.setText("MENU_QUIT");
    fixed.setAutoTranslate(false);
    root.addChild(title);
    root.addChild(plain);
    root.addChild(fixed);
    root.addChild(listener);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(same(title.text(), "MENU_START") && same(title.displayedText(), "Start"));
    CHECK(same(plain.displayedText(), "Game over") && same(fixed.displayedText(), "MENU_QUIT"));
    CHECK(title.textBox().text == title.displayedText());

    // Asked for during a frame, the change comes with the next one: labels, then the game's nodes.
    translation::setLanguage("fr");
    tree.process();
    CHECK(same(title.displayedText(), "Start") && listener.heard == 0);
    translation::applyLanguageChange();
    title.strip.changed = false;
    tree.process();
    CHECK(same(title.displayedText(), "Commencer") && title.strip.changed && listener.heard == 1);
    CHECK(same(title.text(), "MENU_START") && same(fixed.displayedText(), "MENU_QUIT"));
    tree.process();
    CHECK(listener.heard == 1); // once per change

    // A label out of the tree during a change catches up as it enters.
    root.removeChild(title);
    translation::setLanguage("en");
    translation::applyLanguageChange();
    tree.process();
    root.addChild(title);
    CHECK(same(title.displayedText(), "Start"));

    // A translation is any length: a Label keeps the key, not the text.
    fixed.setAutoTranslate(true);
    CHECK(same(fixed.displayedText(), "Quit"));
    tree.unload();
    translation::reset();
}

TEST(a_rich_text_label_reveals_its_new_text_again)
{
    startWith(os::Language::English);
    Node2D root;
    RichTextLabel line;
    line.setText("CAFE");
    line.revealSpeed = 0; // all at once
    root.addChild(line);
    SceneTree tree;
    tree.setRoot(root);
    tree.process();
    CHECK(same(line.displayedText(), "Cafe") && line.visibleCharacters() < 0);

    line.setVisibleCharacters(2);
    translation::setLanguage("fr");
    translation::applyLanguageChange();
    tree.process();
    CHECK(same(line.displayedText(), "Caf\xE9") && line.visibleCharacters() < 0); // revealed again, in full
    tree.unload();
    translation::reset();
}
