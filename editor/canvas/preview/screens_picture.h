// ScreensPicture: the DS's two screens as the preview shows them (PreviewScene::renderScreens), for the
// Screens view and the 3D view's "Through Camera3D". Emulating a DS frame costs milliseconds, so it is
// drawn again only when what it shows may have changed: the preview or the scene beside it changed
// (PreviewScene::changes: a rebuild, a drag, an animation or particles preview playing), or the other
// view asked for a picture without the scene beside it. A change is followed by a few more frames, as
// the display model finishes some VRAM work a frame late, and every REDRAW_FRAMES frames it is drawn
// anyway, in case something changed that changes() doesn't see.

#pragma once

#include "duality/platform/pc/ds_display/display_emulator.h"

#include <cstdint>
#include <vector>

class PreviewScene;

class ScreensPicture
{
public:
    ScreensPicture();
    // Draws `preview`'s screens (with `alongside` dimmed on the other) if anything changed; true if it did.
    bool render(PreviewScene &preview, const PreviewScene *alongside = nullptr);
    // Engine e's screen, DisplayEmulator::WIDTH x HEIGHT, 0xAARRGGBB.
    const uint32_t *pixels(int engine) const { return pixels_[engine].data(); }

private:
    static constexpr int SETTLE_FRAMES = 3;
    static constexpr int REDRAW_FRAMES = 30;
    std::vector<uint32_t> pixels_[ENGINE_COUNT];
    const PreviewScene *preview_ = nullptr, *alongside_ = nullptr;
    uint64_t changes_ = 0, alongsideChanges_ = 0;
    int settle_ = 0;      // frames still drawn after a change
    int sinceDrawn_ = 0;  // frames since the last drawing
    bool drawn_ = false;
};
