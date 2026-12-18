// The Story panel's ink colouring: which part of a line is a header, a choice mark, a divert,
// logic, a tag, markup or a comment.

#include "editor/panels/story/ink_tokens.h"
#include "tests/check.h"

#include <string>

namespace {

// One letter per character of the line: t text, h header, c choice, d divert, l logic, g tag,
// m markup, / comment. Also checks that the tokens cover the line in order.
std::string kinds(const std::string &line, bool &inBlock)
{
    const char letters[] = "thcdlgm/";
    std::string out;
    size_t at = 0;
    for (const InkToken &t : inkTokens(line, inBlock))
    {
        CHECK(t.begin == at && t.end > t.begin);
        out.append(t.end - t.begin, letters[int(t.kind)]);
        at = t.end;
    }
    CHECK(at == line.size());
    return out;
}

std::string kinds(const std::string &line)
{
    bool inBlock = false;
    return kinds(line, inBlock);
}

} // namespace

TEST(ink_tokens_headers_choices_and_diverts)
{
    CHECK(kinds("=== tower ===") == "hhhhhhhhhhhhh");
    CHECK(kinds("= stairs") == "hhhhhhhh");
    CHECK(kinds("* [Bow.] Hi") == "ccc" "tttt" "c" "ttt");
    CHECK(kinds("+ + (again) Go -> cellar") == std::string(11, 'c') + "tttt" + std::string(9, 'd'));
    CHECK(kinds("- -> errand") == "ccddddddddd");
    CHECK(kinds("-> END") == "dddddd");
    CHECK(kinds("Hello <> there") == "tttttt" "dd" "tttttt");
}

TEST(ink_tokens_logic_tags_markup_and_comments)
{
    CHECK(kinds("VAR trust = 0") == "lllllllllllll");
    CHECK(kinds("~ trust = trust + 2") == std::string(19, 'l'));
    CHECK(kinds("{trust > 1: Yes} no") == std::string(16, 'l') + "ttt");
    CHECK(kinds("Ah. #speaker:wizard #portrait:tired") == "tttt" + std::string(16, 'g') + std::string(15, 'g'));
    CHECK(kinds("A [color=gold]coin[/color].") == "tt" "mmmmmmmmmmmm" "tttt" "mmmmmmmm" "t");
    CHECK(kinds("Hi // later") == "ttt////////");
}

TEST(ink_tokens_carry_a_block_comment_across_lines)
{
    bool inBlock = false;
    CHECK(kinds("Hi /* one", inBlock) == "ttt//////" && inBlock);
    CHECK(kinds("two", inBlock) == "///" && inBlock);
    CHECK(kinds("*/ -> END", inBlock) == "//t" "dddddd" && !inBlock);
}
