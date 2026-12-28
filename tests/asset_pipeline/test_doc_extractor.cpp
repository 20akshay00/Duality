// Tests for the doc extractor (duality/asset_pipeline/source_code/doc_extractor.h) without a C++ parser: the
// DL_TYPE search against the compiled registry, the join with declarations (as the reader
// would give them), pages, and doc text. The reader itself (libclang) and the engine's
// completeness are tested in tests/dldoc, a program of its own.

#include "duality/asset_pipeline/source_code/doc_extractor.h"
#include "duality/nodes/object/registry.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

namespace {

const char *SOURCE = R"(
DL_TYPE(Waiter,
        DL_FIELD(frames), // a comment, with a comma
        DL_FIELD(undocumented),
        DL_ACCESSOR(bell, bell, setBell),
        DL_SIGNAL(rang),
        DL_METHOD(restart));
DL_ENUM(Loudness, DL_ENUM_VALUE(Loudness, Quiet), DL_ENUM_VALUE(Loudness, Loud))
)";

const char *PAGE = R"(// A pedagogical comment.
/// @page Things
/// All about things.
///
/// More about them.

namespace things {
int add(int a, int b);
}
)";

std::string writeTemp(const char *name, const char *text)
{
    const std::filesystem::path p = std::filesystem::temp_directory_path() / name;
    std::ofstream(p, std::ios::binary) << text;
    return p.generic_string();
}

DeclarationDoc declaration(const char *kind, const char *scope, const char *name, const char *text,
                           const std::string &file, int line, bool isPublic = true)
{
    DeclarationDoc d;
    d.kind = kind;
    d.scope = scope;
    d.name = name;
    d.qualified = std::string(*scope ? scope : "things") + "::" + name;
    d.signature = std::string("sig ") + name;
    d.text = text;
    d.file = file;
    d.line = line;
    d.isPublic = isPublic;
    return d;
}

const MemberDoc *member(const TypeDoc &t, const std::string &name)
{
    for (const MemberDoc &m : t.members)
        if (m.name == name)
            return &m;
    return nullptr;
}

} // namespace

TEST(doc_extractor_joins_registrations_with_declarations)
{
    const std::string source = writeTemp("dl_doc_join.cpp", SOURCE);
    const std::string header = "waiter.h", other = "loudness.h";
    std::vector<DeclarationDoc> declarations = {
        // An enum of the type's name is read first: the class is still where the type is declared.
        declaration("enum", "", "Waiter", "", other, 2),
        declaration("class", "", "Waiter", "A thing that waits. It waits.\n\nThen it rings.", header, 6),
        declaration("variable", "Waiter", "frames", "How long to wait, in frames.\n@range 0 600", header, 10),
        declaration("function", "Waiter", "bell", "What it rings with.", header, 12),
        declaration("variable", "Waiter", "rang", "Emitted when the wait is over.", header, 14),
        declaration("function", "Waiter", "restart", "Starts again.", header, 16),
        declaration("function", "Waiter", "ring", "Rings now.\n@group Bells", header, 18),
        declaration("function", "Waiter", "hidden", "Private: not a code member.", header, 20, false),
        declaration("enum", "", "Loudness", "How loud.", other, 4),
        declaration("value", "Loudness", "Quiet", "a whisper", other, 6),
        declaration("value", "Loudness", "Loud", "as loud as it gets", other, 7),
    };
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({source}, declarations, errors);
    CHECK(errors.empty() && docs.types.size() == 1 && docs.enums.size() == 1 && docs.pages.empty());
    const TypeDoc &t = docs.types[0];
    CHECK(t.name == "Waiter" && t.members.size() == 5);
    CHECK(docSummary(t.text) == "A thing that waits." && docDetails(t.text) == "It waits.\n\nThen it rings.");
    CHECK(t.declaredIn == header && t.declaredLine == 6);
    CHECK(member(t, "frames")->text == "How long to wait, in frames." && member(t, "frames")->hints.at("range") == "0 600");
    CHECK(member(t, "frames")->signature == "sig frames");
    CHECK(member(t, "bell")->kind == "property" && member(t, "bell")->text == "What it rings with.");
    CHECK(member(t, "rang")->kind == "signal" && member(t, "restart")->kind == "method");
    CHECK(member(t, "undocumented")->text.empty() && member(t, "undocumented")->signature.empty());

    // Code members: documented, public, not registered; their @ lines are left out.
    CHECK(t.code.size() == 1 && t.code[0].name == "ring" && t.code[0].text == "Rings now.");

    const EnumDoc &e = docs.enums[0];
    CHECK(e.text == "How loud." && e.values.size() == 2);
    CHECK(e.values[0].second == "a whisper" && e.values[1].second == "as loud as it gets");
    CHECK(undocumented(docs) == std::vector<std::string>{"Waiter.undocumented"});

    const std::string json = docsJson(docs);
    CHECK(json.find("\"summary\": \"A thing that waits.\"") != std::string::npos);
    CHECK(json.find("\"signature\": \"sig frames\"") != std::string::npos);
    CHECK(json.find("\"code\": [") != std::string::npos && json.find("\"qualified\": \"Waiter::ring\"") != std::string::npos);
    // An accessor's property names its setter, which never becomes a code member.
    CHECK(member(t, "bell")->setter == "setBell" && member(t, "frames")->setter.empty());
    CHECK(json.find("\"setter\": \"setBell\"") != std::string::npos);
}

TEST(doc_text_keeps_examples_and_abbreviations)
{
    // Lines indented four spaces past the usual one keep their breaks and indentation.
    const std::string text = docText("/// Use it so:\n///\n///     if (a)\n///         b();\n/// Then more.");
    CHECK(text == "Use it so:\n\n    if (a)\n        b();\n\nThen more.");
    CHECK(docSummary(text) == "Use it so:" && docDetails(text) == "    if (a)\n        b();\n\nThen more.");
    // A doc that starts with an example keeps the first line's indentation in its details.
    CHECK(docDetails("Summary.\n\n    code();") == "    code();");
    // An abbreviation's dot doesn't end the summary.
    CHECK(docSummary("The year, e.g. 2026. More.") == "The year, e.g. 2026.");
}

TEST(doc_extractor_makes_a_page_of_a_header_with_an_at_page_block)
{
    const std::string page = writeTemp("dl_doc_page.h", PAGE), source = writeTemp("dl_doc_join.cpp", SOURCE);
    const std::vector<DeclarationDoc> declarations = {
        declaration("function", "", "add", "Adds them.", page, 8),
        declaration("function", "", "secret", "In an anonymous namespace.", page, 9, false),
        declaration("function", "", "plain", "", page, 10),                       // no doc: not an entry
        declaration("function", "Waiter", "ring", "A registered type's.", page, 11), // on Waiter's page
        declaration("function", "", "elsewhere", "Another file's.", "other.h", 3),
    };
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({page, source}, declarations, errors);
    CHECK(errors.empty() && docs.pages.size() == 1);
    const PageDoc &p = docs.pages[0];
    CHECK(p.name == "Things" && p.file == page);
    CHECK(docSummary(p.text) == "All about things." && docDetails(p.text) == "More about them.");
    CHECK(p.entries.size() == 1 && p.entries[0].name == "add" && p.entries[0].qualified == "things::add");
    CHECK(docsJson(docs).find("\"pages\": [") != std::string::npos);
}

TEST(doc_extractor_lists_enum_values_names_templates_by_alias_and_keeps_helper_structs)
{
    const std::string page = writeTemp("dl_doc_page.h", PAGE), source = writeTemp("dl_doc_join.cpp", SOURCE);
    const auto qualified = [](DeclarationDoc d, const char *q, const char *signature = nullptr) {
        d.qualified = q;
        if (signature)
            d.signature = signature;
        return d;
    };
    const std::vector<DeclarationDoc> declarations = {
        // On the page: an enum (one value undocumented) and a class template with its alias.
        qualified(declaration("enum", "", "Mood", "How it feels.", page, 8), "things::Mood"),
        qualified(declaration("value", "Mood", "Calm", "at rest", page, 9), "things::Mood::Calm"),
        qualified(declaration("value", "Mood", "Busy", "", page, 10), "things::Mood::Busy"),
        qualified(declaration("function", "Box", "Box<N>", "Makes one.", page, 12), "Box::Box<N>", "Box<N>(int v)"),
        qualified(declaration("function", "", "operator+", "The sum.", page, 13), "operator+",
                  "Box<N> operator+(Box<N> a, Box<N> b)"),
        qualified(declaration("alias", "", "box8", "The box games use.", page, 14), "box8", "using box8 = Box<8>"),
        // In the registered type's header: a result struct, its field, the class's own doc.
        declaration("class", "", "Waiter", "A thing that waits.", "waiter.h", 2),
        qualified(declaration("class", "", "WaitResult", "What a wait gave.", "waiter.h", 4), "WaitResult"),
        qualified(declaration("variable", "WaitResult", "frames", "How long it took.", "waiter.h", 5),
                  "WaitResult::frames"),
    };
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({page, source}, declarations, errors);
    CHECK(errors.empty() && docs.pages.size() == 1 && docs.types.size() == 1);
    const std::vector<CodeDoc> &entries = docs.pages[0].entries;
    CHECK(entries.size() == 4);
    if (entries.size() == 4)
    {
        CHECK(entries[0].values.size() == 2 && entries[0].values[0].first == "Calm" &&
              entries[0].values[0].second == "at rest" && entries[0].values[1].first == "Busy");
        CHECK(entries[1].name == "box8" && entries[1].qualified == "box8::box8" && entries[1].signature == "box8(int v)");
        CHECK(entries[2].signature == "box8 operator+(box8 a, box8 b)");
        CHECK(entries[3].signature == "using box8 = Box<8>"); // the alias itself as written
    }
    const std::vector<CodeDoc> &code = docs.types[0].code;
    CHECK(code.size() == 2 && code[0].qualified == "WaitResult" && code[1].qualified == "WaitResult::frames");
    CHECK(docsJson(docs).find("\"values\": [") != std::string::npos);
}

TEST(doc_text_strips_comment_markers_and_keeps_paragraphs_and_hints)
{
    CHECK(docText("/// One line.") == "One line.");
    CHECK(docText("///< A trailing doc.") == "A trailing doc.");
    CHECK(docText("    /// First line\n    /// goes on.\n    ///\n    /// Second.") == "First line goes on.\n\nSecond.");
    CHECK(docText("/// Text.\n/// @range 0 9\n/// more") == "Text. more\n@range 0 9");
    CHECK(docText("/** A block\n * comment. */") == "A block comment.");
}

TEST(doc_extractor_finds_every_registration_the_engine_has)
{
    // The DL_TYPE text search reads every engine type the compiled registry has, with as many
    // members (the docs themselves need the reader: tests/dldoc).
    std::vector<std::string> errors;
    const DocSet docs = extractDocs(findSourceFiles("duality"), {}, errors);
    CHECK(errors.empty());
    int engineTypes = 0;
    for (const TypeDoc &t : docs.types)
        if (t.registeredIn.rfind("duality/", 0) == 0)
        {
            engineTypes++;
            const TypeInfo *info = registry::find(t.name.c_str());
            CHECK(info);
            if (info)
                CHECK(int(t.members.size()) == info->propertyCount + info->signalCount + info->methodCount);
        }
    CHECK(engineTypes >= 20);
}

TEST(doc_extractor_reads_hints_and_rejects_bad_ones)
{
    std::map<std::string, std::string> hints;
    std::string problem;
    CHECK(parseHint("@range 0 90 5", hints, problem) && hints["range"] == "0 90 5");
    CHECK(parseHint("@flags meshLayers", hints, problem) && hints["flags"] == "meshLayers");
    CHECK(parseHint("@flags layers", hints, problem) && parseHint("@group Floor", hints, problem) &&
          parseHint("@multiline", hints, problem) && hints["group"] == "Floor" && hints.count("multiline"));
    CHECK(parseHint("@animation", hints, problem) && parseHint("@bone", hints, problem) && hints.count("bone"));
    CHECK(!parseHint("@bone Hand", hints, problem));
    CHECK(!parseHint("@range 9 1", hints, problem) && problem.find("MIN below MAX") != std::string::npos);
    CHECK(!parseHint("@flags colours", hints, problem));
    CHECK(!parseHint("@colour red", hints, problem) && problem.find("unknown hint @colour") != std::string::npos);
    CHECK(parseHint("@showIf shape Circle Capsule", hints, problem) && hints["showIf"] == "shape Circle Capsule");
    CHECK(!parseHint("@showIf shape", hints, problem) && problem.find("PROPERTY VALUE") != std::string::npos);
}
