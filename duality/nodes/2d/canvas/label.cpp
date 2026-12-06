#include "duality/nodes/2d/canvas/label.h"

#include "duality/render/text/font.h"
#include "duality/render/text/label_text.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

DL_TYPE(Label,
        DL_ACCESSOR(text, text, setText),
        DL_FIELD(align),
        DL_ACCESSOR(font, font, setFont),
        DL_ACCESSOR(color, color, setColor),
        DL_ACCESSOR(outlineColor, outlineColor, setOutlineColor));

Label::~Label() { label_text::release(strip); }

void Label::engineExitTree() { label_text::release(strip); }

label_text::TextBox Label::textBox() const
{
    const Vector2 &origin = globalTransform().origin;
    label_text::TextBox box;
    box.text = text_;
    box.font = font_;
    const Color tint = drawnModulate(); // Node2D::modulate
    box.ink = Color(tint.tint(color_.value));
    box.edge = Color(tint.tint(outlineColor_.value));
    box.align = align;
    box.x = origin.x.toInt();
    box.y = origin.y.toInt();
    box.visible = isVisibleInTree();
    box.name = name();
    return box;
}

void Label::setText(const char *text)
{
    if (!text)
        text = "";
    if (std::strncmp(text, text_, MAX_LENGTH) == 0)
        return; // unchanged: nothing to redraw
    std::strncpy(text_, text, MAX_LENGTH);
    text_[MAX_LENGTH] = '\0';
    changed();
}

void Label::format(const char *fmt, ...)
{
    char text[MAX_LENGTH + 1];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof text, fmt, args); // cuts at MAX_LENGTH
    va_end(args);
    setText(text);
}

void Label::setFont(const Font *font)
{
    if (font != font_)
    {
        font_ = font;
        changed();
    }
}

void Label::setColor(Color color)
{
    color_ = color; // the palette's: label_text::update picks it up, nothing to redraw
}

void Label::setOutlineColor(Color color) { outlineColor_ = color; } // as setColor
