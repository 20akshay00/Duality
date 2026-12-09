// Tests for the toolbar's help (editor/widgets/toolbar_help.h): short tooltips, unique ids.

#include "editor/widgets/toolbar_help.h"
#include "tests/check.h"

#include <cstdio>
#include <set>
#include <string>

TEST(toolbar_tooltips_are_two_short_lines)
{
    for (const ToolbarHelpEntry &e : toolbarHelpEntries())
    {
        // The tooltip: the title (with " F1: more" beside it when there is more), then the first sentence.
        const size_t title = toolbarTipTitle(e).size() + (hasMoreHelp(e) ? 10 : 0);
        const std::string_view sentence = firstSentence(e.text);
        if (title > TOOLBAR_TIP_LINE_CHARS || sentence.size() > TOOLBAR_TIP_LINE_CHARS ||
            sentence.find('\n') != std::string_view::npos)
            std::printf("  %s: title %zu, first sentence %zu characters (at most %zu)\n", e.id, title,
                        sentence.size(), TOOLBAR_TIP_LINE_CHARS);
        CHECK(title <= TOOLBAR_TIP_LINE_CHARS);
        CHECK(sentence.size() <= TOOLBAR_TIP_LINE_CHARS);
        CHECK(sentence.find('\n') == std::string_view::npos);
    }
}

TEST(toolbar_help_ids_are_unique_and_found)
{
    std::set<std::string> seen;
    for (const ToolbarHelpEntry &e : toolbarHelpEntries())
    {
        CHECK(seen.insert(e.id).second);
        CHECK(findToolbarHelp(e.id) == &e);
    }
    CHECK(findToolbarHelp("no.such.control") == nullptr);
}

TEST(first_sentence_ends_at_the_first_full_stop_and_space)
{
    CHECK(firstSentence("Drag the ring. Shift: steps.") == "Drag the ring.");
    CHECK(firstSentence("One sentence only.") == "One sentence only.");
    CHECK(firstSentence("1.5 m steps") == "1.5 m steps");
}
