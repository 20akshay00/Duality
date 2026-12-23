// CanvasTextures: the GPU textures the canvas draws with, made from the engine's art
// (texture_pixels.h) the first time each is needed and kept while they're used: a
// texture's frame, a whole tile map layer, a label's text, the two DS screens.
//
// Keys are the engine objects' addresses, which a reload of the project's assets can
// reuse for something else: clear() then (ProjectAssets::load is followed by one).
// Entries not drawn for a while are dropped (labels change text as you type).

#pragma once

#include "duality/asset_pipeline/art/texture_pixels.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <string>

class CanvasTextures
{
public:
    explicit CanvasTextures(SDL_Renderer *renderer) : renderer_(renderer) {}
    ~CanvasTextures() { clear(); }
    CanvasTextures(const CanvasTextures &) = delete;
    CanvasTextures &operator=(const CanvasTextures &) = delete;

    // nullptr if it can't be made (an empty image).
    SDL_Texture *frame(const Texture &texture, int frame, const uint16_t *sharedPalette);
    SDL_Texture *tileMap(const TileMapData &map);
    SDL_Texture *text(const Font &font, const char *text, uint16_t ink, uint16_t edge, int &width, int &height);
    // A streaming texture of WIDTH x HEIGHT (the screens view). `update`: copy `pixels` in (they changed).
    SDL_Texture *screen(int index, const uint32_t *pixels, int width, int height, bool update);
    // A 3D picture (view_3d_renderer.h), see-through where nothing was drawn; remade when its size
    // changes. `update`: copy `pixels` in (they changed). Slots: VIEW_3D_CANVAS, VIEW_3D_MODEL_PREVIEW.
    static constexpr int VIEW_3D_CANVAS = 0, VIEW_3D_MODEL_PREVIEW = 1;
    SDL_Texture *view3D(int slot, const uint32_t *pixels, int width, int height, bool update);

    void endFrame(); // drops what hasn't been used for a while
    void clear();

private:
    struct Entry
    {
        SDL_Texture *texture = nullptr;
        int width = 0, height = 0;
        uint64_t lastUsed = 0;
    };
    SDL_Texture *upload(const PixelImage &image);
    Entry *find(const std::string &key);

    SDL_Renderer *renderer_;
    std::map<std::string, Entry> entries_;
    SDL_Texture *screens_[2] = {};
    struct View3DTexture
    {
        SDL_Texture *texture = nullptr;
        int width = 0, height = 0;
    };
    View3DTexture views3D_[2];
    uint64_t frame_ = 0;
};
