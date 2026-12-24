// Tests for the Problems panel's parser (editor/project/builds/build_problems.h): the shapes the
// compiler and the converters write, what is left out, duplicates, paths.

#include "editor/project/builds/build_problems.h"
#include "tests/check.h"

TEST(build_problems_read_gcc_lines)
{
    const auto p = parseBuildProblem("source/walker.h:12:5: error: 'speed' was not declared in this scope");
    CHECK(p && p->error && p->file == "source/walker.h" && p->line == 12 && p->column == 5);
    CHECK(p && p->message == "'speed' was not declared in this scope");

    const auto w = parseBuildProblem("  ../../duality/core/math/fx.h:40: warning: unused");
    CHECK(w && !w->error && w->file == "../../duality/core/math/fx.h" && w->line == 40 && w->column == 0);

    const auto f = parseBuildProblem("C:/game/source/hud.h:3:1: fatal error: missing.h: No such file or directory");
    CHECK(f && f->error && f->file == "C:/game/source/hud.h" && f->line == 3);
    CHECK(f && f->message == "missing.h: No such file or directory");

    // A header named through the generated script file reads as its own path.
    const auto g = parseBuildProblem("build/gen/source/../../../source/coin.h:46:9: error: 'spinSpeed' was not declared");
    CHECK(g && g->file == "source/coin.h" && g->line == 46);
}

TEST(build_problems_read_converter_lines)
{
    const auto s = parseBuildProblem("scenes/world.scene.json: error: Level/Coin: needs a \"name\"");
    CHECK(s && s->file == "scenes/world.scene.json" && s->line == 0 && s->message == "Level/Coin: needs a \"name\"");
    const auto t = parseBuildProblem("dlscene: error: --sound-target must be ds or pc");
    CHECK(t && t->file.empty() && t->message == "dlscene: --sound-target must be ds or pc");
}

TEST(build_problems_leave_out_notes_and_make)
{
    CHECK(!parseBuildProblem("source/walker.h:12:5: note: declared here"));
    CHECK(!parseBuildProblem("make: *** [duality.mk:310: build/game/walker.o] Error 1"));
    CHECK(!parseBuildProblem("In file included from source/world.h:3: error: x"));
    CHECK(!parseBuildProblem("  CXX     source/walker.h.cpp"));
}

TEST(build_problems_are_kept_once_and_get_whole_paths)
{
    const std::string out = "a.h:1:1: error: x\r\nb.cpp:2:1: warning: y\na.h:1:1: error: x\n";
    const std::vector<BuildProblem> all = parseBuildProblems(out);
    CHECK(all.size() == 2 && all[0].file == "a.h" && all[1].file == "b.cpp");
    CHECK(buildProblemPath("C:/games/platformer", all[0]) == "C:/games/platformer/a.h");
    BuildProblem engine;
    engine.file = "../../duality/core/math/fx.h";
    CHECK(buildProblemPath("C:/dsbrew/duality/examples/platformer", engine) == "C:/dsbrew/duality/duality/core/math/fx.h");
    CHECK(buildProblemPath("C:/x", BuildProblem{}).empty());
}

TEST(build_problems_read_inklecate)
{
    const auto e = parseBuildProblem("ERROR: 'dialogue/intro.ink' line 5: Divert target not found: '-> nope'");
    CHECK(e && e->error && e->file == "dialogue/intro.ink" && e->line == 5 &&
          e->message == "Divert target not found: '-> nope'");
    const auto w = parseBuildProblem("WARNING: 'dialogue/parts/shop.ink' line 9: Apparent loose end exists");
    CHECK(w && !w->error && w->file == "dialogue/parts/shop.ink" && w->line == 9 &&
          w->message == "Apparent loose end exists");
    CHECK(!parseBuildProblem("ERROR: something without a place"));
}

TEST(scene_problems_name_their_node)
{
    SceneFile file;
    std::string error;
    CHECK(readSceneFile(R"({ "nodes": [ { "name": "World", "type": "Node2D" },
        { "name": "Level", "instance": "level1", "parent": "." },
        { "name": "Hud", "type": "CanvasLayer", "parent": "." },
        { "name": "Hint", "type": "Label", "parent": "Hud" } ],
      "connections": [ { "from": "Hud/Hint", "signal": "shown", "to": ".", "method": "onShown" } ] })",
                        file, error));
    const auto at = [&](const std::string &message) {
        BuildProblem p;
        p.message = message;
        const ProblemNode n = problemNode(p, file);
        return std::to_string(n.node) + ":" + n.inner;
    };
    CHECK(at("Hud/Hint: unknown type 'Lable'") == "3:");
    CHECK(at("Hud/Hint.position: must be [x, y]") == "3:");
    CHECK(at("World: needs a \"type\"") == "0:");
    CHECK(at("World.ground: path 'Gone' doesn't lead to a node") == "0:");
    CHECK(at("Level/Objects/Coin.speed: must be a number") == "1:Objects/Coin");
    CHECK(at("nodes[2]: needs a \"name\"") == "2:" && at("nodes[9]: needs a \"name\"") == "-1:");
    CHECK(at("connections[0]: no signal 'shown'") == "3:" && at("connections[4]: x") == "-1:");
    CHECK(at("Gone/Node: x") == "-1:" && at("no place at all") == "-1:");

    BuildProblem inside;
    inside.message = "(in coin) Hud/Hint.text: x";
    CHECK(problemScene(inside) == "coin" && problemNode(inside, file).node == 3);
    inside.message = "Hud (in a box): x";
    CHECK(problemScene(inside).empty());
}
