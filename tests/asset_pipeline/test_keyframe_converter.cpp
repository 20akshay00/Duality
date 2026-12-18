// The keyframe animation converter (F6): .anim.json files into tracks checked against the registry,
// its messages, and the generated keyframes.cpp.

#include "duality/asset_pipeline/scenes/keyframe_converter.h"
#include "tests/check.h"

#include <string>
#include <vector>

namespace {

bool hasError(const std::vector<std::string> &errors, const std::string &part)
{
    for (const std::string &e : errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

bool parse(const std::string &text, std::vector<ConvertedKeyframeAnimation> &out, std::vector<std::string> &errors)
{
    return parseKeyframeFile("animations/doors.anim.json", text, "doors", out, errors);
}

} // namespace

TEST(keyframe_converter_reads_tracks)
{
    std::vector<ConvertedKeyframeAnimation> out;
    std::vector<std::string> errors;
    CHECK(parse(R"({ "animations": [ { "name": "Open", "length": 1.5, "loop": true, "tracks": [
        { "node": "Left", "type": "Sprite2D", "property": "position",
          "keys": [ { "time": 0, "value": [40, 96], "trans": "Cubic", "ease": "Out" }, { "time": 1.5, "value": [8.5, 96] } ] },
        { "node": "Left", "type": "Node2D", "property": "rotation", "step": true,
          "keys": [ { "time": 0.5, "value": 720 } ] },
        { "node": "Wait", "type": "Timer", "method": "start", "keys": [ { "time": 0.25 } ] } ] } ] })",
                out, errors));
    CHECK(errors.empty());
    CHECK(out.size() == 1);
    const ConvertedKeyframeAnimation &a = out[0];
    CHECK(a.name == "doors/Open" && a.length == 90 && a.loop);
    CHECK(a.tracks.size() == 3);
    CHECK(a.tracks[0].kind == KeyframeTrackKind::Value && a.tracks[0].packed == PackedKind::Vector2);
    CHECK(a.tracks[0].keys[0].trans == Trans::Cubic && a.tracks[0].keys[0].ease == Ease::Out);
    CHECK(a.tracks[0].keys[1].frame == 90 && a.tracks[0].keys[1].value.a == int32_t(8.5 * 4096));
    CHECK(a.tracks[1].kind == KeyframeTrackKind::Step && a.tracks[1].keys[0].frame == 30);
    CHECK(a.tracks[1].keys[0].value.a == 65536); // two turns, not wrapped
    CHECK(a.tracks[2].kind == KeyframeTrackKind::Method && a.tracks[2].keys[0].frame == 15);

    const std::string cpp = keyframesToCpp(out);
    CHECK(cpp.find("KeyframeAnimationEntry keyframes_doors_Open_entry") != std::string::npos);
    CHECK(cpp.find("core::hashName(\"position\"), KeyframeTrackKind::Value, PackedKind::Vector2") != std::string::npos);
}

TEST(keyframe_converter_explains_mistakes)
{
    auto errorsOf = [](const std::string &tracks) {
        std::vector<ConvertedKeyframeAnimation> out;
        std::vector<std::string> errors;
        parse(R"({ "animations": [ { "name": "Open", "length": 1, "tracks": [ )" + tracks + " ] } ] }", out, errors);
        return errors;
    };
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Spirte2D", "property": "position", "keys": [ { "time": 0, "value": [0, 0] } ] })"),
                   "no node type 'Spirte2D'"));
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Sprite2D", "property": "texture", "keys": [ { "time": 0, "value": "x" } ] })"),
                   "can't be animated"));
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Sprite2D", "property": "position", "keys": [ { "time": 0, "value": 3 } ] })"),
                   "expected [x, y], got 3"));
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Sprite2D", "property": "position", "keys": [ { "time": 2, "value": [0, 0] } ] })"),
                   "outside the animation"));
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Node2D", "property": "position", "keys": [ { "time": 0.5, "value": [0, 0] }, { "time": 0.5, "value": [1, 0] } ] })"),
                   "increasing time"));
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Timer", "method": "nope", "keys": [ { "time": 0 } ] })"),
                   "no method 'nope' without arguments"));
    CHECK(hasError(errorsOf(R"({ "node": "A", "type": "Node2D", "property": "position", "keys": [ { "time": 0, "value": [0, 0], "trans": "Wobble" } ] })"),
                   "'trans': one of Linear"));
}
