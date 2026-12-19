#include "editor/project/stories/registered_item_table.h"

#include "duality/asset_pipeline/project/utf8_path.h"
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
    values_.clear();
    defs_.clear();
    std::vector<std::string> errors;
    std::ifstream in(utf8Path(itemsPath), std::ios::binary);
    if (in)
    {
        std::ostringstream text;
        text << in.rdbuf();
        readItemTableFile(text.str(), file_, errors);
    }
    // The pointers below go into file_'s strings, which no longer move.
    for (const ItemEntry &item : file_.items)
    {
        std::vector<const char *> &tags = tags_.emplace_back();
        for (const std::string &tag : item.tags)
            tags.push_back(tag.c_str());
        std::vector<ItemValue> &values = values_.emplace_back();
        for (const auto &[key, value] : item.data)
            values.push_back({key.c_str(), value});
    }
    for (size_t i = 0; i < file_.items.size(); i++)
    {
        const ItemEntry &item = file_.items[i];
        defs_.push_back({item.id.c_str(), core::hashName(item.id.c_str()),
                         (item.name.empty() ? item.id : item.name).c_str(), item.description.c_str(), item.icon,
                         item.max, tags_[i].data(), int(tags_[i].size()), values_[i].data(), int(values_[i].size())});
    }
    items::setTable(defs_.data(), int(defs_.size()));
    return errors;
}
