// inkTokens: one line of an ink story cut into the pieces the Story panel colours: knot and stitch
// headers, choice and gather marks, diverts, logic, tags, RichTextLabel markup, comments. A block
// comment (/* ... */) can span lines, so the caller carries `inBlockComment` from one line to the
// next. Colouring only: it doesn't check the story (inklecate does). Plain C++, tested in
// tests/editor/canvas/.

#pragma once

#include <string>
#include <vector>

enum class InkTokenKind
{
    Text,
    Header,  // === knot ===, = stitch
    Choice,  // the * + - marks at a line's start, a (label), a choice's [ ]
    Divert,  // -> target, <- thread, ->->, <> glue
    Logic,   // { ... }, a ~ line, VAR / CONST / LIST / INCLUDE / EXTERNAL lines
    Tag,     // from # to the next # or the line's end
    Markup,  // [color=gold] and the other RichTextLabel tags, outside choice lines
    Comment, // // to the end, /* ... */
};

struct InkToken
{
    InkTokenKind kind;
    size_t begin, end; // a range of the line
};

std::vector<InkToken> inkTokens(const std::string &line, bool &inBlockComment);
