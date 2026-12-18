#include "duality/nodes/2d/text/label.h"

#include "duality/render/text/font.h"
#include "duality/render/text/label_text.h"
#include "duality/translation/string_table.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

DL_TYPE(Label,
        DL_ACCESSOR(text, text, setText),
        DL_ACCESSOR(autoTranslate, autoTranslate, setAutoTranslate),
        DL_FIELD(align),
        DL_ACCESSOR(font, font, setFont),
        DL_ACCESSOR(color, color, setColor),
        DL_ACCESSOR(outlineColor, outlineColor, setOutlineColor));

Label::~Label() { label_text::release(strip); }

void Label::engineExitTree() { label_text::release(strip); }

bool Label::lookUp() const
{
    translatedAt_ = translation::revision();
    const char *found = autoTranslate_ ? translation::find(buffer_) : nullptr;
    const char *before = shown_;
    shown_ = found ? found : buffer_;
    // A new language's text may sit where the old one did: found text always counts as changed.
    return found || shown_ != before;
}

const char *Label::translated() const
{
    if (translatedAt_ != translation::revision() && lookUp())
        strip.changed = true; // the renderer reads through here: it redraws the new language's text
    return shown_;
}

void Label::engineEnterTree()
{
    if (translatedAt_ != translation::revision() && lookUp()) // the language changed while it was out of the tree
    {
        changed();
        textChanged();
    }
}

void Label::engineLanguageChanged()
{
    if (lookUp()) // also when the renderer or a reader looked it up already: a RichTextLabel reveals it again
    {
        changed();
        textChanged();
    }
}

void Label::setAutoTranslate(bool on)
{
    if (on == autoTranslate_)
        return;
    autoTranslate_ = on;
    if (lookUp())
    {
        changed();
        textChanged();
    }
}

label_text::TextBox Label::textBox() const
{
    const Vector2 &origin = globalTransform().origin;
    label_text::TextBox box;
    box.text = translated();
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
    if (std::strncmp(text, buffer_, size_t(capacity_)) == 0)
    {
        textChanged(); // nothing to redraw; a RichTextLabel reveals it again
        return;
    }
    std::strncpy(buffer_, text, size_t(capacity_));
    buffer_[capacity_] = '\0';
    lookUp();
    changed();
    textChanged();
}

void Label::format(const char *fmt, ...)
{
    char text[(MAX_LENGTH > DL_RICH_TEXT_LENGTH ? MAX_LENGTH : DL_RICH_TEXT_LENGTH) + 1];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, size_t(capacity_ + 1), fmt, args); // cuts at the capacity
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
