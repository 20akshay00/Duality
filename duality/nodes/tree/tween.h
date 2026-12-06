// Tweens: properties animated over frames along an easing curve (Godot's Tween,
// with its names in camelCase; step 8d, docs/learning/transitions.html section 8).
//
//     // in Title::ready(): the logo drops in, the menu slides up with it, then a callback
//     Tween &t = createTween();                                   // owned by this node
//     t.tweenProperty(*logo, "position", Vector2{128, 60}, 40).setTrans(Trans::Bounce).setEase(Ease::Out);
//     t.parallel().tweenProperty(*menu, "position", Vector2{0, 0}, 30).setTrans(Trans::Cubic);
//     t.tweenCallback<&Title::menuShown>(this);
//
//     Tween &blink = createTween().setLoops();                    // 0 = forever
//     blink.tweenProperty(*pressStart, "visible", false, 20);
//     blink.tweenProperty(*pressStart, "visible", true, 20);
//
//     tree().createTween().tweenMethod<&Catcher::setDim>(this, 0, 10, 30); // owned by no node
//
// Owner and targets are separate:
//   owner    a node (Node::createTween) or the tree (SceneTree::createTween). A tween
//            stops (killed, no `finished`) when its owner leaves the tree.
//   targets  each step names its own node, any node. A target that is destroyed
//            drops its steps (like a signal connection); the rest carries on.
//
// Steps run one after another; parallel() makes the next step run with the one
// before, setParallel() all later ones. A property step starts from the value the
// property has when the step starts. Properties go through the type registry by
// name, so setters run; types: int (and angles), fx12, Vector2, Color, bool (set at
// the end of the step). A wrong name or type panics with the names.
//
// setTrans / setEase change the step just added (Godot's PropertyTweener), or,
// before any step, the tween's default for later steps.
//
// Everything is in frames and fx12, so a tween runs the same on DS and PC.
// Storage: DL_TWEENS tweens and DL_TWEEN_STEPS steps, fixed pools; full panics.
// A Tween& is valid while the tween runs; once it has finished (or been killed)
// its slot is reused.
// tweens::update() runs every frame after process() (the app loop).

#pragma once

#include "duality/core/color.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/scalar/easing.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>
#include <type_traits>

#ifndef DL_TWEENS
#define DL_TWEENS 32
#endif
#ifndef DL_TWEEN_STEPS
#define DL_TWEEN_STEPS 128
#endif


/// @page Tween
/// Animates node properties over a number of frames along an easing curve, in steps.
///
/// A node's createTween() gives a tween owned by that node (it stops when the node leaves
/// the tree); `tree()->createTween()` gives one owned by no node. A tween frees itself when it
/// finishes.
///
///     Tween &t = createTween();
///     t.tweenProperty(*logo, "position", Vector2{128, 60}, 40).setTrans(Trans::Bounce).setEase(Ease::Out);
///     t.parallel().tweenProperty(*menu, "position", Vector2{0, 0}, 30);  // with the logo's step
///     t.tweenInterval(30);                                               // half a second's pause
///     t.tweenCallback<&Title::menuShown>(this);                          // then a call
///
///     Tween &blink = createTween().setLoops();                           // forever
///     blink.tweenProperty(*pressStart, "visible", false, 20);
///     blink.tweenProperty(*pressStart, "visible", true, 20);
///
/// Steps run one after another; parallel() runs the next step with the one before. Each step
/// names its own target node; a target destroyed meanwhile drops its steps and the rest carries
/// on. Times are in frames (60 a second).
///
/// Curves: `Trans` is the shape (Linear, Sine, Quad, Cubic, Back: overshoots a little, Bounce,
/// Elastic: overshoots and rings); `Ease` is where it is slow (In: at the start, Out: at the end,
/// InOut: both, the default; OutIn).
///
/// Limits: 32 tweens and 128 steps at once (a game raises them with `-DDL_TWEENS=...` and
/// `-DDL_TWEEN_STEPS=...`); more panics. A `Tween &` is valid while the tween runs: don't keep
/// it after it finishes.

struct TweenStep; // a step, in the step pool (tween.cpp)

// A value a step moves: up to three 32-bit parts (fx12 raw, Vector2 x/y, Vector3 x/y/z,
// EulerAngles x/y/z, int, rgb15, bool).
struct TweenValue
{
    int32_t a = 0, b = 0, c = 0;
};

class Tween
{
public:
    /// Adds a step that moves `target`'s property `property` to `to` over `frames` frames.
    ///
    /// The step starts from the value the property has when the step starts. The property is
    /// set through its setter, by its name as the inspector shows it. Types: int (angles too),
    /// fx12, Vector2, Vector3, EulerAngles (each angle on its own, the short way or not, as given),
    /// Color, bool (set at the end of the step). A wrong name or type panics.
    /// Returns the tween, so setTrans / setEase apply to this step.
    template <class V>
    Tween &tweenProperty(Node &target, const char *property, V to, int frames)
    {
        return addProperty(target, property, valueKind<V>(), pack(to), frames);
    }

    /// Adds a step that waits `frames` frames.
    Tween &tweenInterval(int frames);

    /// Adds a step that calls `target->Method()` when reached; it takes no time.
    ///
    ///     t.tweenCallback<&Player::respawn>(this);
    template <auto Method, class T>
    Tween &tweenCallback(T *target)
    {
        static_assert(std::is_base_of_v<Node, T>, "tweenCallback<&T::method>(target): target must be a node");
        return addCallback(*target, [](Node &n) { (static_cast<T &>(n).*Method)(); });
    }

    /// Adds a step that calls `target->Method(value)` every frame for `frames` frames, the value
    /// going from `from` to `to` along the curve.
    ///
    ///     tree()->createTween().tweenMethod<&Catcher::setDim>(this, 0, 10, 30);
    template <auto Method, class T, class V>
    Tween &tweenMethod(T *target, V from, V to, int frames)
    {
        static_assert(std::is_base_of_v<Node, T>, "tweenMethod<&T::method>(target, ...): target must be a node");
        return addMethod(*target, valueKind<V>(), pack(from), pack(to), frames,
                         [](Node &n, const TweenValue &v) { (static_cast<T &>(n).*Method)(unpack<V>(v)); });
    }

    /// Makes the next step run at the same time as the step before it.
    Tween &parallel();
    /// Makes every later step run at the same time as the one before (true), or one after
    /// another again (false).
    Tween &setParallel(bool parallel = true);
    /// Runs all the steps `loops` times; 0 repeats them until the tween is killed.
    Tween &setLoops(int loops = 0);
    /// Sets the curve's shape (Linear, Sine, Quad, Cubic, Back, Bounce, Elastic) of the step
    /// just added; before any step, the default for the steps after.
    Tween &setTrans(Trans trans);
    /// Sets where the curve is slow (In, Out, InOut, OutIn) for the step just added; before any
    /// step, the default for the steps after. Default: InOut.
    Tween &setEase(Ease ease);
    /// Stops the tween at once, where it is; `finished` is not emitted.
    void kill();

    /// True until the tween finishes or is killed.
    bool isRunning() const { return used_; }
    /// The node that owns the tween; nullptr for one made by the tree.
    Node *owner() const { return owner_; }

    /// Emitted after the last step (of the last loop), with the tween.
    Signal<Tween &> finished;
    /// Emitted after each step, with its index from 0 (parallel steps together count as one).
    Signal<int> stepFinished;

    // --- Engine ------------------------------------------------------------------
    enum class ValueKind : uint8_t
    {
        Int,
        Fx12,
        Vector2,
        Color,
        Bool,
        Vector3,
        EulerAngles,
    };

private:
    friend struct TweenPool;

    template <class V>
    static constexpr ValueKind valueKind()
    {
        if constexpr (std::is_same_v<V, bool>)
            return ValueKind::Bool;
        else if constexpr (std::is_integral_v<V>)
            return ValueKind::Int;
        else if constexpr (std::is_same_v<V, fx12>)
            return ValueKind::Fx12;
        else if constexpr (std::is_same_v<V, Vector2>)
            return ValueKind::Vector2;
        else if constexpr (std::is_same_v<V, Color>)
            return ValueKind::Color;
        else if constexpr (std::is_same_v<V, Vector3>)
            return ValueKind::Vector3;
        else if constexpr (std::is_same_v<V, EulerAngles>)
            return ValueKind::EulerAngles;
        else
            static_assert(sizeof(V) == 0, "tweens move int, fx12, Vector2, Vector3, EulerAngles, Color or bool");
    }
    template <class V>
    static TweenValue pack(V v)
    {
        if constexpr (std::is_same_v<V, fx12>)
            return {v.raw(), 0};
        else if constexpr (std::is_same_v<V, Vector2>)
            return {v.x.raw(), v.y.raw()};
        else if constexpr (std::is_same_v<V, Color>)
            return {v.value, v.alpha, v.boost};
        else if constexpr (std::is_same_v<V, Vector3>)
            return {v.x.raw(), v.y.raw(), v.z.raw()};
        else if constexpr (std::is_same_v<V, EulerAngles>)
            return {v.x, v.y, v.z};
        else
            return {int32_t(v), 0};
    }
    template <class V>
    static V unpack(const TweenValue &v)
    {
        if constexpr (std::is_same_v<V, fx12>)
            return fx12::fromRaw(v.a);
        else if constexpr (std::is_same_v<V, Vector2>)
            return Vector2{fx12::fromRaw(v.a), fx12::fromRaw(v.b)};
        else if constexpr (std::is_same_v<V, Color>)
            return Color(uint16_t(v.a), uint8_t(v.b), uint16_t(v.c));
        else if constexpr (std::is_same_v<V, Vector3>)
            return Vector3{fx12::fromRaw(v.a), fx12::fromRaw(v.b), fx12::fromRaw(v.c)};
        else if constexpr (std::is_same_v<V, EulerAngles>)
            return EulerAngles{int(v.a), int(v.b), int(v.c)};
        else if constexpr (std::is_same_v<V, bool>)
            return v.a != 0;
        else
            return V(v.a);
    }

    using Callback = void (*)(Node &);
    using MethodCall = void (*)(Node &, const TweenValue &);
    Tween &addProperty(Node &target, const char *property, ValueKind kind, TweenValue to, int frames);
    Tween &addCallback(Node &target, Callback call);
    Tween &addMethod(Node &target, ValueKind kind, TweenValue from, TweenValue to, int frames, MethodCall call);
    TweenStep &addStep(Node *target, int frames);

    Node *owner_ = nullptr;
    int16_t first_ = -1, last_ = -1; // steps, in the step pool
    int16_t group_ = -1;             // the first step of the group running now
    int16_t groupIndex_ = 0;
    uint16_t loops_ = 1, loopsDone_ = 0;
    Trans trans_ = Trans::Linear;
    Ease ease_ = Ease::InOut; // Godot's default
    bool used_ = false;
    bool parallelAll_ = false, parallelNext_ = false;
};

namespace tweens {

// Every frame, after process(): advances every running tween.
void update();

int running();   // tweens in use, of DL_TWEENS
int stepsUsed(); // steps in use, of DL_TWEEN_STEPS
void killAll();  // (tests)

} // namespace tweens
