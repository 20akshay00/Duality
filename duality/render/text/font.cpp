#include "duality/render/text/font.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"

namespace {
// The list of all fonts. constinit: valid before any font's constructor runs.
constinit Font *fontList = nullptr;
} // namespace

Font::Font(const char *name, int lineHeight, int firstChar, int glyphCount, const FontGlyph *glyphs,
           const uint8_t *pixels)
    : name_(name), id_(core::hashName(name)), next_(fontList), lineHeight_(lineHeight), firstChar_(firstChar),
      glyphCount_(glyphCount), glyphs_(glyphs), pixels_(pixels)
{
    fontList = this;
}

Font::~Font()
{
    for (Font **link = &fontList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

const Font *Font::first() { return fontList; }

const Font *Font::find(uint32_t id)
{
    for (const Font *f = fontList; f; f = f->next_)
        if (f->id_ == id)
            return f;
    return nullptr;
}

const Font *Font::find(const char *name) { return find(core::hashName(name)); }

const FontGlyph &Font::glyph(int c) const
{
    if (c < firstChar_ || c >= firstChar_ + glyphCount_)
        c = '?';
    DL_ASSERT(c >= firstChar_ && c < firstChar_ + glyphCount_, "font '%s' has no '?'", name_);
    return glyphs_[c - firstChar_];
}
