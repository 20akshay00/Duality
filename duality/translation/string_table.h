// The game's strings in the current language (docs/game-features-plan.md, F9).
//
// A game with a strings.csv gets one table per language in its ROM files (string_file.h). At start-up
// the engine takes the console's language when the table has it, else the CSV's first column. A
// Label whose text is a key shows the key's text in the current language, and follows a change;
// code asks with tr("KEY") (Node::tr), and Label::format takes the result as its format:
//
//     title->setText("MENU_START");                  // a key: shows "Commencer" in French
//     score->format(tr("HUD_SCORE"), points);        // "Score : %d"
//     translation::setLanguage("fr");                // from a settings menu: from the next frame on
//
// Memory: one block the size of the largest language's table, made once at start-up; a language
// change reads into it again (a read from the ROM, a few ms: do it from a menu). A text from
// find/tr stays valid until the language changes; a Label keeps the key, not the text.
#pragma once

#include <cstdint>

namespace translation {

// app::start, after os::init: reads the languages and loads the console's (or the first).
// Without a strings table in the ROM there are no languages, and nothing is translated.
void init();

// The table's languages, in the CSV's column order ("en", "fr"); 0 without a table.
int languageCount();
const char *languageAt(int index);
// The current language's code; "" without a table.
const char *language();
// Asks for a language of the table: it takes over at the start of the next frame, when every node
// gets onLanguageChanged(). false (nothing changes) if the table has no such language.
bool setLanguage(const char *code);
// The main loop's, at the start of a frame (tests call it too): loads the language asked for, if
// any. true if the language changed.
bool applyLanguageChange();
// The code the console's language setting stands for ("fr" for French).
const char *consoleLanguage();

// The key's text in the current language, or nullptr if the key isn't in the table.
const char *find(const char *key);
// The key's text, or the key itself if the table doesn't have it.
inline const char *tr(const char *key)
{
    const char *text = find(key);
    return text ? text : key;
}

// Moves on with every language change (never 0): a Label translated at an older revision looks
// its key up again.
uint16_t revision();

// Tests: forget the table and free its block, as before init().
void reset();

} // namespace translation
