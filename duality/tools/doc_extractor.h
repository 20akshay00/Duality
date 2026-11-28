// The doc extractor: reference documentation for registered types, read from `///`
// comments in the headers and written as docs.json beside registry.json (for the
// editor's tooltips, the add-node dialog, the built-in docs). PC only.
// docs/editor-plan.md, section 4.4.
//
// The convention: a `///` block directly above a declaration documents it.
//
//     /// A sprite: one frame of a texture, drawn on one or both screens.
//     ///
//     /// The texture is uploaded to VRAM while the sprite is in the tree ...
//     class Sprite2D : public Node2D
//     {
//         /// Which of the texture's frames is shown (0 = the first; out of range: 0).
//         int frame = 0;
//         /// The image drawn: a texture by name, a sprite-sized one.
//         Texture *texture() const;  // the getter of DL_ACCESSOR(texture, texture, setTexture)
//     };
//
// The first sentence is the summary (tooltips, lists); the rest are the details
// (units, range, what it interacts with). A trailing `///<` documents the declaration on
// its line (handy for enum values). Ordinary `//` comments, the pedagogical ones, are
// ignored. Several fields declared together (`int left = 0, right = 0;`) share one block.
//
// Hints for the editor's inspector, one per line in a member's block (never in the
// ROM, as registry metadata would be):
//     /// @range 0 90 [5]      a slider from 0 to 90 (step 5)
//     /// @flags layers        bits named by the project's collision layers
//     /// @group Floor         shown under a folding heading
//     /// @multiline           a text box of several lines
//     /// @screenLayer         a layer's name in the screen plan: a list of the plan's layers
//     /// @showIf shape Capsule shown only while `shape` is one of the values given
//
// Which declarations count comes from the registrations themselves: the extractor
// reads each DL_TYPE(...) list (DL_FIELD, DL_ANGLE, DL_ACCESSOR's getter, DL_SIGNAL,
// DL_METHOD) and each DL_ENUM, so a property whose name differs from its getter
// (DL_ACCESSOR(polygon, polygonPoints, ...)) is documented on the getter.

#pragma once

#include <map>
#include <string>
#include <vector>

struct MemberDoc
{
    std::string name;       // as registered (the property's name in scene files)
    std::string kind;       // "property", "signal" or "method"
    std::string identifier; // the C++ name its doc is written on (the getter, for an accessor)
    std::string text;       // the whole doc, "" if it has none (without its @ hints)
    std::map<std::string, std::string> hints; // tag -> its arguments ("range" -> "0 90 1")
};

struct TypeDoc
{
    std::string name;
    std::string registeredIn; // the file with its DL_TYPE
    std::string text;         // the class's doc
    std::vector<MemberDoc> members; // in registration order
    std::string declaredIn;   // the file with its class declaration ("" if not found)
    int declaredLine = 0;     // that declaration's line, from 1 (the editor's "Open script")
};

struct EnumDoc
{
    std::string name;
    std::string registeredIn;
    std::string text;
    std::vector<std::pair<std::string, std::string>> values; // name, doc
};

struct DocSet
{
    std::vector<TypeDoc> types;
    std::vector<EnumDoc> enums;
};

// Reads the files (docs and DL_TYPE lists from headers and sources alike; any order). A
// file that can't be read is reported in `errors` and skipped.
DocSet extractDocs(const std::vector<std::string> &files, std::vector<std::string> &errors);
// One "@tag args" line into `hints`; false with a message if it isn't a known, well-formed hint.
bool parseHint(const std::string &line, std::map<std::string, std::string> &hints, std::string &problem);
// Every .h and .cpp under `root`, recursively, sorted.
std::vector<std::string> findSourceFiles(const std::string &root);

// The first sentence (up to ". " or the end of the first paragraph), and the rest.
std::string docSummary(const std::string &text);
std::string docDetails(const std::string &text);

// What has no doc, as "Type", "Type.member" and "Enum.value", for types and enums
// registered in a file whose path starts with `pathPrefix` ("" for all).
std::vector<std::string> undocumented(const DocSet &docs, const std::string &pathPrefix = "");

// docs.json: { "types": [ { "name", "summary", "details", "file", "line", "members": [ { "name",
// "kind", "summary", "details" } ] } ], "enums": [ { "name", "summary", "details", "values": [...] } ] }
// ("file" and "line": where the class is declared, as the path was given; left out if unknown.)
std::string docsJson(const DocSet &docs);
