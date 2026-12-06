#include "duality/core/math/scalar/easing.h"

#include "duality/core/math/scalar/scalar.h"
#include "duality/core/math/scalar/trig.h"

namespace {

constexpr fx12 ONE = 1_fx;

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
        return -pow2Fx(t * 10 - 10_fx) * sinTurns((t * 10 - 10.75_fx) * fx12::fromRaw(4096 / 3));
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
