// Tests for SceneFile (duality/asset_pipeline/scenes/scene_file.h): reading a scene file with its
// comments, and the one canonical text.

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string readText(const std::filesystem::path &path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// Every comment in a file, in order.
std::vector<std::string> allComments(const SceneFile &f)
{
    std::vector<std::string> all = f.header;
    for (const SceneFileEntry &e : f.nodes)
        all.insert(all.end(), e.comments.begin(), e.comments.end());
    all.insert(all.end(), f.nodesTrailer.begin(), f.nodesTrailer.end());
    all.insert(all.end(), f.connectionsHeader.begin(), f.connectionsHeader.end());
    for (const SceneFileEntry &e : f.connections)
        all.insert(all.end(), e.comments.begin(), e.comments.end());
    all.insert(all.end(), f.connectionsTrailer.begin(), f.connectionsTrailer.end());
    all.insert(all.end(), f.trailer.begin(), f.trailer.end());
    return all;
}

} // namespace

TEST(scene_file_writes_one_canonical_layout)
{
    const std::string text = R"({ // the header
  "nodes": [ {"type":"Node2D","name":"root", "props":{"position":[128,96]}},

    // a sprite
    // over two lines
    {"name": "s", "parent": ".", "type": "Sprite2D", "props": {"texture": "arrow", "zIndex": 2, /* inside */ "scale": [1.5, 1.5]}}
  ],
  "connections": [ {"to": ".", "from": "s", "method": "hit", "signal": "touched"} ]
})";
    std::string error;
    const std::string out = canonicalSceneText(text, error);
    CHECK(error.empty());
    const std::string expected = R"({
  // the header
  "nodes": [
    { "name": "root", "type": "Node2D", "props": { "position": [128, 96] } },

    // a sprite
    // over two lines
    // inside
    { "name": "s", "type": "Sprite2D", "parent": ".",
      "props": { "texture": "arrow", "zIndex": 2, "scale": [1.5, 1.5] } }
  ],
  "connections": [
    { "from": "s", "signal": "touched", "to": ".", "method": "hit" }
  ]
}
)";
    CHECK(out == expected);
    if (out != expected)
        test::fail(__FILE__, __LINE__, "got:\n" + out);
}

TEST(scene_file_wraps_long_nodes_before_props_and_between_entries)
{
    SceneFile f;
    SceneFileEntry e;
    e.value = OrderedJson::parse(R"({ "name": "subtitle", "type": "Label", "parent": "logo",
        "props": { "text": "a duality example with a long text", "position": [0, 24], "align": "Center",
                   "font": "ark10", "color": "#a0c8ff", "outlineColor": "#102030", "visible": true } })");
    f.nodes.push_back(e);
    const std::string out = writeSceneFile(f);
    const std::string expected = R"({
  "nodes": [
    { "name": "subtitle", "type": "Label", "parent": "logo",
      "props": { "text": "a duality example with a long text", "position": [0, 24], "align": "Center", "font": "ark10",
                 "color": "#a0c8ff", "outlineColor": "#102030", "visible": true } }
  ]
}
)";
    CHECK(out == expected);
    if (out != expected)
        test::fail(__FILE__, __LINE__, "got:\n" + out);
    size_t start = 0;
    while (start < out.size())
    {
        size_t end = out.find('\n', start);
        CHECK(end - start <= size_t(LINE_WIDTH));
        start = end + 1;
    }
}

TEST(scene_file_keeps_every_example_scene_data_and_comments)
{
    int files = 0;
    for (const auto &game : std::filesystem::directory_iterator("examples"))
    {
        const std::filesystem::path scenes = game.path() / "scenes";
        if (!std::filesystem::is_directory(scenes))
            continue;
        for (const auto &entry : std::filesystem::directory_iterator(scenes))
        {
            const std::string text = readText(entry.path());
            SceneFile original;
            std::string error;
            CHECK(readSceneFile(text, original, error));
            const std::string once = writeSceneFile(original);
            SceneFile reread;
            CHECK(readSceneFile(once, reread, error));
            const std::string twice = writeSceneFile(reread);
            const std::string name = entry.path().string();
            if (once != twice)
                test::fail(__FILE__, __LINE__, name + ": writing again changes the text");
            if (OrderedJson::parse(text, nullptr, false, true) != OrderedJson::parse(once, nullptr, false, true))
                test::fail(__FILE__, __LINE__, name + ": the data changed");
            if (allComments(original) != allComments(reread))
                test::fail(__FILE__, __LINE__, name + ": comments lost or reordered");
            files++;
        }
    }
    CHECK(files >= 10);
}

TEST(scene_file_rejects_what_isnt_a_scene_file)
{
    SceneFile f;
    std::string error;
    CHECK(!readSceneFile("{ \"nodes\": [ 1 ] }", f, error) && error.find("must be an object") != std::string::npos);
    CHECK(!readSceneFile("{ \"things\": [] }", f, error));
    CHECK(!readSceneFile("{ \"nodes\": [ ", f, error) && error.find("not JSON") != std::string::npos);
}

TEST(scene_file_keeps_layout_and_screen_first)
{
    std::string error;
    const std::string out = canonicalSceneText(
        R"({ "nodes": [ {"name": "Inventory", "type": "Node2D"} ], "screen": "Bottom", "layout": "Single" })", error);
    CHECK(error.empty());
    const std::string expected = R"({
  "layout": "Single",
  "screen": "Bottom",
  "nodes": [
    { "name": "Inventory", "type": "Node2D" }
  ]
}
)";
    CHECK(out == expected);
    if (out != expected)
        test::fail(__FILE__, __LINE__, "got:\n" + out);
}
