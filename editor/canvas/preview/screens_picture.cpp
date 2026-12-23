#include "editor/canvas/preview/screens_picture.h"

#include "editor/canvas/preview/preview_scene.h"

ScreensPicture::ScreensPicture()
{
    for (std::vector<uint32_t> &p : pixels_)
        p.assign(size_t(DisplayEmulator::WIDTH) * size_t(DisplayEmulator::HEIGHT), 0);
}

bool ScreensPicture::render(PreviewScene &preview, const PreviewScene *alongside)
{
    const uint64_t alongsideChanges = alongside ? alongside->changes() : 0;
    const bool changed = !drawn_ || &preview != preview_ || preview.changes() != changes_ || alongside != alongside_ ||
                         alongsideChanges != alongsideChanges_;
    if (changed)
        settle_ = SETTLE_FRAMES;
    if (!changed && settle_ == 0 && ++sinceDrawn_ < REDRAW_FRAMES)
        return false;
    if (!changed && settle_ > 0)
        settle_--;
    preview_ = &preview;
    alongside_ = alongside;
    changes_ = preview.changes();
    alongsideChanges_ = alongsideChanges;
    sinceDrawn_ = 0;
    drawn_ = true;
    preview.renderScreens(pixels_[0].data(), pixels_[1].data(), alongside);
    return true;
}
