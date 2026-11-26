#include "duality/tools/runtime_texture.h"

#include "duality/core/assert.h"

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
    if (art_.background)
    {
        data_.kind = TextureKind::Background;
        data_.tileCount = uint16_t(art_.tileCount);
        data_.map = art_.map.data();
    }
    // A prvalue initialises the new object directly (no copy, C++17), so the
    // Texture that joins the list is the one on the heap.
    texture_.reset(new Texture(Texture::fromData(art_.name.c_str(), data_)));
}

RuntimeTexture::~RuntimeTexture()
{
    DL_ASSERT(texture_->users(Screen::Top) == 0 && texture_->users(Screen::Bottom) == 0,
              "runtime texture '%s' destroyed while sprites use it (unload the scene first)", art_.name.c_str());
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
