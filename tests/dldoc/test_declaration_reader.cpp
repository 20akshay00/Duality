// Tests for the declaration reader (tools/dldoc/declaration_reader.h, libclang) and the
// engine's docs: every type, property, signal, method and enum value the engine registers
// has a doc. A program of its own (build/tests/dldoc_tests.exe): it links libclang.

#include "duality/asset_pipeline/source_code/doc_extractor.h"
#include "tests/check.h"
#include "tools/dldoc/declaration_reader.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {

const char *HEADER = R"(#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"
#include "duality/render/textures/texture.h"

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
    /// Rings now, a number of times.
    void ring(int times = 1,
              bool loud = false);
    /// Every frame.
    void process() override;
    /// How many waiters there are.
    static int count();

private:
    /// Private: not part of the reference.
    void hidden();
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

const char *PAGE = R"(/// @page Things
/// All about things.

namespace things {
/// Adds them.
int add(int a,
        int b = 2);
namespace {
/// Not reachable from game code.
int secret();
}
}
)";

std::string writeTemp(const char *name, const char *text)
{
    const std::filesystem::path p = std::filesystem::temp_directory_path() / name;
    std::ofstream(p, std::ios::binary) << text;
    return p.generic_string();
}

const std::string REPO = std::filesystem::current_path().generic_string(); // tests run from the repo

const MemberDoc *member(const TypeDoc &t, const std::string &name)
{
    for (const MemberDoc &m : t.members)
        if (m.name == name)
            return &m;
    return nullptr;
}

// The engine as dldoc reads it (tools/dldoc/main.cpp): every file's registrations, the
// game-facing headers' declarations.
DocSet engineDocs(std::vector<std::string> &errors)
{
    std::vector<std::string> files = findSourceFiles("duality"), parsed;
    for (const std::string &f : files)
        if (f.find("/platform/nds/") == std::string::npos && f.find("/platform/pc/") == std::string::npos &&
            f.find("duality/asset_pipeline/") != 0 && f.find("duality/pc_tools/") != 0)
            parsed.push_back(f);
    return extractDocs(files, readDeclarations(parsed, {REPO}, errors), errors);
}

} // namespace

TEST(declaration_reader_reads_docs_of_registered_members)
{
    const std::string header = writeTemp("dldoc_test.h", HEADER), source = writeTemp("dldoc_test.cpp", SOURCE);
    std::vector<std::string> errors;
    const std::vector<DeclarationDoc> declarations = readDeclarations({header, source}, {REPO}, errors);
    for (const std::string &e : errors)
        std::printf("  %s\n", e.c_str());
    CHECK(errors.empty());
    const DocSet docs = extractDocs({header, source}, declarations, errors);
    CHECK(docs.types.size() == 1 && docs.enums.size() == 1);
    const TypeDoc &t = docs.types[0];
    CHECK(t.name == "Waiter" && t.members.size() == 7);
    CHECK(docSummary(t.text) == "A thing that waits." && docDetails(t.text) == "It waits for a number of frames.\n\nThen it rings.");
    CHECK(member(t, "frames")->text == "How long to wait, in frames.");
    CHECK(member(t, "left")->text == "The edges, in pixels." && member(t, "right")->text == "The edges, in pixels.");
    CHECK(member(t, "bell")->kind == "property" && member(t, "bell")->text == "What it rings with.");
    CHECK(member(t, "bell")->signature == "Texture *bell() const");
    CHECK(member(t, "rang")->kind == "signal" && member(t, "rang")->text == "Emitted when the wait is over.");
    CHECK(member(t, "restart")->kind == "method" && member(t, "restart")->signature == "void restart()");
    CHECK(member(t, "undocumented")->text.empty());
    // Where the class is declared (the header, not the DL_TYPE's file), for "Open script".
    CHECK(t.declaredIn == header && t.declaredLine == 9);

    const EnumDoc &e = docs.enums[0];
    CHECK(e.text == "How loud." && e.values.size() == 2);
    CHECK(e.values[0].second == "a whisper" && e.values[1].second == "as loud as it gets");
    CHECK(undocumented(docs) == std::vector<std::string>{"Waiter.undocumented"});
}

TEST(declaration_reader_finds_code_members_with_signatures)
{
    const std::string header = writeTemp("dldoc_test.h", HEADER), source = writeTemp("dldoc_test.cpp", SOURCE);
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({header, source}, readDeclarations({header, source}, {REPO}, errors), errors);
    CHECK(docs.types.size() == 1);
    // Documented and public, beyond the registrations: not hidden() (private), not bell (registered).
    const std::vector<CodeDoc> &code = docs.types[0].code;
    CHECK(code.size() == 3);
    if (code.size() == 3)
    {
        // A declaration over two lines, with its default arguments.
        CHECK(code[0].name == "ring" && code[0].qualified == "Waiter::ring");
        CHECK(code[0].signature == "void ring(int times = 1, bool loud = false)");
        CHECK(code[1].name == "process" && code[1].isVirtual && !code[1].isStatic);
        CHECK(code[2].name == "count" && code[2].isStatic && code[2].signature == "static int count()");
    }
}

TEST(declaration_reader_places_a_type_at_its_class_not_an_enum_of_the_same_name)
{
    // input::Button (an enum) is read before the GUI's Button class: the class is where it's declared.
    const char *ENUM = "#include <cstdint>\nnamespace input {\nenum class Waiter : int\n{\n    A,\n};\n}\n";
    const std::string enumHeader = writeTemp("dldoc_enum.h", ENUM), header = writeTemp("dldoc_test.h", HEADER),
                      source = writeTemp("dldoc_test.cpp", SOURCE);
    std::vector<std::string> errors;
    const std::vector<std::string> files = {enumHeader, header, source};
    const DocSet docs = extractDocs(files, readDeclarations(files, {REPO}, errors), errors);
    CHECK(docs.types.size() == 1 && docs.types[0].declaredIn == header);
}

TEST(declaration_reader_reads_a_page)
{
    const std::string page = writeTemp("dldoc_page.h", PAGE);
    std::vector<std::string> errors;
    const DocSet docs = extractDocs({page}, readDeclarations({page}, {REPO}, errors), errors);
    CHECK(errors.empty() && docs.pages.size() == 1);
    if (docs.pages.size() == 1)
    {
        const PageDoc &p = docs.pages[0];
        CHECK(p.name == "Things" && p.text == "All about things.");
        // The page block isn't the first declaration's doc; the anonymous namespace's is left out.
        CHECK(p.entries.size() == 1 && p.entries[0].qualified == "things::add" &&
              p.entries[0].signature == "int add(int a, int b = 2)" && p.entries[0].text == "Adds them.");
    }
}

TEST(every_registered_engine_member_has_a_doc)
{
    std::vector<std::string> errors;
    const DocSet docs = engineDocs(errors);
    for (const std::string &e : errors)
        std::printf("  %s\n", e.c_str());
    CHECK(errors.empty());
    const std::vector<std::string> missing = undocumented(docs, "duality/");
    for (const std::string &m : missing)
        std::printf("  undocumented: %s\n", m.c_str());
    CHECK(missing.empty());

    // Hints leave the text, and reach docs.json.
    for (const TypeDoc &t : docs.types)
        if (t.name == "CharacterBody2D")
            for (const MemberDoc &m : t.members)
                if (m.name == "floorMaxAngle")
                {
                    CHECK(m.hints.at("range") == "0 90 1" && m.hints.at("group") == "Floor");
                    CHECK(m.text.find('@') == std::string::npos);
                }
    const std::string json = docsJson(docs);
    CHECK(json.find("\"range\": [\n") != std::string::npos);
    CHECK(json.find("\"showIf\": {\n") != std::string::npos);
}

TEST(the_engine_documents_its_core_code_api)
{
    // Code docs are opt-in (D5): a short list a newcomer needs first, and every page
    // documents something.
    std::vector<std::string> errors;
    const DocSet docs = engineDocs(errors);
    CHECK(errors.empty());
    const auto hasCode = [&](const char *type, const char *name) {
        for (const TypeDoc &t : docs.types)
            if (t.name == type)
                for (const CodeDoc &c : t.code)
                    if (c.name == name && !c.text.empty())
                        return true;
        std::printf("  no code doc: %s::%s\n", type, name);
        return false;
    };
    for (const char *name : {"onEnterTree", "ready", "process", "onExitTree", "getNode", "queueFree", "createTween"})
        CHECK(hasCode("Node", name));
    CHECK(hasCode("CharacterBody2D", "moveAndSlide"));

    // Friend functions are read: fx12's and Vector2's operators are on their pages.
    for (const PageDoc &p : docs.pages)
        if (p.name == "fx12" || p.name == "Vector2")
        {
            bool plus = false;
            for (const CodeDoc &e : p.entries)
                plus = plus || (e.name == "operator+" && !e.text.empty());
            CHECK(plus);
        }

    CHECK(!docs.pages.empty());
    for (const PageDoc &p : docs.pages)
    {
        if (p.entries.empty() || p.text.empty())
            std::printf("  empty page: %s\n", p.name.c_str());
        CHECK(!p.entries.empty() && !p.text.empty());
    }
}
