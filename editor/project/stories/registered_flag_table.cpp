#include "editor/project/stories/registered_flag_table.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/tables/data_folder.h"
#include "duality/core/hash.h"

#include <fstream>
#include <sstream>

RegisteredFlagTable::~RegisteredFlagTable()
{
    if (!defs_.empty() && flags::count() > 0 && &flags::at(0) == defs_.data())
        flags::setTable(nullptr, 0);
}

std::vector<std::string> RegisteredFlagTable::load(const std::string &flagsPath)
{
    flags::setTable(nullptr, 0); // nothing points into the old storage while it is replaced
    file_ = {};
    defs_.clear();
    std::vector<std::string> errors;
    std::ifstream in(utf8Path(flagsPath), std::ios::binary);
    if (in)
    {
        std::ostringstream text;
        text << in.rdbuf();
        readDataTableFile(text.str(), file_, errors);
    }
    // The ids point into file_'s strings, which no longer move. A start column of the wrong type
    // (a problem the build reports) reads as 0, as the build would never let it.
    const int start = flagStartColumn(file_);
    const bool usable = start >= 0 && (file_.columns[size_t(start)].type == ColumnType::Int ||
                                       file_.columns[size_t(start)].type == ColumnType::Bool);
    for (const DataRow &row : file_.rows)
        defs_.push_back({row.id.c_str(), core::hashName(row.id.c_str()), usable ? row.cells[size_t(start)].number : 0});
    flags::setTable(defs_.data(), int(defs_.size()));
    return errors;
}
