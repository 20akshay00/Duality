// jsonTokens: one line of a scene file (JSON with // comments) cut into the pieces the
// Source view colours: keys, strings, numbers, true / false / null, punctuation,
// comments. Scene files keep every string on one line (scene_file.h), so a line can be
// cut on its own. Plain C++, tested in tests/editor/canvas/.

#pragma once

#include <string>
#include <vector>

enum class JsonTokenKind
{
    Key,         // a string followed by ':'
    String,
    Number,
    Literal,     // true, false, null
    Punctuation, // { } [ ] : ,
    Comment,     // from // to the end of the line
    Space,       // spaces and anything else
};

struct JsonToken
{
    JsonTokenKind kind;
    size_t begin, end; // a range of the line
};

std::vector<JsonToken> jsonTokens(const std::string &line);
