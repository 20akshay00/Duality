// DataTablesTab: Project Settings > Data, the game's data/ tables (duality/asset_pipeline/tables/):
// one table at a time, its columns (name and type) above a grid of its rows, one cell editor per type.
// Saved as it is edited, like the other tabs; a file that doesn't read is shown with its problem and
// not written over. Renaming a row renames it in the other tables' `ref` cells too.

#pragma once

#include "duality/asset_pipeline/tables/data_folder.h"
#include "editor/output_log/output_log.h"

#include <string>
#include <vector>

class DataTablesTab
{
public:
    // Reads the game's data/ folder (none: no tables yet).
    void open(const std::string &projectFolder);
    void draw(OutputLog &log);

private:
    void drawTablePicker(bool &changed);
    void drawColumns(DataTable &table, bool &changed);
    void drawRows(DataTable &table, bool &changed);
    bool drawCell(const DataColumn &column, DataCell &cell);
    void renameRow(DataTable &table, int row, const std::string &id);
    void save(const DataTable &table, OutputLog &log);

    std::string folder_;
    DataFolder data_;
    std::vector<std::string> fileErrors_; // by table: its file didn't read (shown, not edited)
    std::vector<bool> dirty_;             // by table: to be saved this frame
    int current_ = -1;
    std::string problem_; // the last edit refused
    std::string newTable_, newColumn_, newRow_;
    int newColumnType_ = 0;
    std::string draft_; // the text of the field being typed in (one at a time)
};
