#include "duality/core/input/gesture_recognizer.h"

#include <cstdint>

namespace input {

namespace {

constexpr int FRAMES_PER_SECOND = 60;

int framesFor(fx12 seconds)
{
    const int frames = (seconds * FRAMES_PER_SECOND).roundToInt();
    return frames < 1 ? 1 : frames;
}

bool within(int dx, int dy, int distance) { return dx * dx + dy * dy <= distance * distance; }

} // namespace

void GestureRecognizer::setSettings(const GestureSettings &settings)
{
    settings_ = settings;
    tapFrames_ = framesFor(settings.tapTime);
    doubleTapFrames_ = framesFor(settings.doubleTapTime);
    longPressFrames_ = framesFor(settings.longPressTime);
}

void GestureRecognizer::cancel()
{
    phase_ = Phase::Idle;
    now_ = Gestures{};
    sinceTap_ = 1 << 20;
}

void GestureRecognizer::remember(int x, int y)
{
    if (historyCount_ == FLICK_FRAMES + 1)
    {
        for (int i = 0; i < FLICK_FRAMES; i++)
        {
            historyX_[i] = historyX_[i + 1];
            historyY_[i] = historyY_[i + 1];
        }
        historyCount_--;
    }
    historyX_[historyCount_] = x;
    historyY_[historyCount_] = y;
    historyCount_++;
}

bool GestureRecognizer::releaseVelocity(Vector2 &velocity) const
{
    const int frames = historyCount_ - 1;
    if (frames < 1)
        return false;
    const int dx = historyX_[frames] - historyX_[0], dy = historyY_[frames] - historyY_[0];
    // Compared in whole pixels: a speed squared overflows fx12 (a fast flick is ~10 000 px/s).
    const int64_t moved = int64_t(dx) * dx + int64_t(dy) * dy;
    const int64_t needed = int64_t(settings_.flickSpeed) * settings_.flickSpeed * frames * frames;
    if (moved * FRAMES_PER_SECOND * FRAMES_PER_SECOND < needed)
        return false;
    velocity = {fx12(dx * FRAMES_PER_SECOND) / frames, fx12(dy * FRAMES_PER_SECOND) / frames};
    return true;
}

const Gestures &GestureRecognizer::update(const Touch &touch)
{
    now_ = Gestures{};
    now_.x = touch.x;
    now_.y = touch.y;
    now_.startX = touch.startX;
    now_.startY = touch.startY;
    if (sinceTap_ < (1 << 20))
        sinceTap_++;

    if (touch.pressed)
    {
        phase_ = Phase::Pressing;
        heldFrames_ = 0;
        historyCount_ = 0;
        lastX_ = touch.x;
        lastY_ = touch.y;
        secondTap_ = sinceTap_ <= doubleTapFrames_ &&
                     within(touch.x - tapX_, touch.y - tapY_, settings_.doubleTapDistance);
    }
    if (phase_ == Phase::Idle) // nothing down, or a touch that began while muted
        return now_;

    if (touch.held)
    {
        heldFrames_++;
        remember(touch.x, touch.y);
        if (phase_ != Phase::Dragging && !within(now_.offsetX(), now_.offsetY(), settings_.deadZone))
        {
            phase_ = Phase::Dragging;
            now_.dragStarted = true;
        }
        if (phase_ == Phase::Dragging)
        {
            now_.dragging = true;
            now_.deltaX = touch.x - lastX_;
            now_.deltaY = touch.y - lastY_;
            lastX_ = touch.x;
            lastY_ = touch.y;
        }
        else if (phase_ == Phase::Pressing && heldFrames_ >= longPressFrames_)
        {
            phase_ = Phase::LongPressed;
            now_.longPress = true;
        }
        return now_;
    }

    // Released (or the stylus is up with a touch still recorded).
    if (phase_ == Phase::Pressing && heldFrames_ <= tapFrames_)
    {
        now_.tap = true;
        if (secondTap_)
        {
            now_.doubleTap = true;
            sinceTap_ = 1 << 20; // a third tap starts afresh
        }
        else
        {
            tapX_ = touch.x;
            tapY_ = touch.y;
            sinceTap_ = 0;
        }
    }
    else if (phase_ == Phase::Dragging)
    {
        now_.dragEnded = true;
        now_.flick = releaseVelocity(now_.flickVelocity);
    }
    phase_ = Phase::Idle;
    return now_;
}

} // namespace input
