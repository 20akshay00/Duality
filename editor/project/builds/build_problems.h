// BuildProblems: the errors and warnings in a build's output, for the Problems panel
// (docs/editor-plan.md, section 5.14). Each line the compiler or a converter writes in
// one of these shapes is a problem:
//
//   source/walker.h:12:5: error: 'speed' was not declared in this scope     (GCC)
//   source/walker.h:12: warning: ...                                        (dlscript)
//   scenes/world.scene.json: error: Level/Coin: needs a "name"              (dlscene)
//   input.json: error: jump: unknown button "Z" ...                         (converters)
//   dlscene: error: --sound-target must be ds or pc                         (a tool, no file)
//   ERROR: 'dialogue/intro.ink' line 5: Divert target not found: '-> nope'  (inklecate)
//
// "note:" lines, "In file included from" and make's own "*** Error" are left out; the same
// problem written twice (a header compiled in several files) is kept once.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include <optional>
#include <string>
#include <vector>

struct BuildProblem
{
    bool error = true;   // else a warning
    std::string file;    // as written ("source/walker.h", "../../duality/core/math/fx.h"); "" for none
    int line = 0;        // 1-based; 0 for none
    int column = 0;
    std::string message; // after "error: "
};

// The problem a line of output reports, if it reports one.
std::optional<BuildProblem> parseBuildProblem(const std::string &line);

// Every problem in a build's output (lines separated by '\n'), each once, in order.
std::vector<BuildProblem> parseBuildProblems(const std::string &output);

// A problem's file as a whole path (UTF-8, '/' separators): relative ones are from the
// game's folder, where the build runs. "" if the problem has no file.
std::string buildProblemPath(const std::string &projectFolder, const BuildProblem &problem);
