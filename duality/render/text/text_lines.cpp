#include "duality/render/text/text_lines.h"

#include "duality/core/assert.h"
#include "duality/render/text/font.h"
#include "duality/render/text/markup_codes.h"

#include <cstring>

namespace text_lines {

namespace {

void addInk(TextLines &out, uint16_t rgb, int maxInks, const char *name)
{
    if (maxInks == IGNORE_INKS || inkIndex(out, rgb) >= 0)
        return;
    DL_ASSERT(out.inkCount < maxInks, "RichTextLabel '%s': more than %d markup colours "
              "(Project Settings > Engine limits > Markup colours)", name, maxInks);
    out.inks[out.inkCount++] = rgb;
}

// Starts a line at byte `start`; false if there is no room for one more.
bool addLine(TextLines &out, int start)
{
    if (out.count == MAX_LINES)
    {
        out.cut = true;
        out.end = uint16_t(start);
        return false;
    }
    out.start[out.count++] = uint16_t(start);
    return true;
}

} // namespace

void layOut(const char *text, const Font &font, int wrapWidth, Align align, int lineSpacing, int maxInks,
            TextLines &out, const char *name)
{
    out = TextLines{};
    out.lineHeight = int16_t(font.lineHeight() + lineSpacing);

    // Where the lines start.
    addLine(out, 0);
    int pen = 0, lastSpace = -1; // the last space on this line (a place to break)
    for (int i = 0; text[i]; i++)
    {
        const char c = text[i];
        if (const int n = markup::codeLength(text + i))
        {
            if (c == markup::COLOR)
                addInk(out, markup::colorOf(text + i), maxInks, name);
            i += n - 1;
            continue;
        }
        if (c == '\n')
        {
            if (!addLine(out, i + 1))
                break;
            pen = 0;
            lastSpace = -1;
            continue;
        }
        const int advance = font.glyph(uint8_t(c)).advance;
        if (wrapWidth > 0 && c != ' ' && pen > 0 && pen + advance > wrapWidth)
        {
            if (lastSpace >= 0) // the word moves down: lay it out again from its start
            {
                i = lastSpace;
                if (!addLine(out, i + 1))
                    break;
                pen = 0;
                lastSpace = -1;
                continue;
            }
            if (!addLine(out, i)) // a word wider than the line: broken where it reaches the edge
                break;
            pen = 0;
        }
        if (c == ' ')
            lastSpace = i;
        pen += advance;
    }
    if (!out.cut)
        out.end = uint16_t(std::strlen(text));

    // Each line's alignment, and the ink's extent.
    int minX = 0, maxX = 0;
    bool any = false;
    for (int l = 0; l < out.count; l++)
    {
        const int from = out.start[l];
        const int to = l + 1 < out.count ? out.start[l + 1] : out.end;
        // The line's width: up to its last character that isn't a space.
        int advanceSum = 0, contentWidth = 0;
        for (int i = from; i < to; i++)
        {
            if (const int n = markup::codeLength(text + i))
            {
                i += n - 1;
                continue;
            }
            if (text[i] == '\n')
                break;
            advanceSum += font.glyph(uint8_t(text[i])).advance;
            if (text[i] != ' ')
                contentWidth = advanceSum;
        }
        const int room = wrapWidth > 0 ? wrapWidth : 0;
        const int penX = align == Align::Left    ? 0
                         : align == Align::Right ? room - contentWidth
                                                 : (room - contentWidth) / 2;
        out.penX[l] = int16_t(penX);
        int x = penX;
        for (int i = from; i < to; i++)
        {
            if (const int n = markup::codeLength(text + i))
            {
                i += n - 1;
                continue;
            }
            if (text[i] == '\n')
                break;
            const FontGlyph &g = font.glyph(uint8_t(text[i]));
            if (g.width > 0)
            {
                const int left = x + g.x, right = x + g.x + g.width;
                minX = any && minX < left ? minX : left;
                maxX = any && maxX > right ? maxX : right;
                any = true;
            }
            x += g.advance;
        }
    }
    out.minX = int16_t(minX);
    out.width = int16_t(any ? maxX - minX : 0);
}

int inkIndex(const TextLines &lines, uint16_t rgb15)
{
    for (int i = 0; i < lines.inkCount; i++)
        if (lines.inks[i] == rgb15)
            return i;
    return -1;
}

} // namespace text_lines
