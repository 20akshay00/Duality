// ArtImage: an image as the art converter reads it (art_converter.h: readAseprite, readPng),
// before it is baked into a 2D form (bakeArt) or a 3D one (texture_3d_converter.h). PC only.

#pragma once

#include "duality/render/textures/texture.h"

#include <cstdint>
#include <string>
#include <vector>

struct Rgba
{
    uint8_t r = 0, g = 0, b = 0, a = 0;
    bool operator==(const Rgba &) const = default;
};

struct ArtAnimation
{
    std::string name;
    int first = 0, count = 0; // frames of the image
    AnimationDirection direction = AnimationDirection::Forward;
};

// An image as read from a file: frames of RGBA pixels and the animations they form.
struct ArtImage
{
    int width = 0, height = 0;
    std::vector<std::vector<Rgba>> frames; // width * height pixels each, row by row
    std::vector<int> durationsMs;          // one per frame
    std::vector<ArtAnimation> animations;  // empty for a still
};

// rgb15 from 8-bit channels, rounded: 255 -> 31, 0 -> 0 (art_converter.cpp).
uint16_t toRgb15(Rgba c);
