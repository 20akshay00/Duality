// Tests for the doc extractor (duality/tools/doc_extractor.h): `///` blocks on registered
// declarations, and the engine's completeness: every type, property, signal, method and
// enum value the engine registers has a doc.

#include "duality/nodes/object/registry.h"
#include "duality/tools/doc_extractor.h"
#include "tests/check.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {

const char *HEADER = R"(
// A pedagogical comment: ignored.
/// A thing that waits. It waits for a number of frames.
///
/// Then it rings.
class Waiter : public Node2D
{
    DL_NODE(Waiter, Node2D)

public:
    /// How long to wait, in frames.
    int frames = 60;
    /// The edges, in pixels.
    int left = 0, right = 10;
    int undocumented = 0;
    /// What it rings with.
    Texture *bell() const { return bell_; }
    void setBell(Texture *b);
    /// Emitted when the wait is over.
    Signal<Waiter &> rang;
    /// Starts again from the beginning.
    void restart();

private:
    Texture *bell_ = nullptr;
};

/// How loud.
enum class Loudness : uint8_t
{
    Quiet, ///< a whisper
    /// as loud as it gets
    Loud,
};
DL_ENUM(Loudness, DL_ENUM_VALUE(Loudness, Quiet), DL_ENUM_VALUE(Loudness, Loud))
)";

const char *SOURCE = R"(
DL_TYPE(Waiter,
        DL_FIELD(frames), // a comment, with a comma
        DL_FIELD(left), DL_FIELD(right), DL_FIELD(undocumented),
        DL_ACCESSOR(bell, bell, setBell),
        DL_SIGNAL(rang),
        DL_METHOD(restart));
)";

std::string writeTemp(const char *name, const char *text)
{
    const std::filesystem::path p = std::filesystem::temp_directory_path() / name;
    std::ofstream(p, std::ios::binary) << text;
    return p.generic_string();
}

const MemberDoc *member(const TypeDoc &t, const std::string &name)
{
    for (const MemberDoc &m : t.members)
        if (m.name == name)
            return &m;
    return nullptr;
}

} // namespace

TEST(doc_extractor_reads_docs_of_registered_members)
{
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({writeTemp("dl_doc_test.h", HEADER), writeTemp("dl_doc_test.cpp", SOURCE)}, errors);
    CHECK(errors.empty() && docs.types.size() == 1 && docs.enums.size() == 1);
    const TypeDoc &t = docs.types[0];
    CHECK(t.name == "Waiter" && t.members.size() == 7);
    CHECK(docSummary(t.text) == "A thing that waits." && docDetails(t.text) == "It waits for a number of frames.\n\nThen it rings.");
    CHECK(member(t, "frames")->text == "How long to wait, in frames.");
    CHECK(member(t, "left")->text == "The edges, in pixels." && member(t, "right")->text == "The edges, in pixels.");
    CHECK(member(t, "bell")->kind == "property" && member(t, "bell")->text == "What it rings with.");
    CHECK(member(t, "rang")->kind == "signal" && member(t, "rang")->text == "Emitted when the wait is over.");
    CHECK(member(t, "restart")->kind == "method" && !member(t, "restart")->text.empty());
    CHECK(member(t, "undocumented")->text.empty());
    // Where the class is declared (the header, not the DL_TYPE's file), for "Open script".
    CHECK(std::filesystem::path(t.declaredIn).filename() == "dl_doc_test.h" && t.declaredLine == 6);

    const EnumDoc &e = docs.enums[0];
    CHECK(e.text == "How loud." && e.values.size() == 2);
    CHECK(e.values[0].second == "a whisper" && e.values[1].second == "as loud as it gets");

    CHECK(undocumented(docs) == std::vector<std::string>{"Waiter.undocumented"});
    const std::string json = docsJson(docs);
    CHECK(json.find("\"summary\": \"A thing that waits.\"") != std::string::npos);
    CHECK(json.find("\"line\": 6") != std::string::npos);
}

TEST(doc_extractor_places_a_type_at_its_class_not_an_enum_of_the_same_name)
{
    // input::Button (an enum) is read before the GUI's Button class: the class is where it's declared.
    const char *ENUM = R"(
namespace input {
enum class Waiter : int
{
    A,
};
}
)";
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({writeTemp("dl_doc_enum.h", ENUM), writeTemp("dl_doc_test.h", HEADER),
                                     writeTemp("dl_doc_test.cpp", SOURCE)},
                                    errors);
    CHECK(docs.types.size() == 1 && std::filesystem::path(docs.types[0].declaredIn).filename() == "dl_doc_test.h");
}

TEST(every_registered_engine_member_has_a_doc)
{
    std::vector<std::string> errors;
    const DocSet docs = extractDocs(findSourceFiles("duality"), errors);
    CHECK(errors.empty());
    const std::vector<std::string> missing = undocumented(docs, "duality/");
    for (const std::string &m : missing)
        std::printf("  undocumented: %s\n", m.c_str());
    CHECK(missing.empty());

    // The extractor read every engine type the registry has (none missed by the parser).
    int engineTypes = 0;
    for (const TypeDoc &t : docs.types)
        engineTypes += t.registeredIn.rfind("duality/", 0) == 0;
    CHECK(engineTypes >= 20);
    for (const TypeDoc &t : docs.types)
        if (t.registeredIn.rfind("duality/", 0) == 0)
        {
            const TypeInfo *info = registry::find(t.name.c_str());
            CHECK(info);
            if (info)
                CHECK(int(t.members.size()) == info->propertyCount + info->signalCount + info->methodCount);
        }
}

TEST(doc_extractor_reads_hints_and_rejects_bad_ones)
{
    std::map<std::string, std::string> hints;
    std::string problem;
    CHECK(parseHint("@range 0 90 5", hints, problem) && hints["range"] == "0 90 5");
    CHECK(parseHint("@flags layers", hints, problem) && parseHint("@group Floor", hints, problem) &&
          parseHint("@multiline", hints, problem) && hints["group"] == "Floor" && hints.count("multiline"));
    CHECK(!parseHint("@range 9 1", hints, problem) && problem.find("MIN below MAX") != std::string::npos);
    CHECK(!parseHint("@flags colours", hints, problem));
    CHECK(!parseHint("@colour red", hints, problem) && problem.find("unknown hint @colour") != std::string::npos);
    CHECK(parseHint("@showIf shape Circle Capsule", hints, problem) && hints["showIf"] == "shape Circle Capsule");
    CHECK(!parseHint("@showIf shape", hints, problem) && problem.find("PROPERTY VALUE") != std::string::npos);

    // Hints leave the text, and reach docs.json.
    std::vector<std::string> errors;
    const DocSet docs = extractDocs(findSourceFiles("duality"), errors);
    CHECK(errors.empty());
    for (const TypeDoc &t : docs.types)
        if (t.name == "CharacterBody2D")
            for (const MemberDoc &m : t.members)
                if (m.name == "floorMaxAngle")
                {
                    CHECK(m.hints.at("range") == "0 90 1" && m.hints.at("group") == "Floor");
                    CHECK(m.text.find('@') == std::string::npos);
                }
    CHECK(docsJson(docs).find("\"range\": [\n") != std::string::npos);
    CHECK(docsJson(docs).find("\"showIf\": {\n") != std::string::npos);
}
