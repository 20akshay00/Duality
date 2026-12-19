#include "duality/asset_pipeline/project/item_table_file.h"

#include "duality/core/hash.h"
#include "third_party/nlohmann/json.hpp"

#include <cctype>
#include <cstdint>

namespace {

using json = nlohmann::ordered_json;

// The comment lines before the opening brace, as written (trailing blank space trimmed).
std::string commentBefore(const std::string &text)
{
    const size_t brace = text.find('{');
    std::string before = text.substr(0, brace == std::string::npos ? 0 : brace);
    while (!before.empty() && std::isspace(static_cast<unsigned char>(before.back())))
        before.pop_back();
    return before.empty() ? "" : before + "\n";
}

bool wholeNumber(const json &v) { return v.is_number_integer(); }

void readItem(const std::string &id, const json &v, ItemEntry &item, std::vector<std::string> &errors)
{
    item.id = id;
    if (!v.is_object())
    {
        errors.push_back(id + ": an item is an object ({ \"name\": ... })");
        return;
    }
    for (const auto &[key, value] : v.items())
    {
        if (key == "name" || key == "description")
        {
            if (!value.is_string())
                errors.push_back(id + ": " + key + " must be text");
            else
                (key == "name" ? item.name : item.description) = value.get<std::string>();
        }
        else if (key == "icon" || key == "max")
        {
            const long long limit = key == "icon" ? 65535 : 0x7fffffff;
            if (!wholeNumber(value) || value.get<long long>() < 0 || value.get<long long>() > limit)
                errors.push_back(id + ": " + key + " must be a whole number from 0 to " + std::to_string(limit));
            else
                (key == "icon" ? item.icon : item.max) = int(value.get<long long>());
        }
        else if (key == "tags")
        {
            if (!value.is_array())
                errors.push_back(id + ": tags must be a list of names ([\"key\", \"quest\"])");
            else
                for (const json &t : value)
                {
                    const std::string problem = t.is_string() ? itemNameProblem(t.get<std::string>()) : "not text";
                    if (!problem.empty())
                        errors.push_back(id + ": tag " + t.dump() + ": " + problem);
                    else
                        item.tags.push_back(t.get<std::string>());
                }
        }
        else if (key == "data")
        {
            if (!value.is_object())
                errors.push_back(id + ": data must be an object of whole numbers ({ \"price\": 30 })");
            else
                for (const auto &[name, n] : value.items())
                {
                    std::string problem = itemNameProblem(name);
                    if (problem.empty() && (!wholeNumber(n) || n.get<long long>() < INT32_MIN || n.get<long long>() > INT32_MAX))
                        problem = "must be a whole number (32 bits)";
                    if (!problem.empty())
                        errors.push_back(id + ": data " + name + ": " + problem);
                    else
                        item.data.push_back({name, int32_t(n.get<long long>())});
                }
        }
        else
            errors.push_back(id + ": unknown field \"" + key + "\" (name, description, icon, max, tags, data)");
    }
}

} // namespace

std::string itemNameProblem(const std::string &name)
{
    if (name.empty())
        return "empty";
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
            return "use letters, digits and '_' only";
    return "";
}

std::string itemIdProblem(const ItemTableFile &table, const std::string &id, int except)
{
    std::string problem = itemNameProblem(id);
    if (!problem.empty())
        return id + ": " + problem;
    const uint32_t hash = core::hashName(id.c_str());
    if (hash == 0)
        return id + ": its hash is 0, which saves use for an empty slot: choose another id";
    for (size_t i = 0; i < table.items.size(); ++i)
    {
        if (int(i) == except)
            continue;
        if (table.items[i].id == id)
            return id + ": another item has this id";
        if (core::hashName(table.items[i].id.c_str()) == hash)
            return id + ": hashes like " + table.items[i].id + " (saves couldn't tell them apart): choose another id";
    }
    return "";
}

bool readItemTableFile(const std::string &text, ItemTableFile &out, std::vector<std::string> &errors)
{
    out = ItemTableFile{};
    json doc;
    try
    {
        doc = json::parse(text, nullptr, true, true); // allow comments
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(std::string("not valid JSON: ") + e.what());
        return false;
    }
    if (!doc.is_object())
    {
        errors.push_back("the file must be one object: { \"item_id\": { ... }, ... }");
        return false;
    }
    out.leadingComment = commentBefore(text);
    const size_t before = errors.size();
    for (const auto &[id, value] : doc.items())
    {
        const std::string problem = itemIdProblem(out, id);
        if (!problem.empty())
        {
            errors.push_back(problem);
            continue;
        }
        ItemEntry item;
        readItem(id, value, item, errors);
        out.items.push_back(item);
    }
    return errors.size() == before;
}

std::string writeItemTableFile(const ItemTableFile &table)
{
    std::string out = table.leadingComment + "{";
    for (size_t i = 0; i < table.items.size(); ++i)
    {
        const ItemEntry &item = table.items[i];
        json fields = json::object();
        if (!item.name.empty())
            fields["name"] = item.name;
        if (!item.description.empty())
            fields["description"] = item.description;
        if (item.icon)
            fields["icon"] = item.icon;
        if (item.max)
            fields["max"] = item.max;
        if (!item.tags.empty())
            fields["tags"] = item.tags;
        if (!item.data.empty())
        {
            json data = json::object();
            for (const auto &[key, value] : item.data)
                data[key] = value;
            fields["data"] = data;
        }
        // One line per item: a diff shows which item changed.
        std::string line = fields.dump(-1, ' ', false);
        out += std::string(i ? "," : "") + "\n  " + json(item.id).dump() + ": " + line;
    }
    out += table.items.empty() ? "}\n" : "\n}\n";
    return out;
}
