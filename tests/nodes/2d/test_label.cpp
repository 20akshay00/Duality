// Tests for text (docs/learning/text.html): BDF parsing and style baking
// (duality/asset_pipeline/fonts/font_converter), Font, Label drawing into tile strips
// (render/text/label_text), and the String / Color / Font property types.

#include "duality/asset_pipeline/fonts/font_converter.h"
#include "duality/asset_pipeline/project/color_text.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/effects/wave_effect.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/text/font.h"
#include "duality/render/text/label_text.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>

namespace {

// A tiny BDF font: space, '?', 'A', 'g' (with a descender) and Latin-1's 'É' (201), whose accent
// rises 2 px above the ASCII line.
const char *const TEST_BDF = R"(STARTFONT 2.1
FONT -test-Tiny
SIZE 8 75 75
FONTBOUNDINGBOX 4 7 0 -1
CHARS 5
STARTCHAR space
ENCODING 32
DWIDTH 3 0
BBX 0 0 0 0
BITMAP
ENDCHAR
STARTCHAR question
ENCODING 63
DWIDTH 4 0
BBX 3 3 0 1
BITMAP
E0
20
40
ENDCHAR
STARTCHAR A
ENCODING 65
DWIDTH 5 0
BBX 4 5 0 0
BITMAP
60
90
F0
90
90
ENDCHAR
STARTCHAR g
ENCODING 103
DWIDTH 4 0
BBX 3 4 0 -1
BITMAP
E0
A0
E0
20
ENDCHAR
STARTCHAR Eacute
ENCODING 201
DWIDTH 5 0
BBX 4 7 0 0
BITMAP
20
00
F0
80
E0
80
F0
ENDCHAR
ENDFONT
)";

BakedFont bake(FontStyle style, const char *name)
{
    BdfFont bdf;
    std::vector<std::string> errors;
    parseBdf(TEST_BDF, bdf, errors);
    BakedFont out;
    bakeFont(bdf, style, name, out, errors);
    return out;
}

// Fonts made the way the generated fonts.cpp makes them, from baked data.
const BakedFont outlineData = bake(FontStyle::Outline, "test_outline");
Font testFont("test_outline", outlineData.lineHeight, 32, int(outlineData.glyphs.size()), outlineData.glyphs.data(),
              outlineData.pixels.data());

// A tree with a root, rendered with the default layout (bottom screen at world y 256).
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
        tree.propagate();
        renderer.build(root, layout, display);
    }
    uint16_t cell(Engine s, int row, int col) const { return display[s][BgLayer::Labels].cells[row][col]; }
    const BgTileUpload &uploads(Engine s) const { return display[s].labelTiles; }
};

void addLabel(Node &parent, Label &label, const char *text, Vector2 position)
{
    label.setFont(&testFont);
    label.setText(text);
    label.position = position;
    parent.addChild(label);
}

// A pixel of a strip that was uploaded this frame: (x, y) from the strip's top-left.
int stripPixel(const BgTileUpload &u, int stripFirstTile, int cols, int x, int y)
{
    const uint8_t *tiles = u.source + (stripFirstTile - u.first) * BG_TILE_BYTES;
    uint8_t pair = tiles[((y / 8) * cols + x / 8) * BG_TILE_BYTES + (y % 8) * 4 + (x % 8) / 2];
    return x & 1 ? pair >> 4 : pair & 15;
}

int tileOf(uint16_t entry) { return entry & 0x3FF; }
int paletteOf(uint16_t entry) { return entry >> 12; }

} // namespace

// --- BDF and baking -------------------------------------------------------------------

TEST(bdf_parses_glyphs)
{
    BdfFont bdf;
    std::vector<std::string> errors;
    CHECK(parseBdf(TEST_BDF, bdf, errors) && errors.empty());
    const BdfGlyph &a = bdf.glyphs['A' - 32];
    CHECK(bdf.present['A' - 32] && !bdf.present['B' - 32]);
    CHECK(a.advance == 5 && a.width == 4 && a.height == 5 && a.yOffset == 0);
    CHECK(!a.rows[0][0] && a.rows[0][1] && a.rows[0][2] && !a.rows[0][3]); // 0x60 = .XX.
    CHECK(bdf.glyphs['g' - 32].yOffset == -1);

    BdfFont bad;
    CHECK(!parseBdf("hello", bad, errors) && !errors.empty());
}

TEST(baked_plain_glyphs_keep_the_bitmap)
{
    BakedFont f = bake(FontStyle::Plain, "plain");
    // Line: tallest top 5 ('A'), deepest bottom 1 ('g').
    CHECK(f.lineHeight == 6);
    Font font("test_plain", f.lineHeight, 32, 95, f.glyphs.data(), f.pixels.data());
    const FontGlyph &a = font.glyph('A');
    CHECK(a.x == 0 && a.y == 0 && a.width == 4 && a.height == 5 && a.advance == 5);
    CHECK(font.pixel(a, 1, 0) == Font::INK && font.pixel(a, 0, 0) == 0 && font.pixel(a, 0, 1) == Font::INK);
    const FontGlyph &g = font.glyph('g');
    CHECK(g.y == 2); // its top is 3 above the baseline, which is 5 below the line's top
    // Missing characters are drawn as '?': baked as a copy of it, or (outside 32..126) '?' itself.
    const FontGlyph &q = font.glyph('?'), &b = font.glyph('B');
    CHECK(b.width == q.width && b.height == q.height && b.advance == q.advance);
    for (int y = 0; y < q.height; y++)
        for (int x = 0; x < q.width; x++)
            CHECK(font.pixel(b, x, y) == font.pixel(q, x, y));
    CHECK(&font.glyph(200) == &q);
}

TEST(baked_outline_and_shadow)
{
    Font &font = testFont; // outline
    CHECK(outlineData.lineHeight == 8);
    const FontGlyph &a = font.glyph('A');
    CHECK(a.x == -1 && a.y == 0 && a.width == 6 && a.height == 7);
    CHECK(font.pixel(a, 2, 1) == Font::INK);  // the bitmap's (1, 0)
    CHECK(font.pixel(a, 1, 1) == Font::EDGE); // next to it
    CHECK(font.pixel(a, 1, 0) == Font::EDGE); // diagonal
    CHECK(font.pixel(a, 0, 0) == 0);          // not next to any ink

    BakedFont s = bake(FontStyle::Shadow, "shadow");
    Font shadow("test_shadow", s.lineHeight, 32, 95, s.glyphs.data(), s.pixels.data());
    const FontGlyph &sa = shadow.glyph('A');
    CHECK(shadow.pixel(sa, 2, 1) == Font::INK);
    CHECK(shadow.pixel(sa, 3, 2) == Font::EDGE); // the ink at (2, 1), moved 1 right and 1 down
    CHECK(shadow.pixel(sa, 1, 1) == 0);
}

TEST(font_converter_errors_and_cpp)
{
    BdfFont bdf;
    std::vector<std::string> errors;
    parseBdf(TEST_BDF, bdf, errors);
    bdf.present['?' - 32] = false;
    BakedFont out;
    CHECK(!bakeFont(bdf, FontStyle::Plain, "x", out, errors) && !errors.empty());

    errors.clear();
    CHECK(!convertFontFile("no/such/thing.font.json", out, errors) && !errors.empty());

    std::string cpp = fontToCpp(outlineData);
    CHECK(cpp.find("Font font_test_outline(\"test_outline\", 8, 32, 224, font_test_outline_glyphs") !=
          std::string::npos);

    CHECK(Font::find("test_outline") == &testFont && !Font::find("nope"));
}

// --- Labels -----------------------------------------------------------------------------

TEST(label_draws_into_a_strip_and_the_map)
{
    Scene s;
    Label label;
    addLabel(s.root, label, "A", Vector2{16, 8});
    s.frame();

    // "A" with its outline: 6 px wide starting at x = 16 -> cell (row 1, column 2), one tile.
    uint16_t e = s.cell(Engine::Main, 1, 2);
    CHECK(tileOf(e) == 1 && paletteOf(e) == 0);
    CHECK(s.cell(Engine::Main, 1, 3) == 0 && s.cell(Engine::Sub, 1, 2) == 0);
    const BgTileUpload &u = s.uploads(Engine::Main);
    CHECK(u.count == 1 && u.first == 1);
    CHECK(stripPixel(u, 1, 1, 2, 1) == Font::INK && stripPixel(u, 1, 1, 1, 1) == Font::EDGE);
    CHECK(label_text::tilesUsed(Engine::Main) == 1 && label_text::palettesUsed(Engine::Main) == 1);

    // Nothing changed: nothing redrawn, the map is the same.
    s.frame();
    CHECK(s.uploads(Engine::Main).count == 0 && s.cell(Engine::Main, 1, 2) == e);

    // A whole cell to the right: only the map changes.
    label.position.x = 24;
    s.frame();
    CHECK(s.uploads(Engine::Main).count == 0 && s.cell(Engine::Main, 1, 3) == e && s.cell(Engine::Main, 1, 2) == 0);

    // One pixel: the text moves within its cells, so the strip is redrawn.
    label.position.x = 25;
    s.frame();
    CHECK(s.uploads(Engine::Main).count == 1 && stripPixel(s.uploads(Engine::Main), 1, 1, 3, 1) == Font::INK);

    // Longer text: a wider strip ("A A": 5 + 3 + 6 = 14 px, from offset 1: 2 tiles).
    label.setText("A A");
    s.frame();
    CHECK(label_text::tilesUsed(Engine::Main) == 2);
    CHECK(tileOf(s.cell(Engine::Main, 1, 3)) + 1 == tileOf(s.cell(Engine::Main, 1, 4)));

    // Leaving the tree frees the tiles and the palette.
    label.removeFromParent();
    CHECK(label_text::tilesUsed(Engine::Main) == 0 && label_text::palettesUsed(Engine::Main) == 0);
}

TEST(latin1_glyphs_are_kept_and_overhang_the_line)
{
    // The line's height comes from ASCII alone (outline: A's 5 + g's 1 + 2), so 'É' starts 2 px
    // above the line's top; 127..159 are control codes, drawn as '?'.
    CHECK(outlineData.lineHeight == 8);
    const FontGlyph &e = testFont.glyph(0xC9);
    CHECK(e.y == -2 && e.height == 9);
    const FontGlyph &control = testFont.glyph(0x85), &q = testFont.glyph('?');
    CHECK(control.offset == q.offset && control.advance == q.advance && control.width == q.width);
}

TEST(a_label_strip_makes_room_for_an_accent_above_the_line)
{
    Scene s;
    Label label;
    addLabel(s.root, label, "\xC9", Vector2{16, 8}); // 'É' in Latin-1, its line's top on a cell boundary
    s.frame();

    // The accent reaches into the cell row above: the strip has two rows, the line's top 8 px down.
    CHECK(label.strip.rise == 2 && label.strip.rows == 2 && label.strip.offsetY == 8);
    CHECK(label_text::tilesUsed(Engine::Main) == 2);
    CHECK(tileOf(s.cell(Engine::Main, 0, 2)) != 0 && tileOf(s.cell(Engine::Main, 1, 2)) != 0);
    // The accent's ink: bitmap (2, 0), with the outline's 1 px padding (3, 1), 2 px above the line.
    CHECK(stripPixel(s.uploads(Engine::Main), label.strip.firstTile, 1, 3, 8 - 2 + 1) == Font::INK);

    // ASCII text again: back to one row.
    label.setText("A");
    s.frame();
    CHECK(label.strip.rise == 0 && label.strip.rows == 1);
}

TEST(label_alignment_screens_and_visibility)
{
    Scene s;
    Label label;
    addLabel(s.root, label, "A", Vector2{128, 256 + 16}); // the bottom screen, row 2
    label.align = Align::Right;                         // right edge at x = 128: starts at 122, cell 15
    s.frame();
    CHECK(s.cell(Engine::Sub, 2, 15) != 0 && s.cell(Engine::Sub, 2, 16) == 0);
    CHECK(label_text::tilesUsed(Engine::Sub) >= 1 && label_text::tilesUsed(Engine::Main) == 0);

    label.align = Align::Center; // 128 - 3 = 125: still cell 15, offset 5 -> two cells wide
    s.frame();
    CHECK(s.cell(Engine::Sub, 2, 15) != 0 && s.cell(Engine::Sub, 2, 16) != 0);

    label.position.y = 200; // in the gap between the screens: not shown anywhere
    s.frame();
    CHECK(s.cell(Engine::Sub, 2, 15) == 0);

    label.position.y = 16; // to the top screen: the bottom screen's resources are freed
    s.frame();
    CHECK(s.cell(Engine::Main, 2, 15) != 0);
    CHECK(label_text::tilesUsed(Engine::Sub) == 0 && label_text::tilesUsed(Engine::Main) >= 1);

    label.visible = false; // hidden: off the map, but keeps its strip
    s.frame();
    CHECK(s.cell(Engine::Main, 2, 15) == 0 && label_text::tilesUsed(Engine::Main) >= 1);

    label.setText(""); // empty: nothing to draw
    label.visible = true;
    s.frame();
    CHECK(s.cell(Engine::Main, 2, 15) == 0);

    label.position.x = -3; // partly off the left edge: clipped, not wrapped
    label.align = Align::Left;
    label.setText("AA");
    s.frame();
    CHECK(s.cell(Engine::Main, 2, 0) != 0 && s.cell(Engine::Main, 2, 31) == 0);
}

TEST(label_palettes_are_shared_per_colour_pair)
{
    Scene s;
    Label a, b, c;
    addLabel(s.root, a, "A", Vector2{0, 0});
    addLabel(s.root, b, "A", Vector2{0, 32});
    addLabel(s.root, c, "A", Vector2{0, 64});
    c.setColor(Color::rgb(31, 0, 0));
    s.frame();
    CHECK(paletteOf(s.cell(Engine::Main, 0, 0)) == paletteOf(s.cell(Engine::Main, 4, 0)));
    CHECK(paletteOf(s.cell(Engine::Main, 8, 0)) != paletteOf(s.cell(Engine::Main, 0, 0)));
    CHECK(label_text::palettesUsed(Engine::Main) == 2);

    c.setColor(a.color()); // the red palette is released
    s.frame();
    CHECK(label_text::palettesUsed(Engine::Main) == 1);
}

TEST(label_more_than_15_colours_panics)
{
    Scene s;
    Label labels[16];
    for (int i = 0; i < 16; i++)
    {
        addLabel(s.root, labels[i], "A", Vector2{0, fx12(i * 10)});
        labels[i].setColor(Color::rgb(i, 0, 0));
    }
    CHECK_PANICS(s.frame());
    for (Label &l : labels)
        l.removeFromParent();
    CHECK(label_text::palettesUsed(Engine::Main) == 0);
}

TEST(label_later_in_the_tree_wins_the_cell)
{
    Scene s;
    Label first, second;
    addLabel(s.root, first, "AA", Vector2{0, 0});
    addLabel(s.root, second, "A", Vector2{8, 0});
    s.frame();
    // first's strip covers cells 0-1; second's covers cell 1 (and 2 for its outline's offset).
    CHECK(tileOf(s.cell(Engine::Main, 0, 1)) == second.strip.firstTile);
    CHECK(tileOf(s.cell(Engine::Main, 0, 0)) == first.strip.firstTile);
}

TEST(label_text_is_cut_and_unchanged_text_is_not_redrawn)
{
    Label label;
    std::string longText(80, 'A');
    label.setText(longText.c_str());
    CHECK(std::strlen(label.text()) == Label::MAX_LENGTH);
    label.format("%d%%", 50);
    CHECK(std::strcmp(label.text(), "50%") == 0);

    label.strip.changed = false;
    label.setText("50%");
    CHECK(!label.strip.changed);
    label.format("%d%%", 51);
    CHECK(label.strip.changed);
}

// --- Several lines (E8a) ------------------------------------------------------------------

TEST(label_wraps_at_its_width_and_breaks_at_newlines)
{
    Scene s;
    Label label;
    const int word = 2 * testFont.glyph('A').advance, space = testFont.glyph(' ').advance;
    addLabel(s.root, label, "AA AA AA", Vector2{16, 8});
    s.frame();
    CHECK(label.strip.rows == 1 && label.strip.lineCount == 1); // no width: one line, as ever

    label.width = 2 * word + space; // set as a field: the next frame lays the text out again
    s.frame();
    CHECK(label.strip.lineCount == 2 && label.strip.rows == 2 && s.cell(Engine::Main, 2, 2) != 0);
    const BgTileUpload &u = s.uploads(Engine::Main);
    // The second line's "AA": ink at the bitmap's (1, 0), its outline 1 px left and above the pen.
    CHECK(stripPixel(u, label.strip.firstTile, label.strip.cols, label.strip.offsetX - label.strip.minX + 1,
                     testFont.lineHeight() + 1) == Font::INK);
    CHECK(label.textSize().y == 2 * testFont.lineHeight());

    s.frame();
    CHECK(s.uploads(Engine::Main).count == 0); // unchanged: not redrawn, though its lines aren't kept

    label.position.x = 17; // redrawn without new text: laid out again for the drawing alone
    s.frame();
    CHECK(s.uploads(Engine::Main).count > 0 && label.strip.lineCount == 2);
    CHECK(stripPixel(s.uploads(Engine::Main), label.strip.firstTile, label.strip.cols,
                     label.strip.offsetX - label.strip.minX + 1, testFont.lineHeight() + 1) == Font::INK);

    label.position = Vector2{16, 256 + 8}; // to the other screen: its measurements hold
    s.frame();
    CHECK(label.strip.lineCount == 2 && s.cell(Engine::Sub, 2, 2) != 0);

    label.width = 0;
    label.setText("A\nA");
    s.frame();
    CHECK(label.strip.lineCount == 2);
    label.setText("A");
    s.frame();
    CHECK(label.strip.lineCount == 1 && label.strip.rows == 1);
}

TEST(label_aligns_each_line_within_its_width)
{
    Scene s;
    Label label;
    addLabel(s.root, label, "A", Vector2{0, 0});
    label.width = 64;
    s.frame();
    CHECK(s.cell(Engine::Main, 0, 0) != 0);
    label.align = Align::Right; // changed as a field: laid out again
    s.frame();
    CHECK(s.cell(Engine::Main, 0, 0) == 0 && s.cell(Engine::Main, 0, 7) != 0);
}

TEST(label_lines_past_the_limit_are_left_out)
{
    std::string text;
    for (int i = 0; i < text_lines::MAX_LINES + 4; i++)
        text += "A\n";
    text_lines::TextLines lines;
    text_lines::layOut(text.c_str(), testFont, 0, Align::Left, 0, 3, lines, "t");
    CHECK(lines.count == text_lines::MAX_LINES && lines.cut && lines.end == 2 * text_lines::MAX_LINES);
}

TEST(label_points_at_a_scene_files_text_of_any_length)
{
    const std::string longText(300, 'A');
    ConvertResult r = convertScene(R"({ "nodes": [ { "name": "Sign", "type": "Label", "props": {
        "width": 100, "text": ")" + longText + R"(" } } ] })");
    CHECK(r.ok());
    SceneData data{"signs", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    Label *sign = tree.root()->as<Label>();
    CHECK(sign && longText == sign->text() && longText == sign->displayedText() && sign->width == 100);
    const char *bytes = reinterpret_cast<const char *>(r.bytes.data());
    CHECK(sign->text() >= bytes && sign->text() < bytes + r.bytes.size()); // pointed at, not copied

    sign->strip.changed = false;
    sign->setText(longText.c_str()); // the same text: neither cut nor redrawn
    CHECK(!sign->strip.changed && longText == sign->text());
    sign->setText(longText.substr(0, 60).c_str()); // a script's: copied, and cut
    CHECK(std::strlen(sign->text()) == Label::MAX_LENGTH);
    CHECK(sign->text() < bytes || sign->text() >= bytes + r.bytes.size());
    tree.unload();
}

// --- Properties: String, Color, Font ---------------------------------------------------

TEST(color_text_round_trip)
{
    Color c;
    CHECK(parseColor("#ffffff", c) && c == Color(0x7FFF));
    CHECK(parseColor("#FF0000", c) && c == Color(31));
    CHECK(parseColor("#808080", c) && c == Color(rgb15(16, 16, 16))); // 128 -> 16 (rounded)
    CHECK(parseColor("#ff000080", c) && c == Color(31, 128));         // with an alpha
    CHECK(!parseColor("#fff", c) && !parseColor("red", c) && !parseColor("#ggffff", c) && !parseColor("#ff00008", c));
    CHECK(colorText(Color(0x7FFF)) == "#ffffff" && colorText(Color(rgb15(31, 0, 0))) == "#ff0000");
    CHECK(colorText(Color(rgb15(31, 0, 0), 64)) == "#ff000040");
}

TEST(converter_label_properties)
{
    const char *json = R"({ "nodes": [
        { "name": "root", "type": "Node2D" },
        { "name": "score", "type": "Label", "parent": ".", "props": {
            "text": "Score 0", "color": "#ffe070", "outlineColor": "#000000",
            "font": "test_outline", "align": "Center", "position": [128, 4] } } ] })";
    ConvertResult r = convertScene(json);
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    CHECK(r.ok());

    SceneData data{"labels", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    Label *score = tree.root()->getNode<Label>("score");
    CHECK(score && std::strcmp(score->text(), "Score 0") == 0);
    Color yellow;
    parseColor("#ffe070", yellow);
    CHECK(score->color() == yellow && score->outlineColor() == Color(0));
    CHECK(score->font() == &testFont && score->align == Align::Center);
    tree.unload();

    // Mistakes: unknown font (with a suggestion), bad colour, text that isn't text.
    ConvertResult bad = convertScene(R"({ "nodes": [ { "name": "l", "type": "Label", "props": {
        "font": "test_outlin", "color": "yellow", "text": 5 } } ] })");
    std::string all;
    for (const std::string &e : bad.errors)
        all += e + "\n";
    CHECK(all.find("unknown font \"test_outlin\"") != std::string::npos);
    CHECK(all.find("test_outline") != std::string::npos);
    CHECK(all.find("a colour like") != std::string::npos);
    CHECK(all.find("text in quotes") != std::string::npos);

    // A list of font names given (as dlscene does) replaces the compiled-in fonts.
    ConvertResult listed = convertScene(R"({ "nodes": [ { "name": "l", "type": "Label",
        "props": { "font": "ark12" } } ] })", {}, {"ark12"});
    CHECK(listed.ok());
}

// Two trees in one frame (a scene per screen): building the second doesn't drop the tiles the
// first drew (each takes only its own screens' uploads).
TEST(label_uploads_survive_another_trees_build)
{
    Node2D topRoot, bottomRoot;
    SceneTree topTree, bottomTree;
    topTree.setRoot(topRoot);
    bottomTree.setRoot(bottomRoot);
    Label top, bottom;
    addLabel(topRoot, top, "A", Vector2{16, 8});
    addLabel(bottomRoot, bottom, "A", Vector2{16, 264});
    static Renderer renderer;
    DisplayState display;
    const ScreenLayout layout;
    topTree.propagate();
    bottomTree.propagate();
    renderer.beginFrame();
    renderer.build(topRoot, layout, display, Screens::Top);
    renderer.build(bottomRoot, layout, display, Screens::Bottom);
    CHECK(display[Engine::Main].labelTiles.count == 1 && display[Engine::Sub].labelTiles.count == 1);
}

TEST(a_tinted_label_changes_its_palette_without_redrawing)
{
    host_platform::reset();
    Scene scene;
    Label label;
    label.setFont(&testFont);
    label.setText("Hi");
    label.setColor(Color::rgb(31, 31, 0));
    scene.root.addChild(label);
    scene.frame();
    CHECK(scene.renderer.stats().labelsRedrawn == 1);
    label.modulate = Color::rgb(31, 0, 31); // yellow times magenta: red
    scene.frame();
    CHECK(scene.renderer.stats().labelsRedrawn == 0);
    const int palette = label.strip.palette;
    CHECK(host_platform::counters().bgPalette[0][palette * 16 + 3] == rgb15(31, 0, 0)); // the ink (Font::INK)
    label.setColor(Color::rgb(0, 31, 31)); // a new colour is a palette too, no redraw
    scene.frame();
    CHECK(scene.renderer.stats().labelsRedrawn == 0);
    CHECK(host_platform::counters().bgPalette[0][label.strip.palette * 16 + 3] == rgb15(0, 0, 31));
}

TEST(labels_are_see_through_only_when_all_on_the_screen_are)
{
    Scene scene;
    Label a, b;
    addLabel(scene.root, a, "A", {10, 10});
    addLabel(scene.root, b, "B", {10, 40});
    a.modulate = b.modulate = Color(0x7FFF, 128);
    scene.frame();
    CHECK((scene.display[Engine::Main].effects.alphaTargets & fx_target::BG1) != 0);
    CHECK(scene.display[Engine::Main].effects.alpha == 8);
    b.modulate = Color::white(); // one opaque label: the layer stays opaque, the other is counted
    scene.frame();
    CHECK((scene.display[Engine::Main].effects.alphaTargets & fx_target::BG1) == 0);
    CHECK(scene.renderer.stats().alphaMismatches[0] == 1);
    a.modulate = Color(0x7FFF, 0); // invisible: not drawn
    scene.frame();
    CHECK(scene.display[Engine::Main][BgLayer::Labels].cells[1][1] == 0);
}

// A layer effect under a Label changes the text layer of the screen the Label is on.
TEST(a_wave_under_a_label_waves_the_text_layer)
{
    Scene scene;
    Label title;
    addLabel(scene.root, title, "Hi", {10, 300}); // the bottom screen
    WaveEffect wave;
    wave.amplitude = 4;
    wave.wavelength = 64;
    title.addChild(wave);
    scene.frame();
    const LineTable *t = scene.display[Engine::Sub].lines;
    CHECK(t && int16_t(t->lines[16].labelScrollX) == -4 && int16_t(t->lines[0].labelScrollX) == 0);
    CHECK(!scene.display[Engine::Main].lines);
}
