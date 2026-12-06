// Tests for the editor's mode of the scene converter and the scene tree
// (scene_converter.h: convertSceneForEditor; game_type_table.h; SceneTree::setEditorMode):
// game types as their engine bases, problems reported instead of failing, no game code run.

#include "duality/asset_pipeline/scenes/game_type_table.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <string>

namespace {

// A type this program has: in the editor, an engine type.
class EditorHooks : public Node2D
{
    DL_NODE(EditorHooks, Node2D)

public:
    static inline int hooks = 0;
    void onEnterTree() override { hooks++; }
    void ready() override { hooks++; }
    void onExitTree() override { hooks++; }
};

bool hasProblem(const ConvertResult &r, const char *part)
{
    for (const std::string &e : r.errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

// The game's types as the editor knows them (registry.json): Boss -> Walker -> CharacterBody2D.
GameTypeTable gameTypes()
{
    GameTypeTable t;
    t.add({"Walker", "CharacterBody2D", {"speed", "target"}, {"died"}, {"onHit"}});
    t.add({"Boss", "Walker", {"rage"}, {}, {}});
    return t;
}

const char *LEVEL = R"({ "nodes": [
    { "name": "level", "type": "EditorHooks" },
    { "name": "hero", "type": "Boss", "parent": ".",
      "props": { "position": [10, 20], "speed": 3, "rage": 9, "target": "../nowhere" } }, // target: kept, unchecked
    { "name": "thing", "type": "Mystery", "parent": ".", "props": { "position": [1, 1] } },
    { "name": "logo", "type": "Sprite2D", "parent": ".", "props": { "nope": 1, "zIndex": 2 } } ],
  "connections": [
    { "from": "hero", "signal": "died", "to": "hero", "method": "onHit" },
    { "from": "hero", "signal": "exploded", "to": ".", "method": "onHit" } ] })";

} // namespace

DL_TYPE(EditorHooks);

TEST(game_type_table_reads_registry_json_and_finds_engine_bases)
{
    GameTypeTable t;
    std::string error;
    CHECK(t.read(R"json({ "types": [
        { "name": "Walker", "base": "CharacterBody2D", "properties": [ { "name": "speed", "type": "Fx12" } ],
          "signals": [], "methods": [ { "name": "onHit", "args": "()" } ] },
        { "name": "Orphan", "base": "Gone" } ] })json",
                 error));
    CHECK(t.constructibleBase("Walker") == &CharacterBody2D::TYPE);
    CHECK(t.constructibleBase("Sprite2D") == &Sprite2D::TYPE); // registered here: itself
    CHECK(t.constructibleBase("Orphan") == nullptr && t.constructibleBase("Nothing") == nullptr);
    CHECK(t.hasProperty("Walker", "speed") && !t.hasProperty("Walker", "position") && t.hasMethod("Walker", "onHit"));
    CHECK(!t.read("{ \"things\": 1 }", error) && !error.empty());
}

TEST(editor_mode_shows_game_types_as_their_bases_and_reports_problems)
{
    const GameTypeTable types = gameTypes();
    ConvertResult r = convertSceneForEditor(LEVEL, types);
    CHECK(!r.bytes.empty()); // a scene, despite its problems
    CHECK(hasProblem(r, "unknown type 'Mystery'"));
    CHECK(hasProblem(r, "Sprite2D has no property 'nope'"));
    CHECK(hasProblem(r, "no signal 'exploded'"));
    CHECK(hasProblem(r, "no method 'onHit' on '.'")); // the root is an EditorHooks, which has none
    CHECK(!hasProblem(r, "speed") && !hasProblem(r, "rage") && !hasProblem(r, "'died'"));
    CHECK(r.errors.size() == 4);

    EditorHooks::hooks = 0;
    SceneData data{"level", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.setEditorMode(true);
    tree.loadScene(data);
    Node *root = tree.root();
    const auto *hero = root->getNode<CharacterBody2D>("hero");
    CHECK(hero && hero->type().name == std::string("CharacterBody2D") && hero->position == (Vector2{10, 20}));
    const auto *thing = root->getNode<Node2D>("thing");
    CHECK(thing && thing->type().name == std::string("Node2D") && thing->position == (Vector2{}));
    const auto *logo = root->getNode<Sprite2D>("logo");
    CHECK(logo && logo->zIndex == 2);
    tree.unload();
    CHECK(EditorHooks::hooks == 0); // no onEnterTree, ready or onExitTree in the editor

    // The same scene in the game: its hooks run.
    ConvertResult game = convertScene(R"({ "nodes": [ { "name": "level", "type": "EditorHooks" } ] })");
    SceneData gameData{"game", game.bytes.data(), uint32_t(game.bytes.size())};
    SceneTree played;
    played.loadScene(gameData);
    played.unload();
    CHECK(EditorHooks::hooks == 3);
}

TEST(editor_mode_gives_no_scene_only_for_what_isnt_one)
{
    const GameTypeTable types = gameTypes();
    CHECK(convertSceneForEditor("{ \"nodes\": [ ", types).bytes.empty());
    CHECK(convertSceneForEditor("{ \"nodes\": [ { \"type\": \"Node2D\" } ] }", types).bytes.empty()); // no root
}

TEST(editor_mode_checks_sounds_but_doesnt_set_them)
{
    // The editor plays no sound and has none loaded: a Sound value is checked against the
    // game's sound names, then left out, so loading doesn't look for it (it would panic).
    const GameTypeTable types = gameTypes();
    const char *json = R"({ "nodes": [ { "name": "level", "type": "Node2D" },
        { "name": "music", "type": "AudioStreamPlayer", "parent": ".", "props": { "stream": "music/theme" } } ] })";
    ConvertResult r = convertSceneForEditor(json, types, {}, {}, {}, {"music/theme"});
    CHECK(r.ok());
    SceneData data{"level", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.setEditorMode(true);
    tree.loadScene(data);
    CHECK(tree.root()->findNode("music"));
    tree.unload();
    CHECK(hasProblem(convertSceneForEditor(json, types, {}, {}, {}, {"music/other"}), "unknown sound"));
}
