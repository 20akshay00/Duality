#include "duality/render/textures/canvas_texture.h"

#include "duality/core/assert.h"
#include "duality/render/textures/bitmap_palette.h"

#include <algorithm>
#include <cstring>

CanvasTexture::CanvasTexture(const char *name, int width, int height, uint8_t *pixels)
    : width_(width), height_(height), pixels_(pixels), texture_(Texture::canvas(name, width, height, pixels))
{
    DL_ASSERT(width > 0 && height > 0 && width <= 256 && height <= 256, "canvas '%s': %dx%d (at most 256 x 256)", name,
              width, height);
}

CanvasTexture::~CanvasTexture()
{
    for (int i = 0; i < 256; i++)
        if (held_[i])
            bitmap_palette::release(uint8_t(i));
}

uint8_t CanvasTexture::entryFor(Color color)
{
    if (color.alpha == 0)
        return 0;
    for (int i = 1; i < 256; i++) // one it holds already
        if (held_[i] && bitmap_palette::colour(uint8_t(i)) == (color.value & 0x7FFF))
            return uint8_t(i);
    const uint8_t e = bitmap_palette::acquire(color.value);
    if (e && !held_[e])
        held_[e] = true;
    else if (e)
        bitmap_palette::release(e); // held already (another colour mapped to it)
    return e;
}

void CanvasTexture::clear()
{
    std::memset(pixels_, 0, size_t(width_) * size_t(height_));
    for (int i = 0; i < 256; i++)
        if (held_[i])
        {
            bitmap_palette::release(uint8_t(i));
            held_[i] = false;
        }
    texture_.markDrawn(0, height_);
}

void CanvasTexture::span(int x0, int x1, int y, uint8_t entry)
{
    if (y < 0 || y >= height_)
        return;
    x0 = std::max(x0, 0);
    x1 = std::min(x1, width_);
    if (x0 >= x1)
        return;
    std::memset(pixels_ + y * width_ + x0, entry, size_t(x1 - x0));
    texture_.markDrawn(y, y + 1);
}

void CanvasTexture::set(int x, int y, Color color) { span(x, x + 1, y, entryFor(color)); }

Color CanvasTexture::get(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
        return Color(0, 0);
    const uint8_t e = pixels_[y * width_ + x];
    return e ? Color(bitmap_palette::colour(e)) : Color(0, 0);
}

void CanvasTexture::fill(int x, int y, int w, int h, Color color)
{
    const uint8_t e = entryFor(color);
    for (int row = y; row < y + h; row++)
        span(x, x + w, row, e);
}

void CanvasTexture::circle(int cx, int cy, int radius, Color color, bool filled)
{
    const uint8_t e = entryFor(color);
    const int r2 = radius * radius;
    for (int dy = -radius; dy <= radius; dy++)
    {
        int half = 0; // the widest dx with dx^2 + dy^2 <= r^2
        while ((half + 1) * (half + 1) + dy * dy <= r2)
            half++;
        if (filled)
            span(cx - half, cx + half + 1, cy + dy, e);
        else
        {
            int inner = 0; // the ring's inside: one pixel narrower
            while ((inner + 1) * (inner + 1) + dy * dy <= (radius - 1) * (radius - 1))
                inner++;
            if (std::abs(dy) >= radius)
                inner = -1;
            span(cx - half, cx - inner, cy + dy, e);
            span(cx + inner + 1, cx + half + 1, cy + dy, e);
        }
    }
}

// Bresenham's line, each point a disc of the thickness.
void CanvasTexture::line(int x0, int y0, int x1, int y1, Color color, int thickness)
{
    const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    const int radius = std::max(0, (thickness - 1) / 2);
    for (;;)
    {
        if (radius == 0)
            set(x0, y0, color);
        else
            circle(x0, y0, radius, color);
        if (x0 == x1 && y0 == y1)
            break;
        const int e2 = 2 * err;
        if (e2 >= dy)
        {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}
