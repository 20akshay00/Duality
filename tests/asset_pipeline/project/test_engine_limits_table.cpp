// Tests for the engine limits' table (duality/asset_pipeline/project/engine_limits_table.h): what the
// editor and dlproject accept must include the engine's own defaults.

#include "duality/asset_pipeline/project/engine_limits_table.h"
#include "duality/core/memory/engine_limits.h"
#include "tests/check.h"

#include <set>
#include <string>

TEST(engine_limits_table_defaults_are_allowed)
{
    std::set<std::string> keys, macros;
    for (const EngineLimit &l : engineLimits())
    {
        CHECK(engineLimitProblem(l, l.defaultValue).empty()); // in range, a multiple of its step
        CHECK(l.minValue <= l.defaultValue && l.defaultValue <= l.maxValue);
        CHECK(keys.insert(l.key).second && macros.insert(l.macro).second); // each named once
        CHECK(findEngineLimit(l.key) == &l);
    }
    CHECK(findEngineLimit("nothing") == nullptr);
    CHECK(findEngineLimit("sceneMemory")->defaultValue == DL_SCENE_MEMORY_DEFAULT);
    CHECK(!engineLimitProblem(*findEngineLimit("particles"), 33).empty());
}
