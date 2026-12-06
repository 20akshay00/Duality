// RuntimeTexture: a Texture made while the program runs, from art converted in
// memory, instead of one compiled into the game from a generated art.cpp. PC only.
// The editor shows a game's art this way without building the game (docs/editor-plan.md,
// section 7.2); it could also let the PC host reload art that changed.
//
//     std::vector<std::string> errors, warnings;
//     std::vector<std::unique_ptr<RuntimeTexture>> art = loadArtFolder("art", errors, warnings);
//     Texture *robot = Texture::find("characters/robot"); // as with compiled art
//
// It owns the baked pixels, palette, frame times and animations, and the Texture
// that points into them, which joins the list of textures (Texture::find) for as
// long as the RuntimeTexture lives. Not movable: the Texture points into it.
//
// Destroy it only when no node uses its Texture (unload the scene first): it
// panics otherwise. A compiled texture of the same name would be a duplicate
// (registry::verify reports it), so a program uses one or the other.

#pragma once

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/render/textures/texture.h"

#include <memory>
#include <string>
#include <vector>

class RuntimeTexture
{
public:
    explicit RuntimeTexture(BakedArt art);
    ~RuntimeTexture();
    RuntimeTexture(const RuntimeTexture &) = delete;
    RuntimeTexture &operator=(const RuntimeTexture &) = delete;

    Texture &texture() { return *texture_; }
    const BakedArt &art() const { return art_; }

private:
    BakedArt art_;                             // owns the pixels, palette, map
    std::vector<uint16_t> frameTicks_;         // TextureData wants uint16_t
    std::vector<TextureAnimation> animations_; // names point into art_.animations
    std::vector<PaletteCycle> cycles_;         // entries point into art_.cycles
    TextureData data_;
    Texture3DData data3D_{};                   // the 3D form's view, pointing into art_.texture3D
    std::unique_ptr<Texture> texture_;
};

// Art standing in for a texture this program can't make (one drawn by game code, which
// the editor doesn't run): `width` x `height` (a legal sprite size, Texture::isLegalSize),
// a pink frame with stripes. False, leaving `out` alone, for any other size.
bool placeholderArt(const std::string &name, int width, int height, BakedArt &out);

// Every art file under `root` (findArtFiles), converted and made a RuntimeTexture.
// Files with errors are skipped, their messages added to `errors`.
std::vector<std::unique_ptr<RuntimeTexture>> loadArtFolder(const std::string &root, std::vector<std::string> &errors,
                                                           std::vector<std::string> &warnings);
