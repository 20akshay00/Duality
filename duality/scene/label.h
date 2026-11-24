// Label: a line of text on a screen (docs/text.html, section 5).
//
//     { "name": "score", "type": "Label",
//       "props": { "position": [6, 4], "text": "Score 0", "color": "#ffe070" } }
//
//     score->format("Score %d", points);   // printf-style
//     score->setText("GAME OVER");          // as is ('%' is just a character)
//
// The text is drawn into background layer BG1, in front of sprites, with a
// variable-width font: each label owns a strip of the layer's tiles, and its
// glyphs are drawn into them when something about it changes (render/label_text.h).
//
//   position      world pixels, like every node: the screen is the one its global y
//                 falls on (in the gap between screens it isn't shown); pixel-exact.
//                 y is the top of the line; `align` says where x is along the text.
//   text          one line, at most MAX_LENGTH characters (longer text is cut), at most
//                 256 pixels wide; characters the font lacks are drawn as '?'; text
//                 past a screen edge is clipped, never wrapped.
//   font          a Font by name; Font::DEFAULT_NAME if not set.
//   color         the ink; outlineColor: the outline or shadow, if the font has one.
//                 Each distinct pair takes one of a screen's 15 label palettes.
//
// Rotation and scale are ignored. Where two labels' strips share an 8x8 cell, the
// later label in the tree wins that whole cell: keep labels a cell apart.

#pragma once

#include "duality/core/color.h"
#include "duality/scene/node2d.h"

#include <cstdint>

class Font;

enum class Align : uint8_t
{
    Left,
    Center,
    Right,
};

DL_ENUM(Align,
        DL_ENUM_VALUE(Align, Left),
        DL_ENUM_VALUE(Align, Center),
        DL_ENUM_VALUE(Align, Right))

class Label : public Node2D
{
    DL_NODE(Label, Node2D)

public:
    static constexpr int MAX_LENGTH = 47;

    Align align = Align::Left;

    Label() = default;
    ~Label() override;

    const char *text() const { return text_; }
    void setText(const char *text);
    void format(const char *fmt, ...) __attribute__((format(printf, 2, 3)));

    const Font *font() const { return font_; }
    void setFont(const Font *font);
    Color color() const { return color_; }
    void setColor(Color color);
    Color outlineColor() const { return outlineColor_; }
    void setOutlineColor(Color color);

    // How this label is currently drawn: kept by render/label_text.cpp, which
    // redraws the strip when the text, font, colours, screen or position within
    // a cell change. `mutable`: the renderer works on a const tree, and this is
    // a cache of its own output, not part of the label's value.
    struct Drawn
    {
        int8_t screen = -1;   // -1: nothing allocated
        int8_t palette = -1;
        uint16_t firstTile = 0, capacity = 0; // the strip's tiles
        uint8_t cols = 0, rows = 0;
        int8_t offsetX = 0, offsetY = 0;      // the text's position within its first cell
        int16_t minX = 0, width = 0;          // the text's measured pixel extent (pen at 0)
        bool changed = true;                  // text, font or colours changed since drawn
    };
    mutable Drawn drawn;

protected:
    void engineExitTree() override;

private:
    void changed() { drawn.changed = true; }

    char text_[MAX_LENGTH + 1] = "";
    const Font *font_ = nullptr;
    Color color_ = Color::rgb(31, 31, 31);
    Color outlineColor_ = Color::rgb(2, 2, 3);
};
