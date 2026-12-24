// RuntimeFont: a Font made while the program runs, from a .font.json converted in
// memory, instead of one compiled into the game from a generated fonts.cpp. PC only.
// The editor draws Labels this way without building the game (docs/editor-plan.md,
// section 7.2); like RuntimeTexture (runtime_texture.h).
//
// It owns the baked glyphs and pixels, and the Font that points into them, which
// joins the list of fonts (Font::find) for as long as the RuntimeFont lives. Not
// movable: the Font points into it. Destroy it only when no node uses it.

#pragma once

#include "duality/asset_pipeline/fonts/font_converter.h"

#include <memory>
#include <string>
#include <vector>

class RuntimeFont
{
public:
    explicit RuntimeFont(BakedFont baked);
    RuntimeFont(const RuntimeFont &) = delete;
    RuntimeFont &operator=(const RuntimeFont &) = delete;

    const Font &font() const { return *font_; }

private:
    BakedFont baked_;
    std::unique_ptr<Font> font_;
};

// Every FOLDER/NAME.font.json of each folder (the engine's fonts, then the game's),
// converted. Files with errors are skipped, their messages added to `errors`.
std::vector<std::unique_ptr<RuntimeFont>> loadFontFolders(const std::vector<std::string> &folders,
                                                          std::vector<std::string> &errors);
// The same fonts converted, nothing registered (the editor converts on a worker thread).
std::vector<BakedFont> convertFontFolders(const std::vector<std::string> &folders, std::vector<std::string> &errors);
