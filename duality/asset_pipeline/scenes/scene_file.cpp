#include "duality/asset_pipeline/scenes/scene_file.h"

#include <algorithm>

namespace {

// --- Reading: where the comments and blank lines are ------------------------------------------
//
// nlohmann's parser skips comments, so a small scanner walks the text first and
// notes, for each comment, which entry (node or connection) or which part of the
// file it belongs to. It follows only brackets, strings and the top-level keys;
// the JSON itself is parsed by nlohmann afterwards.

struct ScannedEntry
{
    std::vector<std::string> comments;
    bool blankBefore = false;
};

struct ScannedSection // "nodes" or "connections"
{
    std::vector<std::string> before; // comments before the key
    std::vector<ScannedEntry> entries;
    std::vector<std::string> trailer;
};

struct Scan
{
    std::vector<std::string> header, end, trailer;
    ScannedSection nodes, connections;
};

class CommentScanner
{
public:
    explicit CommentScanner(const std::string &text) : t_(text) {}

    Scan run()
    {
        while (i_ < t_.size())
        {
            const char c = t_[i_];
            if (c == '\n')
            {
                if (!lineHasContent_)
                    sawBlank_ = true;
                lineHasContent_ = false;
                i_++;
            }
            else if (c == ' ' || c == '\t' || c == '\r')
                i_++;
            else if (c == '/' && i_ + 1 < t_.size() && t_[i_ + 1] == '/')
                lineComment();
            else if (c == '/' && i_ + 1 < t_.size() && t_[i_ + 1] == '*')
                blockComment();
            else
            {
                lineHasContent_ = true;
                token(c);
            }
        }
        return scan_;
    }

private:
    void lineComment()
    {
        lineHasContent_ = true;
        size_t end = t_.find('\n', i_);
        if (end == std::string::npos)
            end = t_.size();
        std::string text = t_.substr(i_ + 2, end - i_ - 2);
        if (!text.empty() && text.back() == '\r')
            text.pop_back();
        comment(text);
        i_ = end;
    }

    void blockComment()
    {
        lineHasContent_ = true;
        size_t end = t_.find("*/", i_ + 2);
        const std::string body = t_.substr(i_ + 2, (end == std::string::npos ? t_.size() : end) - i_ - 2);
        i_ = end == std::string::npos ? t_.size() : end + 2;
        size_t start = 0;
        while (start <= body.size()) // one comment line per line of the block
        {
            size_t nl = body.find('\n', start);
            std::string line = body.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
            const size_t first = line.find_first_not_of(" \t\r*");
            line = first == std::string::npos ? "" : " " + line.substr(first);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (!line.empty())
                comment(line);
            if (nl == std::string::npos)
                break;
            start = nl + 1;
        }
    }

    // Where a comment goes, by where the scanner is.
    void comment(const std::string &text)
    {
        const size_t depth = stack_.size();
        if (depth == 0)
            (closedTop_ ? scan_.trailer : scan_.header).push_back(text);
        else if (depth == 1)
            pendingTop_.push_back(text); // the next key's, or the end's
        else if (section_ && depth == 2)
            pending_.push_back(text); // the next entry's
        else if (section_ && !section_->entries.empty())
            section_->entries.back().comments.push_back(text); // inside an entry: moved above it
        else
            scan_.header.push_back(text);
    }

    void token(char c)
    {
        switch (c)
        {
        case '"':
            string();
            return;
        case '{':
        case '[':
            open(c);
            i_++;
            return;
        case '}':
        case ']':
            close();
            i_++;
            return;
        case ',':
            if (stack_.size() == 1)
                expectingKey_ = true;
            i_++;
            return;
        default:
            i_++; // numbers, true, false, null, ':'
        }
    }

    void string()
    {
        size_t j = i_ + 1;
        std::string text;
        while (j < t_.size() && t_[j] != '"')
        {
            if (t_[j] == '\\' && j + 1 < t_.size())
                j++;
            text += t_[j++];
        }
        i_ = j + 1;
        if (stack_.size() == 1 && expectingKey_)
        {
            key_ = text;
            expectingKey_ = false;
            std::vector<std::string> &before = key_ == "nodes"         ? scan_.nodes.before
                                               : key_ == "connections" ? scan_.connections.before
                                                                       : scan_.header;
            before.insert(before.end(), pendingTop_.begin(), pendingTop_.end());
            pendingTop_.clear();
        }
    }

    void open(char c)
    {
        stack_.push_back(c);
        const size_t depth = stack_.size();
        if (depth == 1)
            expectingKey_ = true;
        else if (depth == 2 && c == '[' && (key_ == "nodes" || key_ == "connections"))
        {
            section_ = key_ == "nodes" ? &scan_.nodes : &scan_.connections;
            sawBlank_ = false;
        }
        else if (depth == 3 && section_)
        {
            ScannedEntry e;
            e.comments = pending_;
            e.blankBefore = sawBlank_ && !section_->entries.empty();
            section_->entries.push_back(e);
            pending_.clear();
        }
    }

    void close()
    {
        if (stack_.empty())
            return;
        stack_.pop_back();
        const size_t depth = stack_.size();
        if (depth == 2 && section_)
            sawBlank_ = false; // an entry ended: blank lines count from here
        else if (depth == 1 && section_)
        {
            section_->trailer.insert(section_->trailer.end(), pending_.begin(), pending_.end());
            pending_.clear();
            section_ = nullptr;
        }
        else if (depth == 0)
        {
            scan_.end = pendingTop_;
            pendingTop_.clear();
            closedTop_ = true;
        }
    }

    const std::string &t_;
    size_t i_ = 0;
    Scan scan_;
    std::vector<char> stack_;
    std::string key_;
    bool expectingKey_ = false, closedTop_ = false;
    bool lineHasContent_ = false, sawBlank_ = false;
    ScannedSection *section_ = nullptr;
    std::vector<std::string> pending_, pendingTop_;
};

// --- Writing ------------------------------------------------------------------------------------

std::string scalar(const OrderedJson &v)
{
    return v.dump(-1, ' ', false, OrderedJson::error_handler_t::replace);
}

// A value on one line: [1, 2], { "a": 1 }.
std::string compact(const OrderedJson &v)
{
    if (v.is_array())
    {
        std::string s = "[";
        for (size_t i = 0; i < v.size(); i++)
            s += (i ? ", " : "") + compact(v[i]);
        return s + "]";
    }
    if (v.is_object())
    {
        if (v.empty())
            return "{}";
        std::string s = "{ ";
        bool first = true;
        for (auto it = v.begin(); it != v.end(); ++it)
        {
            s += (first ? "" : ", ") + scalar(OrderedJson(it.key())) + ": " + compact(it.value());
            first = false;
        }
        return s + " }";
    }
    return scalar(v);
}

// A node's (or connection's) keys in canonical order: these first, the others as read.
const std::vector<std::string> KEY_ORDER{"name",   "type",  "instance",  "parent", "editable", "locked", "grouped",
                                         "groups", "props", "overrides", "from", "signal", "to",       "method"};
const std::vector<std::string> HEAD_KEYS{"name",    "type", "instance", "parent", "editable", "locked",
                                         "grouped", "from", "signal",   "to",     "method"};

std::vector<std::string> orderedKeys(const OrderedJson &v)
{
    std::vector<std::string> keys;
    for (const std::string &k : KEY_ORDER)
        if (v.contains(k))
            keys.push_back(k);
    for (auto it = v.begin(); it != v.end(); ++it)
        if (std::find(KEY_ORDER.begin(), KEY_ORDER.end(), it.key()) == KEY_ORDER.end())
            keys.push_back(it.key());
    return keys;
}

std::string member(const OrderedJson &v, const std::string &key)
{
    return scalar(OrderedJson(key)) + ": " + compact(v.at(key));
}

// A member whose value is an object, wrapped between its entries to fit: the
// first entry after `"key": { `, the rest aligned under it.
std::string wrappedMember(const OrderedJson &v, const std::string &key, size_t column, const std::string &end)
{
    const OrderedJson &obj = v.at(key);
    const std::string lead = scalar(OrderedJson(key)) + ": { ";
    const std::string align(column + lead.size(), ' ');
    std::string out = lead, line = std::string(column, ' ') + lead;
    bool first = true;
    for (auto it = obj.begin(); it != obj.end(); ++it)
    {
        const std::string entry = scalar(OrderedJson(it.key())) + ": " + compact(it.value());
        const bool last = std::next(it) == obj.end();
        const size_t needed = entry.size() + (last ? 2 + end.size() : 1); // " }" + end, or ","
        if (!first && line.size() + 2 + needed > size_t(LINE_WIDTH)) // ", " + entry + its ending
        {
            out += ",\n" + align + entry;
            line = align + entry;
        }
        else
        {
            out += (first ? "" : ", ") + entry;
            line += (first ? "" : ", ") + entry;
        }
        first = false;
    }
    return out + " }" + end;
}

// One entry: on one line if it fits, else broken before props / overrides.
void writeEntry(std::string &out, const OrderedJson &v, size_t indent, bool comma)
{
    const std::string pad(indent, ' '), end = comma ? "," : "";
    const std::vector<std::string> keys = orderedKeys(v);
    std::string one = "{ ";
    for (size_t i = 0; i < keys.size(); i++)
        one += (i ? ", " : "") + member(v, keys[i]);
    one += " }" + end;
    if (keys.empty())
        one = "{}" + end;
    if (indent + one.size() <= size_t(LINE_WIDTH))
    {
        out += pad + one + "\n";
        return;
    }

    std::vector<std::string> head, rest;
    for (const std::string &k : keys)
        (std::find(HEAD_KEYS.begin(), HEAD_KEYS.end(), k) != HEAD_KEYS.end() ? head : rest).push_back(k);
    if (head.empty()) // nothing to start the line with: the first member leads
    {
        head.push_back(rest.front());
        rest.erase(rest.begin());
    }
    out += pad + "{ ";
    for (size_t i = 0; i < head.size(); i++)
        out += (i ? ", " : "") + member(v, head[i]);
    out += rest.empty() ? " }" + end + "\n" : ",\n";
    const size_t inner = indent + 2;
    for (size_t i = 0; i < rest.size(); i++)
    {
        const bool last = i + 1 == rest.size();
        const std::string tail = last ? " }" + end : ",";
        const std::string line = member(v, rest[i]) + tail;
        if (inner + line.size() <= size_t(LINE_WIDTH) || !v.at(rest[i]).is_object() || v.at(rest[i]).empty())
            out += std::string(inner, ' ') + line + "\n";
        else
            out += std::string(inner, ' ') + wrappedMember(v, rest[i], inner, tail) + "\n";
    }
}

void writeComments(std::string &out, const std::vector<std::string> &comments, size_t indent)
{
    for (const std::string &c : comments)
        out += std::string(indent, ' ') + "//" + c + "\n";
}

void writeSection(std::string &out, const char *key, const std::vector<std::string> &before,
                  const std::vector<SceneFileEntry> &entries, const std::vector<std::string> &trailer, bool comma)
{
    writeComments(out, before, 2);
    out += std::string("  \"") + key + "\": [\n";
    for (size_t i = 0; i < entries.size(); i++)
    {
        if (i > 0 && entries[i].blankBefore)
            out += "\n";
        writeComments(out, entries[i].comments, 4);
        writeEntry(out, entries[i].value, 4, i + 1 < entries.size());
    }
    writeComments(out, trailer, 4);
    out += std::string("  ]") + (comma ? "," : "") + "\n";
}

// The entries of an array of objects, with their scanned comments.
bool fillEntries(const OrderedJson &array, const ScannedSection &scanned, const char *key,
                 std::vector<SceneFileEntry> &out, std::string &error)
{
    if (!array.is_array())
        return error = std::string("\"") + key + "\" must be a list", false;
    for (size_t i = 0; i < array.size(); i++)
    {
        if (!array[i].is_object())
            return error = std::string("\"") + key + "\"[" + std::to_string(i) + "] must be an object { ... }", false;
        SceneFileEntry e;
        e.value = array[i];
        if (i < scanned.entries.size())
        {
            e.comments = scanned.entries[i].comments;
            e.blankBefore = scanned.entries[i].blankBefore;
        }
        out.push_back(std::move(e));
    }
    return true;
}

} // namespace

bool readSceneFile(const std::string &text, SceneFile &out, std::string &error)
{
    OrderedJson doc;
    try
    {
        doc = OrderedJson::parse(text, nullptr, true, true); // allow comments
    }
    catch (const OrderedJson::parse_error &e)
    {
        error = std::string("not JSON: ") + e.what();
        return false;
    }
    if (!doc.is_object() || !doc.contains("nodes"))
        return error = "expected { \"nodes\": [ ... ] }", false;
    for (auto it = doc.begin(); it != doc.end(); ++it)
        if (it.key() != "nodes" && it.key() != "connections" && it.key() != "layout" && it.key() != "screen" &&
            it.key() != "screenPlan" && it.key() != "vramRecipe")
            return error = "unknown key '" + it.key() +
                           "' (a scene file has \"layout\", \"screen\", \"screenPlan\", \"vramRecipe\", \"nodes\" "
                           "and \"connections\")",
                   false;

    const Scan scan = CommentScanner(text).run();
    out = SceneFile{};
    out.header = scan.header;
    for (const char *key : {"layout", "screen", "screenPlan", "vramRecipe"}) // canonical order
        if (doc.contains(key))
            out.settings[key] = doc[key];
    out.header.insert(out.header.end(), scan.nodes.before.begin(), scan.nodes.before.end());
    if (!fillEntries(doc["nodes"], scan.nodes, "nodes", out.nodes, error))
        return false;
    out.nodesTrailer = scan.nodes.trailer;
    out.connectionsHeader = scan.connections.before;
    if (doc.contains("connections") && !fillEntries(doc["connections"], scan.connections, "connections",
                                                    out.connections, error))
        return false;
    out.connectionsTrailer = scan.connections.trailer;
    // Comments before the closing brace: kept there (as the connections' header when
    // there are no connections, which is written in the same place).
    out.connectionsHeader.insert(out.connectionsHeader.end(), scan.end.begin(), scan.end.end());
    out.trailer = scan.trailer;
    return true;
}

std::string writeSceneFile(const SceneFile &file)
{
    std::string out = "{\n";
    writeComments(out, file.header, 2);
    for (auto it = file.settings.begin(); it != file.settings.end(); ++it)
        out += "  \"" + it.key() + "\": " + compactJson(it.value()) + ",\n";
    const bool connections = !file.connections.empty();
    writeSection(out, "nodes", {}, file.nodes, file.nodesTrailer, connections);
    if (connections)
        writeSection(out, "connections", file.connectionsHeader, file.connections, file.connectionsTrailer, false);
    else
    {
        writeComments(out, file.connectionsHeader, 2);
        writeComments(out, file.connectionsTrailer, 2);
    }
    out += "}\n";
    writeComments(out, file.trailer, 0);
    return out;
}

std::string compactJson(const OrderedJson &value) { return compact(value); }

std::string canonicalSceneText(const std::string &text, std::string &error)
{
    SceneFile file;
    return readSceneFile(text, file, error) ? writeSceneFile(file) : std::string();
}
