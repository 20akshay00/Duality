// StringSheet: a game's strings.csv as the Strings panel edits it (docs/game-features-plan.md, F9).
// Plain C++, tested (tests/editor/project/test_string_sheet.cpp).
//
// The table is small (hundreds of rows at most), so undo keeps snapshots of it: every edit is one step.
// Edits change only the sheet; save() writes the file. A file the build can't read (parseStringTable's
// errors) loads as a problem to show, not a table, so the panel never writes over text it didn't
// understand.
//
//     StringSheet sheet;
//     if (!sheet.load(folder + "/strings.csv", errors)) { ... }
//     sheet.setText(sheet.rowOf("MENU_START"), 1, "Commencer");
//     sheet.save(error);
#pragma once

#include "duality/asset_pipeline/strings/string_table_builder.h"

#include <cstdint>
#include <string>
#include <vector>

class StringSheet
{
public:
    // Reads the file. false, with the build's messages in `errors`, if it can't be read or parsed;
    // the sheet is then closed. No file at `path` is an error too (create() makes one).
    bool load(const std::string &path, std::vector<std::string> &errors);
    // A new table at `path` ("key,en"), not yet written: dirty, so save() writes it.
    void create(const std::string &path);
    void close();
    bool isOpen() const { return !path_.empty(); }
    const std::string &path() const { return path_; }

    // Writes the table if it has unsaved changes. false (and `error`) if it can't.
    bool save(std::string &error);
    bool isDirty() const { return revision_ != savedRevision_; }
    // Moves with every change (edit, undo, redo, load), never 0: the preview builds its files again.
    uint32_t revision() const { return revision_; }

    const StringTable &table() const { return table_; }
    int rowCount() const { return int(table_.rows.size()); }
    int languageCount() const { return int(table_.languages.size()); }
    int rowOf(const std::string &key) const; // -1 if there's no such key
    const std::string &text(int row, int language) const { return table_.rows[size_t(row)].texts[size_t(language)]; }
    // An empty cell: the game shows the first language's text there (the build warns).
    bool missing(int row, int language) const { return text(row, language).empty(); }

    // Why `key` can't be a new key (or `row`'s new name); "" if it can.
    std::string keyProblem(const std::string &key, int row = -1) const;
    // Why `code` can't be a new language; "" if it can.
    std::string languageProblem(const std::string &code) const;

    // The edits, one undo step each. Callers check keyProblem / languageProblem first.
    void setText(int row, int language, const std::string &text);
    int addKey(const std::string &key); // after the last row; returns its row
    void renameKey(int row, const std::string &key);
    void removeKey(int row);
    void addLanguage(const std::string &code); // a new last column, its cells empty
    void removeLanguage(int language);         // never the only one

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    std::string undoLabel() const { return canUndo() ? undo_.back().label : ""; }
    std::string redoLabel() const { return canRedo() ? redo_.back().label : ""; }
    void undo();
    void redo();

private:
    struct Snapshot
    {
        StringTable table;
        std::string label;
    };
    void record(const std::string &label); // before an edit
    void changed() { revision_++; }

    std::string path_;
    StringTable table_;
    std::vector<Snapshot> undo_, redo_;
    uint32_t revision_ = 1, savedRevision_ = 1;
};
