#include "duality/nodes/2d/camera2d.h"

#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <cstdint>

DL_TYPE(Camera2D,
        DL_FIELD(screens),
        DL_FIELD(enabled),
        DL_FIELD(offset),
        DL_FIELD(limitLeft),
        DL_FIELD(limitTop),
        DL_FIELD(limitRight),
        DL_FIELD(limitBottom),
        DL_FIELD(dragHorizontalEnabled),
        DL_FIELD(dragVerticalEnabled),
        DL_FIELD(dragLeftMargin),
        DL_FIELD(dragTopMargin),
        DL_FIELD(dragRightMargin),
        DL_FIELD(dragBottomMargin),
        DL_FIELD(positionSmoothingEnabled),
        DL_FIELD(positionSmoothingSpeed));

DL_TYPE(CanvasLayer);
DL_TYPE(Parallax2D, DL_FIELD(scrollScale));

void Camera2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    tree()->addCamera(*this);
    fresh_ = true;
}

void Camera2D::engineExitTree()
{
    tree()->removeCamera(*this);
    Node2D::engineExitTree();
}

Vector2 Camera2D::halfView(const ScreenLayout &layout) const
{
    // Both screens: from the top screen's top edge to the bottom screen's bottom edge.
    const int tall = screens == Screens::Both
                         ? layout.worldTop[int(Screen::Bottom)] - layout.worldTop[int(Screen::Top)] + layout.height
                         : layout.height;
    return {fx12(layout.width) / 2, fx12(tall) / 2};
}

Vector2 Camera2D::viewOrigin(Screen screen, const ScreenLayout &layout) const
{
    const Vector2 half = halfView(layout);
    Vector2 origin = center_ - half;
    if (screens == Screens::Both) // the bottom screen: below the top one, past the gap
        origin.y += layout.worldTop[int(screen)] - layout.worldTop[int(Screen::Top)];
    return origin;
}

namespace {
// Keep a view of half size `half` around `c` within [lo, hi] (whole pixels); centred
// if it can't fit. In 64-bit raw units: the default limits are beyond fx12's range.
fx12 within(fx12 c, fx12 half, int lo, int hi)
{
    const int64_t one = fx12::ONE, l = lo * one, h = hi * one, hw = half.raw();
    int64_t v = c.raw();
    if (h - l <= 2 * hw)
        v = (l + h) / 2;
    else
        v = std::clamp(v, l + hw, h - hw);
    return fx12::fromRaw(int32_t(v));
}
} // namespace

void Camera2D::updateView(const ScreenLayout &layout)
{
    const Vector2 half = halfView(layout);
    const Vector2 target = parentTransform() * position; // where it is now

    // Drag margins: move only when the target leaves the box around the last position.
    if (fresh_)
        dragged_ = target;
    if (dragHorizontalEnabled)
    {
        const fx12 right = dragged_.x + half.x * dragRightMargin, left = dragged_.x - half.x * dragLeftMargin;
        dragged_.x = target.x > right ? target.x - half.x * dragRightMargin
                   : target.x < left  ? target.x + half.x * dragLeftMargin
                                      : dragged_.x;
    }
    else
        dragged_.x = target.x;
    if (dragVerticalEnabled)
    {
        const fx12 below = dragged_.y + half.y * dragBottomMargin, above = dragged_.y - half.y * dragTopMargin;
        dragged_.y = target.y > below ? target.y - half.y * dragBottomMargin
                   : target.y < above ? target.y + half.y * dragTopMargin
                                      : dragged_.y;
    }
    else
        dragged_.y = target.y;

    // Smoothing: a fraction of the way each frame.
    if (fresh_ || !positionSmoothingEnabled)
        smoothed_ = dragged_;
    else
        smoothed_ += (dragged_ - smoothed_) * positionSmoothingSpeed;
    fresh_ = false;

    // Offset; with Both, the target at the top screen's middle, so the window's
    // middle is that far below it. Then the limits, and whole pixels.
    Vector2 c = smoothed_ + offset;
    if (screens == Screens::Both)
        c.y += half.y - fx12(layout.height) / 2;
    c.x = within(c.x, half.x, limitLeft, limitRight);
    c.y = within(c.y, half.y, limitTop, limitBottom);
    center_ = {fx12(c.x.roundToInt()), fx12(c.y.roundToInt())};
}
