// Tests for the Source view's tokens (editor/canvas/source_tab/json_tokens.h).

#include "editor/canvas/source_tab/json_tokens.h"
#include "tests/check.h"

namespace {

std::vector<std::string> kinds(const std::string &line)
{
    static const char *NAMES[] = {"key", "string", "number", "literal", "punct", "comment", "space"};
    std::vector<std::string> out;
    for (const JsonToken &t : jsonTokens(line))
        if (t.kind != JsonTokenKind::Space)
            out.push_back(std::string(NAMES[int(t.kind)]) + ":" + line.substr(t.begin, t.end - t.begin));
    return out;
}

} // namespace

TEST(json_tokens_cut_a_scene_line)
{
    CHECK(kinds(R"({ "name": "coin", "props": { "position": [-8, 16.5], "visible": false } },)") ==
          (std::vector<std::string>{"punct:{", "key:\"name\"", "punct::", "string:\"coin\"", "punct:,",
                                    "key:\"props\"", "punct::", "punct:{", "key:\"position\"", "punct::", "punct:[",
                                    "number:-8", "punct:,", "number:16.5", "punct:]", "punct:,", "key:\"visible\"",
                                    "punct::", "literal:false", "punct:}", "punct:}", "punct:,"}));
    CHECK(kinds(R"(  "text": "a \"quoted\" word" // why)") ==
          (std::vector<std::string>{"key:\"text\"", "punct::", "string:\"a \\\"quoted\\\" word\"", "comment:// why"}));
    CHECK(kinds("// only a comment") == std::vector<std::string>{"comment:// only a comment"});
}
