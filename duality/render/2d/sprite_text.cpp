#include "duality/render/2d/sprite_text.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/core/memory/block_allocator.h"
#include "duality/core/memory/engine_limits.h"
#include "duality/render/text/font.h"

#include <cstring>
#include <initializer_list>

namespace {

// The colour pairs in use, as palettes: entry 1 (unused by glyphs), Font::EDGE, Font::INK. sprite_palettes
// and PaletteTints know a palette by its address and compare colours, so a pair stays where it is while
// used. UNUSED_ENTRY has bit 15 set, which no imported palette has: no art texture shares a slot that
// points into this table. A freed pair is reused as late as possible (nextPair), after a frame's tinted
// copies of it are gone.
constexpr int PAIRS = 64;
constexpr int COLOURS = Font::INK;
constexpr uint16_t UNUSED_ENTRY = 0x8000;
struct ColourPair
{
    uint16_t colours[COLOURS] = {};
    uint16_t users = 0;
};
ColourPair pairs[PAIRS];
int nextPair = 0;

int acquirePair(uint16_t ink, uint16_t edge)
{
    for (int i = 0; i < PAIRS; i++)
        if (pairs[i].users > 0 && pairs[i].colours[Font::INK - 1] == ink && pairs[i].colours[Font::EDGE - 1] == edge)
        {
            pairs[i].users++;
            return i;
        }
    for (int k = 0; k < PAIRS; k++)
    {
        const int i = (nextPair + k) % PAIRS;
        if (pairs[i].users > 0)
            continue;
        pairs[i].colours[0] = UNUSED_ENTRY;
        pairs[i].colours[Font::EDGE - 1] = edge;
        pairs[i].colours[Font::INK - 1] = ink;
        pairs[i].users = 1;
        nextPair = (i + 1) % PAIRS;
        return i;
    }
    DL_PANIC("WorldLabel2D: more than %d colour pairs in use", PAIRS);
}

// Hardware sprite sizes up to 64x32, fewest pixels first.
struct SpriteSize
{
    uint8_t width, height;
};
constexpr SpriteSize SIZES[] = {{8, 8},   {16, 8},  {8, 16},  {32, 8},  {16, 16},
                                {8, 32}, {32, 16}, {16, 32}, {32, 32}, {64, 32}};

// The pictures: 4bpp tiles in the hardware's order, in blocks of one 8x8 tile.
constexpr int WORDS_PER_TILE = 8;
constexpr int POOL_TILES = DL_WORLD_LABEL_KB * 1024 / (WORDS_PER_TILE * 4);
uint32_t pool[POOL_TILES * WORDS_PER_TILE];
BlockAllocator<POOL_TILES> poolTiles;

const uint16_t oneFrameTicks = 1;

TextureData emptyData()
{
    TextureData d{};
    d.format = SpriteFormat::Bpp4;
    d.width = d.height = 8;
    d.colourCount = COLOURS;
    d.frameCount = 1;
    d.frameTicks = &oneFrameTicks;
    return d;
}

} // namespace

SpriteText::SpriteText() : data_(emptyData()), texture_(Texture::fromData("(WorldLabel2D)", data_)) {}

const Texture *SpriteText::update(const label_text::TextBox &box, bool changed, Screens screens)
{
    if (changed || laidWidth_ != box.wrapWidth || laidAlign_ != box.align)
    {
        const Font *font = box.font ? box.font : Font::find(Font::DEFAULT_NAME);
        DL_ASSERT(font, "label '%s': no font, and the default font '%s' isn't in this build", box.name,
                  Font::DEFAULT_NAME);
        draw(box, *font);
    }
    if (empty_)
    {
        release();
        laidWidth_ = int16_t(box.wrapWidth); // laid out, and found empty: not again until it changes
        return nullptr;
    }
    const uint16_t ink = box.ink.value & 0x7FFF, edge = box.edge.value & 0x7FFF;
    if (colourPair_ >= 0)
    {
        const uint16_t *held = pairs[colourPair_].colours;
        if (heldScreens_ != screens || held[Font::INK - 1] != ink || held[Font::EDGE - 1] != edge)
            releaseTexture();
    }
    if (colourPair_ < 0)
    {
        colourPair_ = int8_t(acquirePair(ink, edge));
        data_.palette = pairs[colourPair_].colours;
        heldScreens_ = screens;
        for (Engine engine : {Engine::Main, Engine::Sub})
            if (includes(screens, engine))
                texture_.acquire(engine);
    }
    return &texture_;
}

void SpriteText::release()
{
    releaseTexture(); // first: it drops the writes still queued from the picture
    if (firstBlock_ >= 0)
        poolTiles.free(firstBlock_);
    firstBlock_ = -1;
    laidWidth_ = -1;
}

void SpriteText::releaseTexture()
{
    if (colourPair_ < 0)
        return;
    for (Engine engine : {Engine::Main, Engine::Sub})
        if (includes(heldScreens_, engine))
            texture_.release(engine);
    pairs[colourPair_].users--; // after the slots that point at it
    colourPair_ = -1;
}

void SpriteText::draw(const label_text::TextBox &box, const Font &font)
{
    laidWidth_ = int16_t(box.wrapWidth);
    laidAlign_ = box.align;
    text_lines::TextLines lines;
    text_lines::layOut(box.text, font, box.wrapWidth, box.align, box.lineSpacing, text_lines::IGNORE_INKS, lines,
                       box.name);
    empty_ = lines.width == 0;
    if (empty_)
        return; // update() releases
    int8_t rise, drop;
    label_text::measureOverhang(box.text, font, rise, drop);
    const int textHeight = (lines.count - 1) * lines.lineHeight + font.lineHeight();
    const int height = rise + textHeight + drop;
    if ((lines.width > MAX_WIDTH || height > MAX_HEIGHT || lines.cut) && !cutLogged_)
    {
        cutLogged_ = true;
        debug::log("label '%s': its text is %dx%d pixels, larger than a WorldLabel2D's %dx%d; the rest isn't shown",
                   box.name, int(lines.width), height, MAX_WIDTH, MAX_HEIGHT);
    }
    SpriteSize size = {MAX_WIDTH, MAX_HEIGHT};
    for (const SpriteSize &fits : SIZES)
        if (fits.width >= lines.width && fits.height >= height)
        {
            size = fits;
            break;
        }

    const int tiles = size.width * size.height / 64;
    const bool resized = firstBlock_ < 0 || size.width != texture_.width() || size.height != texture_.height();
    if (resized)
    {
        releaseTexture(); // update() takes sprite memory of the new size
        if (firstBlock_ >= 0)
            poolTiles.free(firstBlock_);
        firstBlock_ = int16_t(poolTiles.allocate(tiles));
        DL_ASSERT(firstBlock_ >= 0, "label '%s': the WorldLabel2Ds' pictures need more than %d KB "
                  "(Project Settings > Engine limits > World label memory)", box.name, DL_WORLD_LABEL_KB);
        data_.tiles = reinterpret_cast<const uint8_t *>(pool + firstBlock_ * WORDS_PER_TILE);
        data_.width = size.width;
        data_.height = size.height;
        texture_.setSize(size.width, size.height);
    }
    uint32_t *picture = pool + firstBlock_ * WORDS_PER_TILE;
    std::memset(picture, 0, size_t(tiles * WORDS_PER_TILE) * sizeof(uint32_t));
    label_text::drawLines(box.text, font, lines, picture, size.width / 8, size.height / 8, -lines.minX, rise, 0,
                          INT32_MAX);
    if (!resized)
        texture_.tilesChanged();

    // With a width, layOut's lines run from 0 to it: moved so that the alignment is about the position.
    const int shift = box.align == Align::Left ? 0 : box.align == Align::Right ? -box.wrapWidth : -box.wrapWidth / 2;
    centreX_ = int16_t(shift + lines.minX + size.width / 2);
    centreY_ = int16_t(size.height / 2 - rise - textHeight / 2);
}
