// ItemTableTab: Project Settings > Items, the game's items.json as a table (an id, name, max and
// icon per row; the selected item's description, tags and data below it). Saved as it is edited,
// like the other tabs; a file that doesn't read is shown with its problem and not written over.

#pragma once

#include "duality/asset_pipeline/project/item_table_file.h"
#include "editor/output_log/output_log.h"

#include <string>
#include <vector>

class ItemTableTab
{
public:
    // Reads the game's items.json (none: an empty table).
    void open(const std::string &projectFolder);
    void draw(OutputLog &log);

private:
    void drawDetails(ItemEntry &item, bool &changed);
    void save(OutputLog &log);

    std::string folder_;
    ItemTableFile table_;
    std::string fileError_; // items.json didn't read: shown, not edited
    std::string problem_;   // the last edit refused
    std::string newId_;
    int selected_ = -1;
    std::vector<std::string> idDrafts_; // the id fields' text while typed in, by item
    std::string tagsDraft_, dataDraft_; // the selected item's tags and data as text
    int draftsOf_ = -1;                 // the item the drafts were made from
};
