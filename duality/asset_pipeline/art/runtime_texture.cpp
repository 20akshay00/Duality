#include "duality/asset_pipeline/art/runtime_texture.h"

#include "duality/core/assert.h"
#include "duality/core/color.h"

RuntimeTexture::RuntimeTexture(BakedArt art) : art_(std::move(art))
{
    for (int ticks : art_.frameTicks)
        frameTicks_.push_back(uint16_t(ticks));
    for (const ArtAnimation &a : art_.animations)
        animations_.push_back({a.name.c_str(), uint16_t(a.first), uint16_t(a.count), a.direction});

    // The same TextureData that artToCpp writes into art.cpp, pointing into this object.
    data_.format = art_.format;
    data_.width = uint16_t(art_.width);
    data_.height = uint16_t(art_.height);
    data_.colourCount = uint8_t(art_.palette.size());
    data_.frameCount = uint16_t(art_.frameCount);
    data_.palette = art_.palette.data();
    data_.tiles = art_.tiles.data();
    data_.frameTicks = frameTicks_.data();
    data_.animationCount = uint16_t(animations_.size());
    data_.animations = animations_.empty() ? nullptr : animations_.data();
    if (art_.bitmap)
        data_.kind = TextureKind::Bitmap;
    else if (art_.background)
    {
        data_.kind = TextureKind::Background;
        data_.tileCount = uint16_t(art_.tileCount);
        data_.map = art_.map.data();
    }
    if (art_.ninePatch)
    {
        data_.kind = TextureKind::NinePatch;
        data_.ninePatch = &*art_.ninePatch;
    }
    if (!art_.has2D)
    {
        data_.kind = TextureKind::Only3D;
        data_.palette = nullptr;
        data_.tiles = nullptr;
    }
    if (art_.texture3D)
    {
        data3D_ = art_.texture3D->data();
        data_.texture3D = &data3D_;
    }
    for (const BakedCycle &c : art_.cycles)
        cycles_.push_back({c.entries.data(), uint8_t(c.entries.size()), uint8_t(c.ticks)});
    data_.cycles = cycles_.empty() ? nullptr : cycles_.data();
    data_.cycleCount = uint8_t(cycles_.size());
    // A prvalue initialises the new object directly (no copy, C++17), so the
    // Texture that joins the list is the one on the heap.
    texture_.reset(new Texture(Texture::fromData(art_.name.c_str(), data_)));
}

RuntimeTexture::~RuntimeTexture()
{
    DL_ASSERT(texture_->users(Engine::Main) == 0 && texture_->users(Engine::Sub) == 0,
              "runtime texture '%s' destroyed while sprites use it (unload the scene first)", art_.name.c_str());
}

bool placeholderArt(const std::string &name, int width, int height, BakedArt &out)
{
    if (!Texture::isLegalSize(width, height))
        return false;
    BakedArt art;
    art.name = name;
    art.width = art.artWidth = width;
    art.height = art.artHeight = height;
    art.format = SpriteFormat::Bpp8;
    art.palette = {rgb15(31, 9, 20), rgb15(16, 4, 10)}; // 1: the frame, 2: the stripes
    art.frameCount = 1;
    art.frameTicks = {1};
    std::vector<uint8_t> rows(size_t(width) * size_t(height), 0);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            const bool edge = x == 0 || y == 0 || x == width - 1 || y == height - 1;
            rows[size_t(y * width + x)] = edge ? 1 : ((x + y) / 2) % 3 == 0 ? 2 : 0;
        }
    art.tiles.resize(rows.size());
    Texture::toTiles(rows.data(), art.tiles.data(), width, height);
    out = std::move(art);
    return true;
}

std::vector<std::unique_ptr<RuntimeTexture>> loadArtFolder(const std::string &root, std::vector<std::string> &errors,
                                                           std::vector<std::string> &warnings)
{
    std::vector<std::unique_ptr<RuntimeTexture>> out;
    for (const std::string &path : findArtFiles(root))
    {
        BakedArt art;
        if (convertArtFile(root, path, art, errors, warnings))
            out.push_back(std::make_unique<RuntimeTexture>(std::move(art)));
    }
    return out;
}
