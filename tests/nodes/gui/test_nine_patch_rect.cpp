// NinePatchRect (nodes/gui/nine_patch_rect.h): the renderer draws one hardware sprite per piece,
// covering its box (rounded to multiples of 8), unturned and unscaled.

#include "duality/nodes/gui/nine_patch_rect.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

#include <vector>

namespace {

NinePatchData makePatch()
{
    NinePatchData patch{16, 16, 16, 16, 0, {}};
    int block = 0;
    for (int i = 0; i < NINE_PATCH_PIECES; i++)
    {
        int w, h;
        nine_patch::pieceSize(i, 16, 16, 16, 16, w, h);
        patch.pieces[i] = {uint8_t(w), uint8_t(h), uint16_t(block)};
        block += w ? spriteBlocks(w, h, SpriteFormat::Bpp4) : 0;
    }
    patch.blocks = uint16_t(block);
    return patch;
}

const NinePatchData PATCH = makePatch();
const uint16_t PALETTE[1] = {0x7FFF};
const std::vector<uint8_t> TILES(size_t(PATCH.blocks) * SPRITE_BLOCK_BYTES, 0x11);
uint16_t TICKS[NINE_PATCH_PIECES] = {};
const TextureData DATA{SpriteFormat::Bpp4, 48, 48, 1, NINE_PATCH_PIECES, PALETTE, TILES.data(), TICKS, 0, nullptr,
                       TextureKind::NinePatch, 0, nullptr, nullptr, 0, nullptr, &PATCH};
Texture box = Texture::fromData("nine_patch_box", DATA);

struct Scene
{
    SceneTree tree;
    Node2D root;
    NinePatchRect panel;
    ScreenLayout layout;
    Renderer renderer;
    DisplayState display;

    Scene()
    {
        panel.position = {128, 96};
        panel.size = {245, 60}; // drawn 240 x 56
        panel.setTexture(&box);
        root.addChild(panel);
        tree.setRoot(root);
        tree.propagate();
    }
    ~Scene() { tree.unload(); }

    void frame()
    {
        tree.propagate();
        renderer.build(root, layout, display);
    }
};

// Each pixel of the top screen: how many sprites cover it.
std::vector<int> coverage(const ScreenState &screen)
{
    std::vector<int> covered(256 * 192, 0);
    for (int i = 0; i < screen.spriteCount; i++)
    {
        const OamEntry &e = screen.sprites[i];
        for (int y = e.y; y < e.y + e.height; y++)
            for (int x = e.x; x < e.x + e.width; x++)
                if (x >= 0 && x < 256 && y >= 0 && y < 192)
                    covered[size_t(y * 256 + x)]++;
    }
    return covered;
}

bool coversOnlyTheBox(const ScreenState &screen, int left, int top, int width, int height)
{
    const std::vector<int> covered = coverage(screen);
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++)
        {
            const bool inside = x >= left && x < left + width && y >= top && y < top + height;
            if (covered[size_t(y * 256 + x)] != (inside ? 1 : 0))
                return false;
        }
    return true;
}

} // namespace

TEST(nine_patch_rect_draws_a_sprite_per_piece)
{
    Scene s;
    CHECK(s.panel.drawnWidth() == 240 && s.panel.drawnHeight() == 56);
    s.frame();
    const ScreenState &top = s.display[Engine::Main];
    // 4 corners, 7 + 7 edge pieces, 16 + 8 down each side (2 + 2), the centre rows 16 and 8 high
    // (each 208 = 6 x 32 + 16: 7 + 7).
    CHECK(top.spriteCount == 4 + 14 + 4 + 14);
    CHECK(coversOnlyTheBox(top, 128 - 120, 96 - 28, 240, 56));
    bool tilesMatch = true;
    const TileHandle first = box.tiles(Engine::Main);
    for (int i = 0; i < top.spriteCount; i++)
    {
        const OamEntry &e = top.sprites[i];
        bool found = false;
        for (const NinePatchPiece &p : PATCH.pieces)
            found = found || (p.width == e.width && p.height == e.height && e.tiles.value == first.value + p.block);
        tilesMatch = tilesMatch && found && e.matrix == -1;
    }
    CHECK(tilesMatch);
}

TEST(nine_patch_rect_ignores_scale_and_rotation)
{
    Scene s;
    s.panel.scale = {2, 2};
    s.panel.rotation = 1;
    s.frame();
    CHECK(coversOnlyTheBox(s.display[Engine::Main], 8, 68, 240, 56));
}
