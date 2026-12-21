// The keyframe converter's runtime twin (asset_pipeline/scenes/runtime_keyframes.h): a library's
// animations join KeyframeAnimation's list while it holds them.

#include "duality/asset_pipeline/scenes/runtime_keyframes.h"
#include "tests/check.h"

TEST(runtime_keyframes_lists_a_library_while_held)
{
    std::vector<std::string> errors;
    {
        RuntimeKeyframes keyframes;
        CHECK(keyframes.setLibrary("doors", "animations/doors.anim.json",
                                   R"({ "animations": [ { "name": "Open", "length": 0.5, "tracks": [
            { "node": "Left", "type": "Node2D", "property": "position",
              "keys": [ { "time": 0, "value": [0, 0] }, { "time": 0.5, "value": [30, 0] } ] } ] } ] })",
                                   errors));
        CHECK(errors.empty());
        const KeyframeAnimation *a = KeyframeAnimation::find("doors/Open");
        CHECK(a && a == keyframes.find("doors/Open"));
        CHECK(a->length == 30 && a->trackCount == 1 && a->tracks[0].keyCount == 2);
        CHECK(std::string(a->tracks[0].path) == "Left");
        CHECK(a->tracks[0].sample(15).a == 15 * 4096);
        // Text that doesn't convert: the library holds nothing.
        CHECK(!keyframes.setLibrary("doors", "animations/doors.anim.json", "{}", errors));
        CHECK(!errors.empty() && !KeyframeAnimation::find("doors/Open") && !keyframes.library("doors"));
        CHECK(keyframes.setLibrary("doors", "d", R"({ "animations": [ { "name": "Shut", "length": 1, "tracks": [] } ] })",
                                   errors));
        CHECK(KeyframeAnimation::find("doors/Shut"));
    }
    CHECK(!KeyframeAnimation::find("doors/Shut")); // gone with the object
}
