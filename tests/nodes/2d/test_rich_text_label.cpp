// Tests for dialogue text (docs/dialogue-plan.md, D2): the markup baker
// (asset_pipeline/fonts/markup_baker), line layout (render/text/text_lines), rich text drawing
// (render/text/label_text) and RichTextLabel's reveal. The font is test_label.cpp's "test_outline".

#include "duality/asset_pipeline/fonts/markup_baker.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/text/font.h"
#include "duality/render/text/label_text.h"
#include "duality/render/text/markup_codes.h"
#include "duality/render/text/text_lines.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

const Font &font() { return *Font::find("test_outline"); }
int advance(char c) { return font().glyph(c).advance; }

std::string baked(const std::string &source)
{
    std::string out, error;
    if (!bakeMarkup(source, out, error))
        test::fail(__FILE__, __LINE__, "unexpected: " + error);
    return out;
}

std::string bakeError(const std::string &source)
{
    std::string out, error;
    bakeMarkup(source, out, error);
    return error;
}

struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene() { tree.setRoot(root); }
    void frame()
    {
        tree.process();
        tree.propagate();
        renderer.build(root, layout, display);
    }
    const BgTileUpload &uploads(Engine s) const { return display[s].labelTiles; }
};

// Counts what a label's signals say.
struct RevealListener : Node
{
    DL_NODE(RevealListener, Node)
public:
    int characters = 0, finished = 0;
    std::vector<std::string> events;
    void onCharacter() { characters++; }
    void onEvent(const char *name) { events.push_back(name); }
    void onFinished() { finished++; }
};

} // namespace

DL_TYPE(RevealListener);

TEST(markup_bakes_tags_into_codes_and_back)
{
    const std::string b = baked("I [color=#ff0000]told[/color] you.[wait=0.5] [speed=2]Run[/speed][event=shake]");
    const std::string expected = std::string("I ") + markup::COLOR + char(0x40 + 31) + char(0x40) + char(0x40) + "told" +
                                 markup::COLOR_END + " you." + markup::WAIT + char(30) + " " + markup::SPEED + char(32) +
                                 "Run" + markup::SPEED_END + markup::EVENT + "shake" + markup::EVENT_END;
    CHECK(b == expected);
    CHECK(unbakeMarkup(b) == "I [color=#ff0000]told[/color] you.[wait=0.5] [speed=2]Run[/speed][event=shake]");

    CHECK(baked("[color=gold]x[/color]")[0] == markup::COLOR);
    CHECK(baked("a [lb]b[rb]") == "a [b]");
    const std::string longWait{markup::WAIT, char(255), markup::WAIT, char(45)}; // 300 frames
    CHECK(baked("[wait=5]") == longWait);
    CHECK(baked("line\nnext") == "line\nnext");

    CHECK(bakeError("[bold]x").find("unknown tag [bold]") != std::string::npos);
    CHECK(bakeError("[color=mauve]").find("one of white") != std::string::npos);
    CHECK(bakeError("[wait=0]").find("more than 0") != std::string::npos);
    CHECK(bakeError("[speed=100]").find("0.0625") != std::string::npos);
    CHECK(bakeError("[event=a b]").find("letters, digits") != std::string::npos);
    CHECK(bakeError("a [ b").find("[lb]") != std::string::npos);
    CHECK(bakeError("a ] b").find("[rb]") != std::string::npos);
}

TEST(text_lines_wrap_before_the_word_that_would_pass_the_width)
{
    using namespace text_lines;
    TextLines lines;
    // "AA AA AA": a width for "AA AA" puts the third word on a line of its own.
    const int word = 2 * advance('A'), space = advance(' ');
    layOut("AA AA AA", font(), 2 * word + space, Align::Left, 0, 3, lines, "t");
    CHECK(lines.count == 2 && lines.start[1] == 6);
    CHECK(lines.lineHeight == font().lineHeight());

    // Centred: each line within the width, by its width without trailing spaces.
    layOut("AA AA AA", font(), 2 * word + space, Align::Center, 2, 3, lines, "t");
    CHECK(lines.penX[0] == 0 && lines.penX[1] == (word + space) / 2);
    CHECK(lines.lineHeight == font().lineHeight() + 2);

    // Line breaks, and a word wider than the width broken at the edge.
    layOut("A\nAAAA", font(), 3 * advance('A'), Align::Left, 0, 3, lines, "t");
    CHECK(lines.count == 3 && lines.start[1] == 2 && lines.start[2] == 5);

    // Markup takes no room; its colours are listed once each.
    const std::string text = baked("[color=red]AA[/color] [color=red]AA[/color] [color=blue]AA[/color]");
    layOut(text.c_str(), font(), 2 * word + space, Align::Left, 0, 3, lines, "t");
    CHECK(lines.count == 2 && lines.inkCount == 2);
    CHECK_PANICS(layOut(text.c_str(), font(), 0, Align::Left, 0, 1, lines, "t")); // 2 colours, room for 1
}

TEST(rich_text_measures_its_whole_text_before_it_is_revealed)
{
    RichTextLabel label;
    label.setFont(&font());
    CHECK(label.textSize().x == 0 && label.textSize().y == 0);
    // "AA AA AA" in a width for "AA AA": two lines, as wide as the first; markup takes no room.
    const int word = 2 * advance('A'), space = advance(' ');
    label.width = 2 * word + space;
    label.lineSpacing = 2;
    label.revealSpeed = 30;
    label.setText(baked("AA [color=red]AA[/color] AA").c_str());
    CHECK(label.visibleCharacters() == 0); // nothing shown yet, still measured whole
    text_lines::TextLines lines; // the ink's width: the advances less the last glyph's spacing
    text_lines::layOut("AA AA", font(), 0, Align::Left, 0, 3, lines, "t");
    CHECK(label.textSize().x == lines.width && lines.width > word + space);
    CHECK(label.textSize().y == 2 * font().lineHeight() + 2);
}

TEST(rich_text_reveals_character_by_character_with_waits_and_events)
{
    Scene s;
    RichTextLabel label;
    RevealListener listener;
    s.root.addChild(listener);
    label.characterRevealed.connect<&RevealListener::onCharacter>(&listener);
    label.revealEvent.connect<&RevealListener::onEvent>(&listener);
    label.revealFinished.connect<&RevealListener::onFinished>(&listener);
    label.setFont(&font());
    label.revealSpeed = 60; // one character a frame
    label.position = Vector2{8, 8};
    s.root.addChild(label);
    label.setText(baked("AB[wait=0.05][event=door]A").c_str()); // a wait of 3 frames

    s.frame();
    CHECK(label.visibleCharacters() == 1 && listener.characters == 1);
    s.frame();
    CHECK(label.visibleCharacters() == 2);
    // The wait: three frames without a character, then the event, the last one and the end.
    for (int i = 0; i < 3; i++)
        s.frame();
    CHECK(label.visibleCharacters() == 2 && listener.events.empty() && label.isRevealing());
    s.frame();
    CHECK(listener.events.size() == 1 && listener.events[0] == "door" && listener.characters == 3);
    CHECK(!label.isRevealing() && listener.finished == 1 && label.visibleCharacters() == -1);

    // While revealing, only the rows drawn into are uploaded; a skip shows the rest and finishes.
    label.setText(baked("A\nA\nA").c_str());
    s.frame();
    const BgTileUpload first = s.uploads(Engine::Main);
    CHECK(first.count > 0);
    s.frame(); // the second line's character
    CHECK(s.uploads(Engine::Main).count > 0 && s.uploads(Engine::Main).first >= first.first);
    label.skipReveal();
    CHECK(listener.finished == 2 && label.visibleCharacters() == -1);

    // No speed: all at once, events too, no typing cues.
    const int typed = listener.characters;
    label.revealSpeed = 0;
    label.setText(baked("AA[event=end]").c_str());
    s.frame();
    CHECK(listener.events.size() == 2 && listener.characters == typed && listener.finished == 3);
    label.removeFromParent();
}

TEST(rich_text_draws_markup_colours_from_its_own_palette_entries)
{
    Scene s;
    RichTextLabel label;
    label.setFont(&font());
    label.position = Vector2{0, 0};
    s.root.addChild(label);
    label.setText(baked("A[color=#ff0000]A").c_str());
    s.frame();
    const BgTileUpload &u = s.uploads(Engine::Main);
    CHECK(u.count > 0);
    // The second A's ink is palette entry 4 (the first markup colour), the first's entry 3.
    bool sawInk = false, sawMarkup = false;
    for (int i = 0; i < u.count * BG_TILE_BYTES * 2; i++)
    {
        const uint8_t pair = u.source[i / 2];
        const int v = i & 1 ? pair >> 4 : pair & 15;
        sawInk = sawInk || v == Font::INK;
        sawMarkup = sawMarkup || v == 4;
    }
    CHECK(sawInk && sawMarkup);
    label.removeFromParent();
    CHECK(label_text::palettesUsed(Engine::Main) == 0);
}

TEST(converter_bakes_rich_text_markup)
{
    ConvertResult r = convertScene(R"({ "nodes": [
        { "name": "root", "type": "Node2D" },
        { "name": "line", "type": "RichTextLabel", "parent": ".", "props": {
            "text": "Hi [color=gold]you[/color]", "width": 200, "revealSpeed": 30 } } ] })");
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    SceneData data{"rich", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    RichTextLabel *line = tree.root()->getNode<RichTextLabel>("line");
    CHECK(line && line->text()[3] == markup::COLOR && line->width == 200 && line->revealSpeed == 30);
    tree.unload();

    ConvertResult bad = convertScene(R"({ "nodes": [ { "name": "l", "type": "RichTextLabel", "props": {
        "text": "[shout]no" } } ] })");
    CHECK(!bad.ok() && !bad.errors.empty() && bad.errors[0].find("unknown tag [shout]") != std::string::npos);
    // A Label's text isn't markup: brackets are characters.
    CHECK(convertScene(R"({ "nodes": [ { "name": "l", "type": "Label", "props": { "text": "[x]" } } ] })").ok());
}
