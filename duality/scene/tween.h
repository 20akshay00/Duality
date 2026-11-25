// Tweens: properties animated over frames along an easing curve (Godot's Tween,
// with its names in camelCase; step 8d, docs/transitions.html section 8).
//
//     // in Title::ready(): the logo drops in, the menu slides up with it, then a callback
//     Tween &t = createTween();                                   // owned by this node
//     t.tweenProperty(*logo, "position", Vec2{128, 60}, 40).setTrans(Trans::Bounce).setEase(Ease::Out);
//     t.parallel().tweenProperty(*menu, "position", Vec2{0, 0}, 30).setTrans(Trans::Cubic);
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
// name, so setters run; types: int (and angles), fx12, Vec2, Color, bool (set at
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
#include "duality/core/math/vec2.h"
#include "duality/scene/node.h"
#include "duality/scene/signal.h"

#include <cstdint>
#include <type_traits>

#ifndef DL_TWEENS
#define DL_TWEENS 32
#endif
#ifndef DL_TWEEN_STEPS
#define DL_TWEEN_STEPS 128
#endif

// The curve's shape (Godot's TransitionType) and which end it applies to (EaseType).
enum class Trans : uint8_t
{
    Linear,
    Sine,
    Quad,
    Cubic,
    Back,    // overshoots a little
    Bounce,
    Elastic, // overshoots and rings
};

enum class Ease : uint8_t
{
    In,    // slow start
    Out,   // slow end
    InOut, // slow at both ends
    OutIn,
};

// The curve at t in [0, 1]: 0 at 0, exactly 1 at 1 (Back and Elastic go beyond in between).
fx12 easeValue(Trans trans, Ease ease, fx12 t);

struct TweenStep; // a step, in the step pool (tween.cpp)

// A value a step moves: up to two 32-bit parts (fx12 raw, Vec2 x/y, int, rgb15, bool).
struct TweenValue
{
    int32_t a = 0, b = 0;
};

class Tween
{
public:
    template <class V>
    Tween &tweenProperty(Node &target, const char *property, V to, int frames)
    {
        return addProperty(target, property, valueKind<V>(), pack(to), frames);
    }

    Tween &tweenInterval(int frames);

    // Calls target->Method() when reached (takes no time).
    template <auto Method, class T>
    Tween &tweenCallback(T *target)
    {
        static_assert(std::is_base_of_v<Node, T>, "tweenCallback<&T::method>(target): target must be a node");
        return addCallback(*target, [](Node &n) { (static_cast<T &>(n).*Method)(); });
    }

    // Calls target->Method(value) every frame, value going from `from` to `to`.
    template <auto Method, class T, class V>
    Tween &tweenMethod(T *target, V from, V to, int frames)
    {
        static_assert(std::is_base_of_v<Node, T>, "tweenMethod<&T::method>(target, ...): target must be a node");
        return addMethod(*target, valueKind<V>(), pack(from), pack(to), frames,
                         [](Node &n, const TweenValue &v) { (static_cast<T &>(n).*Method)(unpack<V>(v)); });
    }

    Tween &parallel();                      // the next step runs with the previous one
    Tween &setParallel(bool parallel = true); // all later steps (until set back)
    Tween &setLoops(int loops = 0);         // run this many times; 0 = forever
    Tween &setTrans(Trans trans);
    Tween &setEase(Ease ease);
    void kill(); // stops at once, without `finished`

    bool isRunning() const { return used_; }
    Node *owner() const { return owner_; }

    Signal<Tween &> finished;  // after the last step (of the last loop)
    Signal<int> stepFinished;  // after each step (a group of parallel steps counts as one), its index

    // --- Engine ------------------------------------------------------------------
    enum class ValueKind : uint8_t
    {
        Int,
        Fx12,
        Vec2,
        Color,
        Bool,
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
        else if constexpr (std::is_same_v<V, Vec2>)
            return ValueKind::Vec2;
        else if constexpr (std::is_same_v<V, Color>)
            return ValueKind::Color;
        else
            static_assert(sizeof(V) == 0, "tweens move int, fx12, Vec2, Color or bool");
    }
    template <class V>
    static TweenValue pack(V v)
    {
        if constexpr (std::is_same_v<V, fx12>)
            return {v.raw(), 0};
        else if constexpr (std::is_same_v<V, Vec2>)
            return {v.x.raw(), v.y.raw()};
        else if constexpr (std::is_same_v<V, Color>)
            return {v.value, 0};
        else
            return {int32_t(v), 0};
    }
    template <class V>
    static V unpack(const TweenValue &v)
    {
        if constexpr (std::is_same_v<V, fx12>)
            return fx12::fromRaw(v.a);
        else if constexpr (std::is_same_v<V, Vec2>)
            return Vec2{fx12::fromRaw(v.a), fx12::fromRaw(v.b)};
        else if constexpr (std::is_same_v<V, Color>)
            return Color(uint16_t(v.a));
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
