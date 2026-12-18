#include "duality/render/textures/bitmap_palette.h"

#include "duality/core/memory/engine_limits.h"
#include "duality/platform/platform.h"

namespace {

uint16_t colours[256];
uint16_t users[256];
Color tints[ENGINE_COUNT] = {Color::white(), Color::white()};

void upload(uint8_t entry)
{
    for (Engine e : {Engine::Main, Engine::Sub})
    {
        const uint16_t c = tints[int(e)].tint(colours[entry]);
        platform::setBgPalette(e, entry / 16, entry % 16, &c, 1);
    }
}

} // namespace

namespace bitmap_palette {

bool reserved(int entry)
{
    if (entry == 0 || entry == 15 * 16 + 1) // the backdrop; the debug text's ink
        return true;
    // The label palettes' outline (2), ink (3) and markup colours (4 on: render/text/label_text.h).
    return entry < 15 * 16 && entry % 16 >= 2 && entry % 16 < 4 + DL_MARKUP_COLORS;
}

uint8_t acquire(uint16_t rgb15)
{
    rgb15 &= 0x7FFF;
    int free = -1;
    for (int i = 1; i < 256; i++)
    {
        if (reserved(i))
            continue;
        if (users[i] > 0 && colours[i] == rgb15)
        {
            users[i]++;
            return uint8_t(i);
        }
        if (users[i] == 0 && free < 0)
            free = i;
    }
    if (free < 0)
        return 0;
    colours[free] = rgb15;
    users[free] = 1;
    upload(uint8_t(free));
    return uint8_t(free);
}

void release(uint8_t entry)
{
    if (entry && users[entry] > 0)
        users[entry]--;
}

int used()
{
    int n = 0;
    for (int i = 1; i < 256; i++)
        n += !reserved(i) && users[i] > 0;
    return n;
}

uint16_t colour(uint8_t entry) { return colours[entry]; }

void setScreenTint(Engine engine, Color tint)
{
    if (tints[int(engine)].value == tint.value)
        return;
    tints[int(engine)] = Color(tint.value);
    for (int i = 1; i < 256; i++)
        if (users[i] > 0)
            upload(uint8_t(i));
}

} // namespace bitmap_palette
