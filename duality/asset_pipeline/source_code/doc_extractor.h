// The doc extractor: reference documentation read from `///` comments and written as
// docs.json beside registry.json (for the editor's tooltips, the add-node dialog, the
// built-in docs). PC only. docs/editor-plan.md, section 4.4; the scripting reference:
// docs/learning/phase-log.md, step 3j.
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
//     /// @flags meshLayers    bits named by the project's mesh layers
//     /// @group Floor         shown under a folding heading
//     /// @multiline           a text box of several lines
//     /// @screenLayer         a layer's name in the screen plan: a list of the plan's layers
//     /// @animation           an animation's name: a list of the AnimationPlayer's model's animations
//     /// @bone                a bone's name: a list of the parent Skeleton3D's bones
//     /// @showIf shape Capsule shown only while `shape` is one of the values given
//
// What is documented:
// - Registered members: each DL_TYPE(...) list (DL_FIELD, DL_ANGLE, DL_ACCESSOR's getter,
//   DL_SIGNAL, DL_METHOD) and each DL_ENUM, found by a text search here, so a property
//   whose name differs from its getter (DL_ACCESSOR(polygon, polygonPoints, ...)) is
//   documented on the getter. Every one should have a doc (undocumented() lists gaps).
// - Code members: a registered type's other public declarations that have a `///` block
//   (`getNode`, `queueFree`): the `///` is the opt-in, `//` stays internal.
// - Pages: a header whose first `///` block holds `@page Name` is a reference page of its
//   own; every documented public declaration in it belongs to the page (`input::pressed`).
//
//     /// @page Input
//     /// Buttons, the stylus and actions, read once a frame.
//
//     namespace input {
//     /// Whether the action's button went down this frame.
//     bool pressed(const char *action);
//     }
//
// The declarations themselves (what is public, signatures, which `///` belongs to what)
// come from a C++ parser: tools/dldoc's reader (libclang) fills DeclarationDocs. This file
// stays free of it, so the converter and the test program don't link LLVM.

#pragma once

#include <map>
#include <string>
#include <vector>

// A declaration as the reader found it: every class and enum definition (documented or
// not: a type's file and line), and every other declaration that has a `///` doc.
struct DeclarationDoc
{
    std::string kind;      // "class", "enum", "value" (an enum's), "function", "variable", "alias"
    std::string scope;     // the class or enum it is directly in ("" in a namespace or at file level)
    std::string name;      // "getNode"
    std::string qualified; // "Node::getNode", "input::pressed"
    std::string signature; // as declared, without a body: "template <class T> T *getNode(const char *path) const"
    std::string text;      // its doc (docText), "" if none
    std::string file;      // the path as the reader was given it
    int line = 0;          // from 1
    bool isPublic = true;  // reachable from game code: public out to its namespace
    bool isVirtual = false;
    bool isStatic = false;
};

struct MemberDoc
{
    std::string name;       // as registered (the property's name in scene files)
    std::string kind;       // "property", "signal" or "method"
    std::string identifier; // the C++ name its doc is written on (the getter, for an accessor)
    std::string text;       // the whole doc, "" if it has none (without its @ hints)
    std::map<std::string, std::string> hints; // tag -> its arguments ("range" -> "0 90 1")
    std::string signature;  // its declaration ("" if the reader didn't find it)
    std::string setter;     // an accessor's setter, which game code calls ("setTexture"); "" otherwise
};

// A documented public declaration that isn't a registration: a type's code member or a
// page's entry.
struct CodeDoc
{
    std::string name;      // "getNode"
    std::string qualified; // "Node::getNode"
    std::string kind;      // as DeclarationDoc::kind
    std::string signature;
    std::string text;
    bool isVirtual = false;
    bool isStatic = false;
    std::vector<std::pair<std::string, std::string>> values; // an enum's: name, doc ("" if none)
};

struct TypeDoc
{
    std::string name;
    std::string registeredIn; // the file with its DL_TYPE
    std::string text;         // the class's doc
    std::vector<MemberDoc> members; // in registration order
    std::string declaredIn;   // the file with its class declaration ("" if not found)
    int declaredLine = 0;     // that declaration's line, from 1 (the editor's "Open script")
    std::vector<CodeDoc> code; // its other documented public members, in declaration order
};

struct EnumDoc
{
    std::string name;
    std::string registeredIn;
    std::string text;
    std::vector<std::pair<std::string, std::string>> values; // name, doc
};

struct PageDoc
{
    std::string name; // from `@page Name`
    std::string text; // the rest of that block
    std::string file;
    std::vector<CodeDoc> entries; // in declaration order
};

struct DocSet
{
    std::vector<TypeDoc> types;
    std::vector<EnumDoc> enums;
    std::vector<PageDoc> pages;
};

// Reads the DL_TYPE and DL_ENUM lists and the `@page` blocks of `files` (headers and
// sources alike; any order) and joins them with the reader's declarations. A file that
// can't be read, or a bad hint, is reported in `errors`.
DocSet extractDocs(const std::vector<std::string> &files, const std::vector<DeclarationDoc> &declarations,
                   std::vector<std::string> &errors);
// A doc comment as written ("/// line\n/// line" or "///< text") as doc text: the markers
// gone, lines joined into paragraphs (a blank `///` line separates them), @ lines kept
// after the text, one per line.
std::string docText(const std::string &comment);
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

// docs.json:
//   { "types": [ { "name", "summary", "details", "file", "line",
//                  "members": [ { "name", "kind", "summary", "details", "signature", "hints" } ],
//                  "code": [ CODE ] } ],
//     "enums": [ { "name", "summary", "details", "values": [ { "name", "summary", "details" } ] } ],
//     "pages": [ { "name", "summary", "details", "file", "entries": [ CODE ] } ] }
// CODE: { "name", "qualified", "kind", "signature", "summary", "details", "virtual", "static" }
// ("file" and "line": where the class is declared, as the path was given; left out if
// unknown. "signature", "hints", "virtual" and "static" are left out when empty or false.)
std::string docsJson(const DocSet &docs);
