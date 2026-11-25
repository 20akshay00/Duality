#include "duality/scene/tween.h"

#include "duality/core/assert.h"
#include "duality/core/math/trig.h"
#include "duality/scene/scene_tree.h"

#include <algorithm>
#include <initializer_list>

// --- Easing --------------------------------------------------------------------------------

namespace {

constexpr fx12 ONE = 1_fx;

// 2^x for x in [-10, 0]: the integer part as a shift, the fraction by a quadratic
// (2^f ~ 1 + 0.6565 f + 0.3435 f^2, within 0.3%).
fx12 pow2(fx12 x)
{
    const int whole = x.raw() >> 12;                 // floor (arithmetic shift)
    const fx12 f = fx12::fromRaw(x.raw() & 0xFFF);   // 0 <= f < 1
    const fx12 frac = ONE + f * (0.6565_fx + 0.3435_fx * f);
    return whole >= 0 ? frac : fx12::fromRaw(frac.raw() >> -whole);
}

// sin of `turns` full turns, with the engine's table (32768 = one turn).
fx12 sinTurns(fx12 turns) { return sinFx(int(int64_t(turns.raw()) * 32768 / 4096) & 0x7FFF); }

fx12 bounceOut(fx12 t)
{
    constexpr fx12 n1 = 7.5625_fx;
    if (t < fx12::fromRaw(4096 * 4 / 11)) // 1 / 2.75
        return n1 * t * t;
    if (t < fx12::fromRaw(4096 * 8 / 11)) // 2 / 2.75
    {
        t -= fx12::fromRaw(4096 * 6 / 11); // 1.5 / 2.75
        return n1 * t * t + 0.75_fx;
    }
    if (t < fx12::fromRaw(4096 * 10 / 11)) // 2.5 / 2.75
    {
        t -= fx12::fromRaw(4096 * 9 / 11); // 2.25 / 2.75
        return n1 * t * t + 0.9375_fx;
    }
    t -= fx12::fromRaw(4096 * 21 / 22); // 2.625 / 2.75
    return n1 * t * t + 0.984375_fx;
}

fx12 easeIn(Trans trans, fx12 t)
{
    switch (trans)
    {
    case Trans::Linear:
        return t;
    case Trans::Sine:
        return ONE - cosFx(t.raw() * 2); // a quarter turn (8192) at t = 1 (4096)
    case Trans::Quad:
        return t * t;
    case Trans::Cubic:
        return t * t * t;
    case Trans::Back:
    {
        constexpr fx12 s = 1.70158_fx;
        return t * t * ((s + ONE) * t - s);
    }
    case Trans::Bounce:
        return ONE - bounceOut(ONE - t);
    case Trans::Elastic:
        if (t <= 0_fx || t >= ONE)
            return t;
        // -2^(10t - 10) * sin((10t - 10.75) * 2pi / 3)
        return -pow2(t * 10 - 10_fx) * sinTurns((t * 10 - 10.75_fx) * fx12::fromRaw(4096 / 3));
    }
    return t;
}

fx12 easeOut(Trans trans, fx12 t) { return ONE - easeIn(trans, ONE - t); }

} // namespace

fx12 easeValue(Trans trans, Ease ease, fx12 t)
{
    if (t <= 0_fx)
        return 0_fx;
    if (t >= ONE)
        return ONE;
    const fx12 half = 0.5_fx;
    switch (ease)
    {
    case Ease::In:
        return easeIn(trans, t);
    case Ease::Out:
        return easeOut(trans, t);
    case Ease::InOut:
        return t < half ? easeIn(trans, t * 2) * half : ONE - easeIn(trans, (ONE - t) * 2) * half;
    case Ease::OutIn:
        return t < half ? easeOut(trans, t * 2) * half : half + easeIn(trans, t * 2 - ONE) * half;
    }
    return t;
}

// --- Pools -----------------------------------------------------------------------------------

struct TweenStep
{
    enum class Kind : uint8_t
    {
        Free,
        Property,
        Interval,
        Callback,
        Method,
    };
    Kind kind = Kind::Free;
    Tween::ValueKind value = Tween::ValueKind::Int;
    Trans trans = Trans::Linear;
    Ease ease = Ease::InOut;
    bool parallel = false; // runs with the step before it
    bool started = false;
    bool dead = false;     // its target was destroyed
    uint16_t frames = 0, elapsed = 0;
    int16_t next = -1;
    Node *target = nullptr;
    const Property *property = nullptr;
    void (*call)() = nullptr; // Tween::Callback or Tween::MethodCall
    TweenValue from, to;
};

namespace {
Tween tweenPool[DL_TWEENS];
TweenStep stepPool[DL_TWEEN_STEPS];
} // namespace

// Friend of Node (its tween count) and Tween (its fields).
struct TweenPool
{
    static Tween &create(Node *owner)
    {
        for (Tween &t : tweenPool)
            if (!t.used_)
            {
                t.used_ = true;
                t.owner_ = owner;
                if (owner)
                    owner->tweenRefs_++;
                return t;
            }
        DL_PANIC("more than %d tweens running (DL_TWEENS)", DL_TWEENS);
    }

    static TweenStep &newStep()
    {
        for (int i = 0; i < DL_TWEEN_STEPS; i++)
            if (stepPool[i].kind == TweenStep::Kind::Free)
            {
                stepPool[i] = TweenStep{};
                return stepPool[i];
            }
        DL_PANIC("more than %d tween steps in use (DL_TWEEN_STEPS)", DL_TWEEN_STEPS);
    }

    static void release(Tween &t)
    {
        for (int i = t.first_; i >= 0;)
        {
            TweenStep &s = stepPool[i];
            if (s.target && !s.dead)
                s.target->tweenRefs_--;
            i = s.next;
            s.kind = TweenStep::Kind::Free;
        }
        if (t.owner_)
            t.owner_->tweenRefs_--;
        t.finished.disconnectAll();
        t.stepFinished.disconnectAll();
        t.owner_ = nullptr;
        t.first_ = t.last_ = t.group_ = -1;
        t.groupIndex_ = 0;
        t.loops_ = 1;
        t.loopsDone_ = 0;
        t.trans_ = Trans::Linear;
        t.ease_ = Ease::InOut;
        t.parallelAll_ = t.parallelNext_ = false;
        t.used_ = false;
    }

    // The owner left the tree: its tweens stop.
    static void ownerExited(Node &node)
    {
        for (Tween &t : tweenPool)
            if (t.used_ && t.owner_ == &node)
                release(t);
    }

    // Destroyed: tweens it owns stop; steps aimed at it are dropped.
    static void destroyed(Node &node)
    {
        ownerExited(node);
        for (TweenStep &s : stepPool)
            if (s.kind != TweenStep::Kind::Free && s.target == &node && !s.dead)
            {
                s.dead = true;
                node.tweenRefs_--;
            }
    }

    static void addRef(Node &node) { node.tweenRefs_++; }

    static int stepIndex(const TweenStep &s) { return int(&s - stepPool); }

    // The value at `progress` (fx12, 0..1) of the way.
    static TweenValue interpolate(const TweenStep &s, fx12 e)
    {
        // a + (b - a) * e, rounded to nearest (ints too: 0 -> 10 over 5 frames is 2, 4, 6, 8, 10)
        auto lerp = [e](int32_t a, int32_t b) { return a + int32_t(((int64_t(b) - a) * e.raw() + 2048) >> 12); };
        TweenValue v;
        switch (s.value)
        {
        case Tween::ValueKind::Int:
        case Tween::ValueKind::Fx12:
            v.a = lerp(s.from.a, s.to.a);
            break;
        case Tween::ValueKind::Vec2:
            v.a = lerp(s.from.a, s.to.a);
            v.b = lerp(s.from.b, s.to.b);
            break;
        case Tween::ValueKind::Color:
            for (int shift : {0, 5, 10}) // rgb15: each 5-bit channel on its own
                v.a |= std::clamp(int(lerp((s.from.a >> shift) & 31, (s.to.a >> shift) & 31)), 0, 31) << shift; // (int: int32_t is long on the ARM)
            break;
        case Tween::ValueKind::Bool:
            v = e >= ONE ? s.to : s.from;
            break;
        }
        return v;
    }

    // Through the registry: the value as the property's own C++ type.
    static void setProperty(Node &node, const Property &p, const TweenValue &v)
    {
        switch (p.type)
        {
        case PropType::Int:
        case PropType::Angle: { const int32_t x = v.a; p.set(node, &x); break; }
        case PropType::Fx12: { const fx12 x = fx12::fromRaw(v.a); p.set(node, &x); break; }
        case PropType::Vec2: { const Vec2 x{fx12::fromRaw(v.a), fx12::fromRaw(v.b)}; p.set(node, &x); break; }
        case PropType::Color: { const Color x(uint16_t(v.a)); p.set(node, &x); break; }
        case PropType::Bool: { const bool x = v.a != 0; p.set(node, &x); break; }
        default: break;
        }
    }
    static TweenValue getProperty(const Node &node, const Property &p)
    {
        switch (p.type)
        {
        case PropType::Int:
        case PropType::Angle: { int32_t x = 0; p.get(node, &x); return {x, 0}; }
        case PropType::Fx12: { fx12 x; p.get(node, &x); return {x.raw(), 0}; }
        case PropType::Vec2: { Vec2 x; p.get(node, &x); return {x.x.raw(), x.y.raw()}; }
        case PropType::Color: { Color x; p.get(node, &x); return {x.value, 0}; }
        case PropType::Bool: { bool x = false; p.get(node, &x); return {x, 0}; }
        default: return {};
        }
    }

    // One frame of one step; true when it has finished.
    static bool advance(TweenStep &s)
    {
        if (!s.started)
        {
            s.started = true;
            s.elapsed = 0;
            if (s.kind == TweenStep::Kind::Property && !s.dead)
                s.from = getProperty(*s.target, *s.property); // from where it is when the step starts
        }
        if (s.elapsed < s.frames)
            s.elapsed++;
        const bool done = s.elapsed >= s.frames;
        if (s.dead)
            return done;
        const fx12 e = done ? ONE : easeValue(s.trans, s.ease, fx12::fromRaw(int32_t(s.elapsed) * 4096 / s.frames));
        switch (s.kind)
        {
        case TweenStep::Kind::Property:
            setProperty(*s.target, *s.property, done ? s.to : interpolate(s, e));
            break;
        case TweenStep::Kind::Method:
            reinterpret_cast<Tween::MethodCall>(s.call)(*s.target, done ? s.to : interpolate(s, e));
            break;
        case TweenStep::Kind::Callback:
            reinterpret_cast<Tween::Callback>(s.call)(*s.target);
            break;
        default:
            break;
        }
        return done;
    }

    // Does this group (from step i, with the steps parallel to it) take any frames?
    static bool takesTime(int i)
    {
        for (int k = i; k >= 0 && (k == i || stepPool[k].parallel); k = stepPool[k].next)
            if (stepPool[k].frames > 0)
                return true;
        return false;
    }

    // One frame of a tween. When a group finishes, a following group that takes no
    // time (callbacks) runs in the same frame, as in Godot; one that takes time
    // starts next frame.
    static void update(Tween &t)
    {
        DL_ASSERT(t.first_ >= 0, "a tween with no steps (create one and add steps in the same frame)");
        if (t.group_ < 0)
            t.group_ = t.first_;
        for (int guard = 0;; guard++)
        {
            DL_ASSERT(guard <= DL_TWEEN_STEPS, "a tween that loops forever without taking any frames");
            bool allDone = true;
            int next = -1;
            for (int i = t.group_; i >= 0; i = stepPool[i].next)
            {
                TweenStep &s = stepPool[i];
                if (i != t.group_ && !s.parallel)
                {
                    next = i;
                    break;
                }
                if (s.started && s.elapsed >= s.frames)
                    continue; // finished earlier, waiting for the others in its group
                allDone &= advance(s);
                if (!t.used_)
                    return; // killed by a callback or method
            }
            if (!allDone)
                return;
            const int index = t.groupIndex_++;
            t.stepFinished.emit(index);
            if (!t.used_)
                return;
            if (next < 0) // the last group: another loop, or done
            {
                t.loopsDone_++;
                if (t.loops_ != 0 && t.loopsDone_ >= t.loops_)
                {
                    t.finished.emit(t);
                    if (t.used_)
                        release(t);
                    return;
                }
                for (int i = t.first_; i >= 0; i = stepPool[i].next)
                    stepPool[i].started = false;
                t.groupIndex_ = 0;
                next = t.first_;
            }
            t.group_ = int16_t(next);
            if (takesTime(next))
                return;
        }
    }
};

// --- Tween -------------------------------------------------------------------------------

TweenStep &Tween::addStep(Node *target, int frames)
{
    DL_ASSERT(used_, "a step added to a tween that has finished (a Tween& is valid only while it runs)");
    DL_ASSERT(frames >= 0 && frames <= 0xFFFF, "tween step of %d frames (0..65535)", frames);
    TweenStep &s = TweenPool::newStep();
    s.kind = TweenStep::Kind::Interval;
    s.frames = uint16_t(frames);
    s.trans = trans_;
    s.ease = ease_;
    s.parallel = first_ >= 0 && (parallelAll_ || parallelNext_);
    parallelNext_ = false;
    s.target = target;
    if (target)
        TweenPool::addRef(*target);
    const int16_t index = int16_t(TweenPool::stepIndex(s));
    if (last_ >= 0)
        stepPool[last_].next = index;
    else
        first_ = index;
    last_ = index;
    return s;
}

Tween &Tween::addProperty(Node &target, const char *property, ValueKind kind, TweenValue to, int frames)
{
    const Property *p = target.type().findProperty(property);
    DL_ASSERT(p, "tweenProperty: %s '%s' has no property '%s'", target.type().name, target.name(), property);
    bool fits = false;
    switch (kind)
    {
    case ValueKind::Int: fits = p->type == PropType::Int || p->type == PropType::Angle; break;
    case ValueKind::Fx12: fits = p->type == PropType::Fx12; break;
    case ValueKind::Vec2: fits = p->type == PropType::Vec2; break;
    case ValueKind::Color: fits = p->type == PropType::Color; break;
    case ValueKind::Bool: fits = p->type == PropType::Bool; break;
    }
    DL_ASSERT(fits, "tweenProperty: %s.%s is a %s; the value given is another type", target.type().name, property,
              propTypeName(p->type));
    TweenStep &s = addStep(&target, frames);
    s.kind = TweenStep::Kind::Property;
    s.value = kind;
    s.property = p;
    s.to = to;
    return *this;
}

Tween &Tween::tweenInterval(int frames)
{
    addStep(nullptr, frames);
    return *this;
}

Tween &Tween::addCallback(Node &target, Callback call)
{
    TweenStep &s = addStep(&target, 0);
    s.kind = TweenStep::Kind::Callback;
    s.call = reinterpret_cast<void (*)()>(call);
    return *this;
}

Tween &Tween::addMethod(Node &target, ValueKind kind, TweenValue from, TweenValue to, int frames, MethodCall call)
{
    TweenStep &s = addStep(&target, frames);
    s.kind = TweenStep::Kind::Method;
    s.value = kind;
    s.from = from;
    s.to = to;
    s.call = reinterpret_cast<void (*)()>(call);
    return *this;
}

Tween &Tween::parallel()
{
    parallelNext_ = true;
    return *this;
}

Tween &Tween::setParallel(bool parallel)
{
    parallelAll_ = parallel;
    return *this;
}

Tween &Tween::setLoops(int loops)
{
    DL_ASSERT(loops >= 0 && loops <= 0xFFFF, "setLoops(%d): 0 (forever) .. 65535", loops);
    loops_ = uint16_t(loops);
    return *this;
}

Tween &Tween::setTrans(Trans trans)
{
    if (last_ >= 0)
        stepPool[last_].trans = trans;
    else
        trans_ = trans;
    return *this;
}

Tween &Tween::setEase(Ease ease)
{
    if (last_ >= 0)
        stepPool[last_].ease = ease;
    else
        ease_ = ease;
    return *this;
}

void Tween::kill()
{
    if (used_)
        TweenPool::release(*this);
}

// --- Owners and the per-frame pass --------------------------------------------------------------

Tween &Node::createTween() { return TweenPool::create(this); }
Tween &SceneTree::createTween() { return TweenPool::create(nullptr); }

void Node::tweensOnExit() { TweenPool::ownerExited(*this); }
void Node::tweensOnDestroy() { TweenPool::destroyed(*this); }

namespace tweens {

void update()
{
    for (Tween &t : tweenPool)
        if (t.isRunning())
            TweenPool::update(t);
}

int running()
{
    int n = 0;
    for (const Tween &t : tweenPool)
        n += t.isRunning();
    return n;
}

int stepsUsed()
{
    int n = 0;
    for (const TweenStep &s : stepPool)
        n += s.kind != TweenStep::Kind::Free;
    return n;
}

void killAll()
{
    for (Tween &t : tweenPool)
        t.kill();
}

} // namespace tweens
