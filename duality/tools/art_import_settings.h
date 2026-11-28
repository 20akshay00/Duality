// Import settings: per-image options for the art converter, in a file beside the image
// with the same name and ".import.json" (Godot's .import files). PC only. docs/art.html,
// section 11.
//
//     art/ui/health.png
//     art/ui/health.import.json    { "progressFrames": 17, "fill": "LeftToRight" }
//
// progressFrames   the image is a full progress bar: the converter cuts it into this many
//                  fill levels, frame 0 empty and the last full, for a TextureProgressBar
//                  (the asset stays one image; the frames are generated). 2 to 64.
// fill             the direction it fills: LeftToRight (default), RightToLeft,
//                  TopToBottom, BottomToTop.
// cycles           palette animation: runs of colours that turn round, each a list of the
//                  image's colours in the order they travel and how many steps a second:
//                      "cycles": [ { "colors": ["#1040a0", "#2060c0", "#4080e0"], "fps": 8 } ]
//                  Every pixel of the first colour shows the second's, and so on (the last the
//                  first's), stepping `fps` times a second: water flowing, lights running. The
//                  colours must be in the image (compared at the DS's 5 bits a channel).
//
// The levels are measured over the image's opaque part along the fill direction (padding
// around the bar doesn't count). A missing file means no options; an unknown key is an
// error, so a typo isn't silently ignored.

#pragma once

#include "duality/tools/art_converter.h"

#include <string>
#include <vector>

enum class ProgressFill
{
    LeftToRight,
    RightToLeft,
    TopToBottom,
    BottomToTop,
};

struct ArtCycle
{
    std::vector<uint16_t> colors; // rgb15, in the order they travel
    int fps = 8;                  // steps per second, 1..60
};

struct ArtImportSettings
{
    int progressFrames = 0; // 0: not a progress bar
    ProgressFill fill = ProgressFill::LeftToRight;
    std::vector<ArtCycle> cycles;
};

// The cycles' colours as palette entries of a baked image (BakedArt::cycles). False, with
// errors, if a colour isn't in its palette.
bool applyCycles(const ArtImportSettings &settings, const std::string &path, BakedArt &art,
                 std::vector<std::string> &errors);

constexpr int MAX_PROGRESS_FRAMES = 64;

// "art/ui/health.png" -> "art/ui/health.import.json".
std::string importSettingsPath(const std::string &imagePath);

// The settings for an image (defaults if it has no file). False, with errors as
// "path: error: ...", if the file isn't valid.
bool readImportSettings(const std::string &imagePath, ArtImportSettings &out, std::vector<std::string> &errors);
bool parseImportSettings(const std::string &text, const std::string &path, ArtImportSettings &out,
                         std::vector<std::string> &errors);

// The settings applied to an image as read: for progressFrames, its one frame becomes the
// fill levels. False, with errors, if the image can't take them (several frames, nothing opaque).
bool applyImportSettings(const ArtImportSettings &settings, const std::string &path, ArtImage &image,
                         std::vector<std::string> &errors);
