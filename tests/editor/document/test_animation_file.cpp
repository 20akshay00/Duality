// The Animation panel's file (editor/document/animation_file/animation_file.h): edits, their undo, and
// text the converter reads back.

#include "editor/document/animation_file/animation_file.h"
#include "duality/asset_pipeline/scenes/keyframe_converter.h"
#include "tests/check.h"

namespace {

const char *DOORS = R"({ "animations": [ { "name": "Open", "length": 1.5, "loop": false, "tracks": [
    { "node": "Left", "type": "Sprite2D", "property": "position",
      "keys": [ { "time": 0, "value": [40, 96], "trans": "Cubic", "ease": "Out" }, { "time": 1.5, "value": [8, 96] } ] },
    { "node": "Creak", "type": "Timer", "method": "start", "keys": [ { "time": 0.25 } ] } ] } ] })";

AnimationFile load(const std::string &text)
{
    AnimationFile file;
    std::string error;
    file.loadText("animations/doors.anim.json", text, error);
    return file;
}

// The file's text converts without errors.
bool converts(const AnimationFile &file)
{
    std::vector<ConvertedKeyframeAnimation> out;
    std::vector<std::string> errors;
    return parseKeyframeFile(file.path(), file.text(), "doors", out, errors);
}

} // namespace

TEST(animation_file_reads_frames_and_curves)
{
    AnimationFile f = load(DOORS);
    CHECK(f.animationCount() == 1 && f.animationName(0) == "Open" && f.length(0) == 90 && !f.loops(0));
    CHECK(f.trackCount(0) == 2);
    CHECK(f.track(0, 0).member == "position" && !f.track(0, 0).method);
    CHECK(f.track(0, 1).member == "start" && f.track(0, 1).method);
    const std::vector<AnimationKeyInfo> keys = f.keys(0, 0);
    CHECK(keys.size() == 2 && keys[0].frame == 0 && keys[1].frame == 90);
    CHECK(keys[0].trans == "Cubic" && keys[0].ease == "Out" && keys[1].trans == "Linear");
    CHECK(f.keys(0, 1)[0].frame == 15);
    CHECK(!f.isDirty() && converts(f));
}

TEST(animation_file_keys_a_property_and_undoes_it)
{
    AnimationFile f = load(DOORS);
    // A new track with its first key, as one step.
    CHECK(f.keyProperty(0, "Title", "Label", "modulate", 20, "#ffffff80"));
    CHECK(f.trackCount(0) == 3 && f.keys(0, 2)[0].frame == 20 && f.isDirty());
    // On a key's frame, the value is replaced; elsewhere a key is added in time order.
    CHECK(f.keyProperty(0, "Left", "Sprite2D", "position", 90, OrderedJson::array({0, 96})));
    CHECK(f.keys(0, 0).size() == 2 && f.keys(0, 0)[1].value == OrderedJson::array({0, 96}));
    CHECK(f.keyProperty(0, "Left", "Sprite2D", "position", 30, OrderedJson::array({20, 96})));
    CHECK(f.keys(0, 0).size() == 3 && f.keys(0, 0)[1].frame == 30);
    CHECK(converts(f));
    f.undo();
    f.undo();
    f.undo();
    CHECK(f.trackCount(0) == 2 && f.keys(0, 0).size() == 2 && !f.isDirty());
    f.redo();
    CHECK(f.trackCount(0) == 3 && f.isDirty());
    CHECK(!f.keyProperty(0, "Left", "Sprite2D", "position", 91, 0)); // past the end
}

TEST(animation_file_moves_keys_inside_the_animation)
{
    AnimationFile f = load(DOORS);
    // The selection stops at the end: the key at 90 can't go further.
    CHECK(!f.moveKeys(0, {{0, 1}}, 10));
    CHECK(!f.moveKeys(0, {{0, 0}, {0, 1}}, -10)); // the key at 0 holds the selection back
    CHECK(f.keys(0, 0)[0].frame == 0 && !f.canUndo());
    // A key moved onto another replaces it.
    CHECK(f.moveKeys(0, {{0, 0}}, 90));
    CHECK(f.keys(0, 0).size() == 1 && f.keys(0, 0)[0].frame == 90 && f.keys(0, 0)[0].trans == "Cubic");
    CHECK(f.moveKeys(0, {{1, 0}}, -15) && f.keys(0, 1)[0].frame == 0);
    CHECK(converts(f));
}

TEST(animation_file_curves_tracks_and_length)
{
    AnimationFile f = load(DOORS);
    CHECK(f.setCurve(0, {{0, 0}, {0, 1}}, "Back", "In"));
    CHECK(f.keys(0, 0)[1].trans == "Back" && f.keys(0, 0)[1].ease == "In");
    CHECK(f.setCurve(0, {{0, 0}}, "Linear", "InOut")); // the defaults are left out of the file
    CHECK(f.text().find("\"Cubic\"") == std::string::npos);
    CHECK(!f.setCurve(0, {{0, 0}}, "Wobbly", "In"));
    CHECK(f.setStep(0, 0, true) && f.track(0, 0).step && converts(f));
    // Shorter: keys past the end go, and a track left without keys goes too.
    CHECK(f.setLength(0, 10));
    CHECK(f.trackCount(0) == 1 && f.keys(0, 0).size() == 1);
    CHECK(f.removeKeys(0, {{0, 0}}) && f.trackCount(0) == 0);
    CHECK(converts(f));
    CHECK(f.addAnimation("Close") == 1 && f.addAnimation("Close") == -1 && f.addAnimation("a/b") == -1);
    CHECK(f.renameAnimation(1, "Shut") && f.animationIndex("Shut") == 1);
    const int t = f.addTrack(1, {"Creak", "Timer", "start", true, false}, 30, nullptr);
    CHECK(t == 0 && f.keys(1, t).size() == 1 && f.keys(1, t)[0].frame == 30);
    CHECK(f.addTrack(1, {"Creak", "Timer", "start", true, false}, 0, nullptr) == -1);
    CHECK(f.setLoop(1, true) && f.loops(1) && converts(f));
    CHECK(f.removeAnimation(0) && f.animationName(0) == "Shut");
}

TEST(animation_file_new_file_converts)
{
    AnimationFile f;
    f.create("animations/intro.anim.json");
    CHECK(f.isDirty() && f.animationCount() == 1 && f.length(0) == 60);
    CHECK(converts(f));
    CHECK(f.keyProperty(0, ".", "Node2D", "position", 1, OrderedJson::array({1, 2})));
    CHECK(f.text().find("\"time\": 0.0167") != std::string::npos); // a frame, to 4 places
    CHECK(converts(f));
}
