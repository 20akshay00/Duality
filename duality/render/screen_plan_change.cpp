#include "duality/render/screen_plan_change.h"

#include "duality/platform/platform.h"
#include "duality/render/debug_text.h"
#include "duality/render/label_text.h"
#include "duality/render/texture.h"

namespace {
ScreenPlan plans[ENGINE_COUNT] = {ScreenPlan::standard(), ScreenPlan::standard()};
uint32_t generations[ENGINE_COUNT] = {};
} // namespace

namespace screen_plan {

void change(Engine engine, const ScreenPlan &plan)
{
    if (plans[int(engine)] == plan)
        return;
    plans[int(engine)] = plan;
    generations[int(engine)]++;
    platform::setScreenPlan(engine, plan);
    Texture::relayout(engine);
    label_text::relayout(engine);
    debug_text::relayout(engine);
}

const ScreenPlan &current(Engine engine) { return plans[int(engine)]; }

uint32_t generation(Engine engine) { return generations[int(engine)]; }

} // namespace screen_plan
