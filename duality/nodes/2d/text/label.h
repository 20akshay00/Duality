// Label: a line or a box of text on a screen (docs/learning/text.html, section 5).
//
//     { "name": "Score", "type": "Label",
//       "props": { "position": [6, 4], "text": "Score 0", "color": "#ffe070" } }
//
//     score->format("Score %d", points);   // printf-style
//     score->setText("GAME OVER");          // as is ('%' is just a character)
//
// The text is drawn into background layer BG1, in front of sprites, with a
// variable-width font: each label owns a strip of the layer's tiles, and its
// glyphs are drawn into them when something about it changes (render/text/label_text.h).
//
//   position      world pixels, like every node: the screen is the one its global y
//                 falls on (in the gap between screens it isn't shown); pixel-exact.
//                 y is the top of the line; `align` says where x is along the text.
//   text          from a scene file: pointed at in the scene's data, any length. Set by a script:
//                 copied, at most MAX_LENGTH characters (cut beyond, said once in the log).
//                 Characters the font lacks are drawn as '?'; text past a screen edge is clipped.
//   width         0: lines break only at '\n'. Else they wrap there, and `align` is within it.
//   font          a Font by name; Font::DEFAULT_NAME if not set.
//   color         the ink; outlineColor: the outline or shadow, if the font has one.
//                 Each distinct pair takes one of a screen's 15 label palettes.
//
// Rotation and scale are ignored. Where two labels' strips share an 8x8 cell, the
// later label in the tree wins that whole cell: keep labels a cell apart.

#pragma once

#include "duality/core/color.h"
#include "duality/core/memory/engine_limits.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/render/text/label_text.h"

#include <cstdint>

class Font;

// Align is render/text/label_text.h's; its names for scene files:
DL_ENUM(Align,
        DL_ENUM_VALUE(Align, Left),
        DL_ENUM_VALUE(Align, Center),
        DL_ENUM_VALUE(Align, Right))

/// Text on a screen, in front of everything: a line, or a paragraph that wraps at a `width`.
///
/// Drawn on the text layer, which doesn't scroll: the position is where it shows on the screens
/// (y 0 to 192 the top screen, 256 to 448 the bottom one). The position is the top of the line.
/// Rotation and scale are ignored. Keep labels an 8x8 cell apart: where two share a cell, the later one
/// wins it.
///
/// Use it for all game text: scores, dialogue, menus. Its glyphs are drawn into tiles of a background
/// layer kept for text, in front of the sprites and image layers, so text takes no sprites. The font has
/// variable-width characters and may have an outline or a shadow; the engine has `ark12` (the default),
/// `ark12_shadow` and `ark10`, and a game can add its own.
///
/// Set the text, colours and `align` in the scene file; in code, change the text:
///
///     score->format("Score %d", points);  // printf-style
///     banner->setText("GAME OVER");        // as is: '%' is just a character
///
/// With a `width`, a line breaks before the word that would pass it; a newline always breaks one. Up to 16
/// lines show, each clipped at the screen's edge. Text in the scene file may be of any length. Text set by a
/// script holds at most 47 characters (Project Settings > Engine limits); longer text is cut, which the log
/// says once per label. The glyphs are redrawn only when the text,
/// the font or the position within an 8x8 cell changes; setting the same text again, or a new colour,
/// redraws nothing.
///
/// In a game with a strings.csv, a text that is one of its keys (`MENU_START`) shows that key's text in the
/// current language, of any length, and follows a language change; `autoTranslate` turns this off.
///
/// Per screen, text has 1023 tiles of its own (a full 256 by 16 pixel line takes 2 KB of their 32 KB), and
/// each distinct pair of `color` and `outlineColor` takes one of 15 text palettes (tables of colours); one
/// more stops the game with a message. Labels never scroll with a `Camera2D`.
class Label : public Node2D
{
    DL_NODE(Label, Node2D)

public:
    static constexpr int MAX_LENGTH = DL_LABEL_LENGTH; // core/memory/engine_limits.h

    /// Where the position is along the text: its left end, middle or right end.
    Align align = Align::Left;
    /// The width lines wrap at, in pixels, from the position; 0: lines break only at newlines, and
    /// `align` places them about the position.
    /// @range 0 256 1
    int width = 0;

    Label() = default;
    ~Label() override;

    /// The text, of any length here; set by a script, at most 47 characters (Engine limits). Characters the
    /// font lacks are drawn as '?'. A key of the game's strings.csv shows its text in the current language
    /// instead.
    /// @multiline
    const char *text() const { return source_; }
    /// Shows `text` as it is ('%' is just a character), cut at 47 characters (Engine limits). It is copied.
    void setText(const char *text);
    // The scene loader's: shows `text` without copying it, so of any length. It must stay valid while the
    // label may show it (a scene's data does; the PC host keeps a reloaded scene's old data).
    void pointAtText(const char *text);
    /// The text's size in pixels once laid out: the widest line's ink, and the lines' height. A sign or a
    /// speech bubble sizes its frame from it.
    Vector2 textSize() const;
    /// What the label shows: the text, or its translation when the text is a key.
    const char *displayedText() const { return translated(); }

    /// Whether a text that is a key of the game's strings.csv shows the key's text in the current language.
    ///
    /// Turn it off for text that must show as written (a player's name that happens to be a key).
    bool autoTranslate() const { return autoTranslate_; }
    void setAutoTranslate(bool on);
    /// Sets the text printf-style: `score->format("Score %d", points)`.
    ///
    /// Longer than 47 characters (Engine limits), the text is cut. setText takes text as is ('%' is just a character).
    void format(const char *fmt, ...) __attribute__((format(printf, 2, 3)));

    /// The font, by name (fonts/NAME.font.json, the engine's or the game's; ark12 if not set).
    const Font *font() const { return font_; }
    void setFont(const Font *font);
    /// The text's colour. Each distinct colour and outline pair takes one of a screen's 15 text
    /// palettes.
    Color color() const { return color_; }
    void setColor(Color color);
    /// The colour of the font's outline or shadow, for a font that has one.
    Color outlineColor() const { return outlineColor_; }
    void setOutlineColor(Color color);

    // What the renderer draws (render/text/label_text.h): text, font, colours and the
    // global position, as of the last propagation. A RichTextLabel adds its layout.
    virtual label_text::TextBox textBox() const;

    // How this label is currently drawn, kept by render/text/label_text.cpp. `mutable`:
    // the renderer works on a const tree, and this is a cache of its own output,
    // not part of the label's value.
    mutable label_text::TileStrip strip;

protected:
    // A RichTextLabel's: its own, larger buffer for the text (`capacity` characters and the '\0').
    Label(char *buffer, int capacity) : buffer_(buffer), source_(buffer), shown_(buffer), capacity_(capacity) { buffer_[0] = '\0'; }
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineLanguageChanged() override;
    // After the text changed (a RichTextLabel starts its reveal).
    virtual void textChanged() {}
    void changed() { strip.changed = true; }

private:
    char text_[MAX_LENGTH + 1] = "";
    char *buffer_ = text_;
    // The text as set: buffer_, or a scene file's, in the scene's data.
    const char *source_ = text_;
    // The text drawn: source_, or its key's text in the string table (valid until the language
    // changes, when translatedAt_ falls behind translation::revision()).
    // `mutable`: a cache of the lookup, refreshed by whoever reads it after a language change.
    mutable const char *shown_ = text_;
    mutable uint16_t translatedAt_ = 0;
    bool autoTranslate_ = true;
    bool cutReported_ = false;
    void reportCut();
    // Looks the text up again; true if what is shown may have changed.
    bool lookUp() const;
    // shown_, looked up again first if the language changed since.
    const char *translated() const;
    int capacity_ = MAX_LENGTH;
    const Font *font_ = nullptr;
    Color color_ = Color::rgb(31, 31, 31);
    Color outlineColor_ = Color::rgb(2, 2, 3);
};
