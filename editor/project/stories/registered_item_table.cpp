#include "editor/project/stories/registered_item_table.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/tables/data_folder.h"
#include "duality/core/hash.h"

#include <fstream>
#include <sstream>

RegisteredItemTable::~RegisteredItemTable()
{
    if (!defs_.empty() && items::kindCount() > 0 && &items::kindAt(0) == defs_.data())
        items::setTable(nullptr, 0);
}

std::vector<std::string> RegisteredItemTable::load(const std::string &itemsPath)
{
    items::setTable(nullptr, 0); // nothing points into the old storage while it is replaced
    file_ = {};
    tags_.clear();
    defs_.clear();
    std::vector<std::string> errors;
    std::ifstream in(utf8Path(itemsPath), std::ios::binary);
    if (in)
    {
        std::ostringstream text;
        text << in.rdbuf();
        readDataTableFile(text.str(), file_, errors);
    }
    // The pointers below go into file_'s strings, which no longer move. A column of the wrong type
    // (a problem the build reports) reads as its default.
    const ItemColumns columns = itemColumns(file_);
    const auto cell = [&](const DataRow &row, int c) { return c < 0 ? DataCell{} : row.cells[size_t(c)]; };
    for (const DataRow &row : file_.rows)
    {
        std::vector<const char *> &tags = tags_.emplace_back();
        if (columns.tags >= 0)
            for (const std::string &tag : row.cells[size_t(columns.tags)].tags)
                tags.push_back(tag.c_str());
    }
    for (size_t i = 0; i < file_.rows.size(); i++)
    {
        const DataRow &row = file_.rows[i];
        const std::string &name = columns.name >= 0 ? row.cells[size_t(columns.name)].text : row.id;
        const char *description = columns.description >= 0 ? row.cells[size_t(columns.description)].text.c_str() : "";
        defs_.push_back({row.id.c_str(), core::hashName(row.id.c_str()), (name.empty() ? row.id : name).c_str(),
                         description, int(cell(row, columns.icon).number), cell(row, columns.max).number,
                         tags_[i].data(), int(tags_[i].size())});
    }
    items::setTable(defs_.data(), int(defs_.size()));
    return errors;
}
