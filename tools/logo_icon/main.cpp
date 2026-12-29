// logo_icon: writes the duality logo (editor/widgets/editor_logo.h) as a Windows icon file, for the
// editor's exe (editor.mk builds it into the program with windres, so Explorer and a pinned
// taskbar shortcut show the logo). The sizes Windows asks for, each a PNG inside the .ico.
//
// With --png, one size as a PNG (dlreceive's art: dsi_link/receive/make_art.py).
//
//     logo_icon OUT.ico
//     logo_icon --png SIZE OUT.png

#include "editor/widgets/editor_logo.h"
#include "third_party/lodepng/lodepng.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
    if (argc == 4 && std::string(argv[1]) == "--png")
    {
        const int size = std::atoi(argv[2]);
        if (size <= 0)
        {
            std::fprintf(stderr, "logo_icon: SIZE is a number of pixels\n");
            return 2;
        }
        if (const unsigned error = lodepng::encode(argv[3], editor_logo::render(size), unsigned(size), unsigned(size)))
        {
            std::fprintf(stderr, "logo_icon: %s\n", lodepng_error_text(error));
            return 1;
        }
        return 0;
    }
    if (argc != 2)
    {
        std::fprintf(stderr, "usage: logo_icon OUT.ico | logo_icon --png SIZE OUT.png\n");
        return 2;
    }
    const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 256};
    std::vector<std::vector<unsigned char>> images;
    for (int size : sizes)
    {
        std::vector<unsigned char> png;
        if (const unsigned error = lodepng::encode(png, editor_logo::render(size), unsigned(size), unsigned(size)))
        {
            std::fprintf(stderr, "logo_icon: %s\n", lodepng_error_text(error));
            return 1;
        }
        images.push_back(std::move(png));
    }

    // ICONDIR (6 bytes), an ICONDIRENTRY (16 bytes) per image, then the images; little-endian.
    std::vector<unsigned char> ico;
    auto u16 = [&](unsigned v) { ico.insert(ico.end(), {uint8_t(v), uint8_t(v >> 8)}); };
    auto u32 = [&](uint32_t v) { ico.insert(ico.end(), {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}); };
    const unsigned count = unsigned(images.size());
    u16(0);
    u16(1); // an icon
    u16(count);
    uint32_t offset = 6 + 16 * count;
    for (unsigned i = 0; i < count; i++)
    {
        const int size = sizes[i];
        ico.push_back(uint8_t(size >= 256 ? 0 : size)); // 0 means 256
        ico.push_back(uint8_t(size >= 256 ? 0 : size));
        ico.push_back(0); // no palette
        ico.push_back(0);
        u16(1);  // colour planes
        u16(32); // bits per pixel
        u32(uint32_t(images[i].size()));
        u32(offset);
        offset += uint32_t(images[i].size());
    }
    for (const auto &png : images)
        ico.insert(ico.end(), png.begin(), png.end());

    std::FILE *f = std::fopen(argv[1], "wb");
    if (!f || std::fwrite(ico.data(), 1, ico.size(), f) != ico.size())
    {
        std::fprintf(stderr, "logo_icon: can't write %s\n", argv[1]);
        if (f)
            std::fclose(f);
        return 1;
    }
    std::fclose(f);
    return 0;
}
