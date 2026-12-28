// ProblemsPanel: the errors and warnings of the last builds (docs/editor-plan.md, section
// 5.14), a tab beside Output. Builds report here, each replacing its own list when it
// ends: Play's build, the game's types update (the `build registry` after a source
// file is saved), and the Story panel's compile (inklecate's errors). A click on a problem opens its file at its line: a scene in its tab,
// with the node it names selected, anything else in the code editor. The tab's title counts them ("Problems (3)").
//
// The lines come from editor/project/builds/build_problems.h.

#pragma once

#include "editor/project/builds/build_problems.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

class ProblemsPanel
{
public:
    static constexpr const char *WINDOW_ID = "###Problems";

    // The problems a build (`source`: "Play", "Types") found, replacing its earlier ones.
    void set(const std::string &source, std::vector<BuildProblem> problems);
    void clearAll() { sources_.clear(); }
    int errorCount() const;
    int count() const;

    // Draws the panel; the problem clicked, if one was.
    std::optional<BuildProblem> draw();

private:
    std::vector<std::pair<std::string, std::vector<BuildProblem>>> sources_;
};
