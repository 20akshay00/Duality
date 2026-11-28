#include "duality/nodes/gui/range.h"

#include <cstdint>

DL_TYPE(Range,
        DL_FIELD(minValue),
        DL_FIELD(maxValue),
        DL_FIELD(step),
        DL_ACCESSOR(value, value, setValue),
        DL_SIGNAL(valueChanged));

fx12 Range::fitted(fx12 v) const
{
    const fx12 lo = minValue, hi = maxValue < minValue ? minValue : maxValue;
    if (v < lo)
        v = lo;
    if (step > 0)
    {
        // The nearest step above minValue (raw integers: no rounding surprises).
        const int64_t from = int64_t(v.raw()) - lo.raw(), s = step.raw();
        v = fx12::fromRaw(int32_t(lo.raw() + (from + s / 2) / s * s));
    }
    return v > hi ? hi : v;
}

void Range::setValue(fx12 v)
{
    if (!isInsideTree())
    {
        value_ = v; // the limits may not be set yet (a scene's properties come in order)
        return;
    }
    v = fitted(v);
    if (v == value_)
        return;
    value_ = v;
    engineValueShown();
    valueChanged.emit(v);
}

fx12 Range::ratio() const
{
    const int64_t span = int64_t(maxValue.raw()) - minValue.raw();
    if (span <= 0)
        return 0;
    return fx12::fromRaw(int32_t((int64_t(value_.raw()) - minValue.raw()) * 4096 / span));
}

void Range::setRatio(fx12 r)
{
    const int64_t span = int64_t(maxValue.raw()) - minValue.raw();
    setValue(fx12::fromRaw(int32_t(minValue.raw() + span * r.raw() / 4096)));
}

void Range::moveSteps(int steps)
{
    const fx12 one = step > 0 ? step : (maxValue - minValue) / 16;
    setValue(value_ + one * steps);
}

void Range::engineEnterTree()
{
    Control::engineEnterTree();
    value_ = fitted(value_);
    engineValueShown();
}
