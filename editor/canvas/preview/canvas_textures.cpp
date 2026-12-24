#include "editor/canvas/preview/canvas_textures.h"

#include <cstdio>

namespace {

constexpr uint64_t KEEP_FRAMES = 600; // about ten seconds unused

std::string pointerKey(const char *kind, const void *p, int n = 0)
{
    char key[64];
    std::snprintf(key, sizeof key, "%s:%p:%d", kind, p, n);
    return key;
}

} // namespace

SDL_Texture *CanvasTextures::upload(const PixelImage &image)
{
    if (image.width <= 0 || image.height <= 0)
        return nullptr;
    SDL_Texture *t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, image.width,
                                       image.height);
    if (!t)
        return nullptr;
    SDL_UpdateTexture(t, nullptr, image.pixels.data(), image.width * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST); // pixel art: no smoothing when zoomed
    return t;
}

CanvasTextures::Entry *CanvasTextures::find(const std::string &key)
{
    auto it = entries_.find(key);
    if (it == entries_.end())
        return nullptr;
    it->second.lastUsed = frame_;
    return &it->second;
}

SDL_Texture *CanvasTextures::frame(const Texture &texture, int frame, const uint16_t *sharedPalette)
{
    const std::string key = pointerKey("frame", &texture, frame);
    if (Entry *e = find(key))
        return e->texture;
    const PixelImage image = texturePixels(texture, frame, sharedPalette);
    Entry &e = entries_[key];
    e = {upload(image), image.width, image.height, frame_};
    return e.texture;
}

SDL_Texture *CanvasTextures::tileMap(const TileMapData &map)
{
    const std::string key = pointerKey("map", &map);
    if (Entry *e = find(key))
        return e->texture;
    const PixelImage image = tileMapPixels(map);
    Entry &e = entries_[key];
    e = {upload(image), image.width, image.height, frame_};
    return e.texture;
}

SDL_Texture *CanvasTextures::text(const Font &font, const char *text, uint16_t ink, uint16_t edge, int &width,
                                  int &height)
{
    char head[64];
    std::snprintf(head, sizeof head, "text:%p:%04x:%04x:", static_cast<const void *>(&font), ink, edge);
    const std::string key = head + std::string(text);
    if (Entry *e = find(key))
    {
        width = e->width;
        height = e->height;
        return e->texture;
    }
    const PixelImage image = textPixels(font, text, ink, edge);
    Entry &e = entries_[key];
    e = {upload(image), image.width, image.height, frame_};
    width = e.width;
    height = e.height;
    return e.texture;
}

SDL_Texture *CanvasTextures::screen(int index, const uint32_t *pixels, int width, int height, bool update)
{
    SDL_Texture *&t = screens_[index];
    if (!t)
    {
        t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (!t)
            return nullptr;
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
        update = true;
    }
    if (update)
        SDL_UpdateTexture(t, nullptr, pixels, width * 4);
    return t;
}

SDL_Texture *CanvasTextures::view3D(int slot, const uint32_t *pixels, int width, int height, bool update)
{
    View3DTexture &v = views3D_[slot];
    if (v.texture && (width != v.width || height != v.height))
    {
        SDL_DestroyTexture(v.texture);
        v.texture = nullptr;
    }
    if (!v.texture)
    {
        // Static, though it changes while orbiting: SDL_UpdateTexture on a static texture measured
        // 0.3 to 0.8 ms for 1280 x 720 to 1600 x 940 against 1.9 to 3.2 ms on a streaming one (Direct3D 11).
        v.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
        if (!v.texture)
            return nullptr;
        SDL_SetTextureScaleMode(v.texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(v.texture, SDL_BLENDMODE_BLEND);
        v.width = width;
        v.height = height;
        update = true;
    }
    if (update)
        SDL_UpdateTexture(v.texture, nullptr, pixels, width * 4);
    return v.texture;
}

void CanvasTextures::endFrame()
{
    frame_++;
    for (auto it = entries_.begin(); it != entries_.end();)
        if (frame_ - it->second.lastUsed > KEEP_FRAMES)
        {
            if (it->second.texture)
                SDL_DestroyTexture(it->second.texture);
            it = entries_.erase(it);
        }
        else
            ++it;
}

void CanvasTextures::clear()
{
    for (auto &[key, e] : entries_)
        if (e.texture)
            SDL_DestroyTexture(e.texture);
    entries_.clear();
    for (SDL_Texture *&t : screens_)
        if (t)
        {
            SDL_DestroyTexture(t);
            t = nullptr;
        }
    for (View3DTexture &v : views3D_)
        if (v.texture)
        {
            SDL_DestroyTexture(v.texture);
            v.texture = nullptr;
        }
}
