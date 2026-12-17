#include "duality/render/textures/screen_plan_change.h"

#include "duality/platform/platform.h"
#include "duality/render/text/debug_text.h"
#include "duality/render/text/label_text.h"
#include "duality/render/textures/texture.h"

namespace {
ScreenPlan plans[ENGINE_COUNT] = {ScreenPlan::standard(), ScreenPlan::standard()};
uint32_t generations[ENGINE_COUNT] = {};
VramRecipe currentRecipe = VramRecipe::twoD();
VramAssignment currentVram = assignVram(VramRecipe::twoD());
uint32_t recipeGenerations = 0;

// The engine's memory laid out again: everything in its background memory uploaded again.
void relayout(Engine engine)
{
    generations[int(engine)]++;
    platform::setScreenPlan(engine, plans[int(engine)]);
    Texture::relayout(engine);
    label_text::relayout(engine);
    debug_text::relayout(engine);
}
} // namespace

namespace screen_plan {

void change(Engine engine, const ScreenPlan &wanted)
{
    const ScreenPlan plan = engine == Engine::Sub ? wanted.onSubEngine() : wanted;
    if (plans[int(engine)] == plan)
        return;
    plans[int(engine)] = plan;
    relayout(engine);
}

void change(const VramRecipe &recipe, const ScreenPlan &mainPlan, const ScreenPlan &subPlan)
{
    if (recipe == currentRecipe)
    {
        change(Engine::Main, mainPlan);
        change(Engine::Sub, subPlan);
        return;
    }
    currentRecipe = recipe;
    currentVram = assignVram(recipe);
    recipeGenerations++;
    plans[int(Engine::Main)] = mainPlan;
    plans[int(Engine::Sub)] = subPlan.onSubEngine();
    platform::setVramRecipe(recipe); // the banks mapped anew; both engines' sprite memory empty
    for (Engine e : {Engine::Main, Engine::Sub})
    {
        relayout(e);
        Texture::reuploadSprites(e);
    }
}

const ScreenPlan &current(Engine engine) { return plans[int(engine)]; }

const VramRecipe &recipe() { return currentRecipe; }

const VramAssignment &vram() { return currentVram; }

uint32_t generation(Engine engine) { return generations[int(engine)]; }

uint32_t recipeGeneration() { return recipeGenerations; }

} // namespace screen_plan
