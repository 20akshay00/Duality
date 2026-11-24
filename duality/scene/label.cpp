#include "duality/scene/label.h"

#include "duality/render/font.h"
#include "duality/render/label_text.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

DL_TYPE(Label,
        DL_ACCESSOR(text, text, setText),
        DL_FIELD(align),
        DL_ACCESSOR(font, font, setFont),
        DL_ACCESSOR(color, color, setColor),
        DL_ACCESSOR(outlineColor, outlineColor, setOutlineColor));

Label::~Label() { label_text::release(*this); }

void Label::engineExitTree() { label_text::release(*this); }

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
    if (color != color_)
    {
        color_ = color;
        changed();
    }
}

void Label::setOutlineColor(Color color)
{
    if (color != outlineColor_)
    {
        outlineColor_ = color;
        changed();
    }
}
