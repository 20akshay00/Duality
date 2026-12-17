// Stylus gestures: what the stylus did this frame (a tap, a drag, a flick), worked out once a frame
// from input::touch() by the GestureRecognizer (gesture_recognizer.h). Games read input::gestures();
// a Control receives the same value through its guiInput signal (nodes/gui/control.h).

#pragma once

#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/scalar/fixed.h"

namespace input {

/// The thresholds that tell stylus gestures apart. Project defaults come from input.json's
/// `"gestures"` object; `input::setGestureSettings()` changes them while the game runs. Times are in
/// seconds, counted as whole frames (1/60 s).
struct GestureSettings
{
    /// How far the stylus may wander, in pixels, before a touch becomes a drag. Below it, the touch
    /// screen's jitter is not movement. Range 0-64.
    int deadZone = 4;
    /// The longest a touch may last, in seconds, to count as a tap.
    fx12 tapTime = fx12::fromRaw(1024); // 0.25
    /// The most time, in seconds, between a tap's release and the next touch for that touch's tap to
    /// also be a double tap.
    fx12 doubleTapTime = fx12::fromRaw(1229); // 0.3
    /// The farthest, in pixels, the second tap of a double tap may be from the first.
    int doubleTapDistance = 16;
    /// How long, in seconds, the stylus must stay inside the dead zone for a long press.
    fx12 longPressTime = fx12::fromRaw(2048); // 0.5
    /// The slowest a drag may end, in pixels per second, to be a flick. The speed is measured over
    /// the drag's last 4 frames.
    int flickSpeed = 240;
};

/// What the stylus did this frame. Several flags can be set at once: a double tap is also a tap,
/// and a flick ends a drag. Positions are bottom-screen pixels, x in [0, 256), y in [0, 192).
///
///     const input::Gestures &g = input::gestures();
///     if (g.doubleTap) zoomAt(g.x, g.y);
///     if (g.dragging) camera.scroll(-g.deltaX, -g.deltaY);
///     if (g.flick) coast(g.flickVelocity);
struct Gestures
{
    /// The stylus was lifted, after a short touch that stayed inside the dead zone.
    bool tap = false;
    /// This tap came soon after another, close to it (also sets `tap`).
    bool doubleTap = false;
    /// The stylus has stayed still for the long-press time (one frame; a tap no longer follows).
    bool longPress = false;
    /// The stylus left the dead zone: a drag began this frame (`dragging` is set too).
    bool dragStarted = false;
    /// A drag is in progress (from the frame it starts to the last frame the stylus is down).
    bool dragging = false;
    /// The stylus was lifted, ending a drag.
    bool dragEnded = false;
    /// The drag ended fast enough to be a flick (with `dragEnded`); see `flickVelocity`.
    bool flick = false;

    /// Where the stylus is (on a release: where it was lifted).
    int x = 0, y = 0;
    /// Where the touch began.
    int startX = 0, startY = 0;
    /// How far a drag moved since the last frame, in pixels; 0 outside a drag. The drag's first
    /// frame counts from where the touch began, so the deltas add up to the offset.
    int deltaX = 0, deltaY = 0;
    /// A flick's speed and direction, in pixels per second.
    Vector2 flickVelocity;

    /// How far the stylus is from where the touch began, in pixels.
    int offsetX() const { return x - startX; }
    /// How far the stylus is below where the touch began, in pixels.
    int offsetY() const { return y - startY; }
    /// True if any gesture happened or is in progress this frame.
    bool any() const { return tap || longPress || dragging || dragEnded; }
};

} // namespace input
