#include "editor/document/animation_file/animation_file.h"

#include "duality/asset_pipeline/project/utf8_path.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>

namespace {

int frameOf(const OrderedJson &key)
{
    return key.contains("time") && key["time"].is_number()
               ? int(std::lround(key["time"].get<double>() * AnimationFile::FPS))
               : 0;
}

// Seconds for a whole frame, to 4 places: enough for the converter to round back to the same frame.
OrderedJson secondsOf(int frame)
{
    if (frame % AnimationFile::FPS == 0)
        return frame / AnimationFile::FPS;
    return std::round(double(frame) / AnimationFile::FPS * 10000.0) / 10000.0;
}

// One line of JSON with a space after each ',' and ':', as scene files write values.
std::string inlineJson(const OrderedJson &v)
{
    if (v.is_object())
    {
        std::string s = "{ ";
        bool first = true;
        for (const auto &[key, item] : v.items())
        {
            s += (first ? "" : ", ") + OrderedJson(key).dump() + ": " + inlineJson(item);
            first = false;
        }
        return s + (first ? "}" : " }");
    }
    if (v.is_array())
    {
        std::string s = "[";
        for (size_t i = 0; i < v.size(); i++)
            s += (i ? ", " : "") + inlineJson(v[i]);
        return s + "]";
    }
    return v.dump();
}

void sortKeys(OrderedJson &keys)
{
    std::stable_sort(keys.begin(), keys.end(),
                     [](const OrderedJson &a, const OrderedJson &b) { return frameOf(a) < frameOf(b); });
}

} // namespace

const std::vector<std::string> &AnimationFile::transNames()
{
    static const std::vector<std::string> names{"Linear", "Sine", "Quad", "Cubic", "Back", "Bounce", "Elastic"};
    return names;
}

const std::vector<std::string> &AnimationFile::easeNames()
{
    static const std::vector<std::string> names{"In", "Out", "InOut", "OutIn"};
    return names;
}

bool AnimationFile::loadText(const std::string &path, const std::string &text, std::string &error)
{
    OrderedJson doc = OrderedJson::parse(text, nullptr, false, true);
    if (doc.is_discarded() || !doc.is_object() || !doc.contains("animations") || !doc["animations"].is_array())
    {
        error = path + ": not an animation file (a JSON object with an \"animations\" list)";
        return false;
    }
    for (const OrderedJson &a : doc["animations"])
        if (!a.is_object() || (a.contains("tracks") && !a["tracks"].is_array()))
        {
            error = path + ": an animation isn't an object with a \"tracks\" list";
            return false;
        }
    path_ = path;
    doc_ = std::move(doc);
    past_.clear();
    future_.clear();
    savedText_ = this->text(); // the canonical text: a hand-written layout isn't a change
    changed();
    return true;
}

void AnimationFile::create(const std::string &path)
{
    path_ = path;
    doc_ = OrderedJson::object();
    doc_["animations"] = OrderedJson::array();
    OrderedJson a = OrderedJson::object();
    a["name"] = "Animation";
    a["length"] = 1;
    a["loop"] = false;
    a["tracks"] = OrderedJson::array();
    doc_["animations"].push_back(a);
    past_.clear();
    future_.clear();
    savedText_.clear();
    changed();
}

bool AnimationFile::save(std::string &error)
{
    const std::string out = text();
    std::ofstream file(utf8Path(path_), std::ios::binary);
    if (!(file << out))
    {
        error = "Can't write " + path_;
        return false;
    }
    savedText_ = out;
    dirty_ = false;
    return true;
}

std::string AnimationFile::text() const
{
    std::string s = "{\n  \"animations\": [";
    const OrderedJson &list = doc_["animations"];
    for (size_t i = 0; i < list.size(); i++)
    {
        const OrderedJson &a = list[i];
        s += i ? ",\n    {" : "\n    {";
        bool first = true;
        for (const auto &[key, v] : a.items()) // name, length, loop and anything unknown, on one line
            if (key != "tracks")
            {
                s += (first ? " " : ", ") + OrderedJson(key).dump() + ": " + inlineJson(v);
                first = false;
            }
        s += std::string(first ? " " : ",") + "\n      \"tracks\": [";
        const OrderedJson tracks = a.contains("tracks") ? a["tracks"] : OrderedJson::array();
        for (size_t t = 0; t < tracks.size(); t++)
        {
            s += t ? ",\n        {" : "\n        {";
            bool firstMember = true;
            for (const auto &[key, v] : tracks[t].items())
                if (key != "keys")
                {
                    s += (firstMember ? " " : ", ") + OrderedJson(key).dump() + ": " + inlineJson(v);
                    firstMember = false;
                }
            s += std::string(firstMember ? " " : ", ") + "\"keys\": [";
            const OrderedJson keys = tracks[t].contains("keys") ? tracks[t]["keys"] : OrderedJson::array();
            for (size_t k = 0; k < keys.size(); k++)
                s += (k ? ",\n            " : "\n            ") + inlineJson(keys[k]);
            s += keys.empty() ? "] }" : "\n          ] }";
        }
        s += tracks.empty() ? "] }" : "\n      ] }";
    }
    s += list.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return s;
}

int AnimationFile::animationCount() const { return int(doc_["animations"].size()); }

std::string AnimationFile::animationName(int a) const
{
    const OrderedJson &x = animation(a);
    return x.contains("name") && x["name"].is_string() ? x["name"].get<std::string>() : "";
}

int AnimationFile::animationIndex(const std::string &name) const
{
    for (int a = 0; a < animationCount(); a++)
        if (animationName(a) == name)
            return a;
    return -1;
}

int AnimationFile::length(int a) const
{
    const OrderedJson &x = animation(a);
    return x.contains("length") && x["length"].is_number()
               ? std::max(1, int(std::lround(x["length"].get<double>() * FPS)))
               : FPS;
}

bool AnimationFile::loops(int a) const
{
    const OrderedJson &x = animation(a);
    return x.contains("loop") && x["loop"].is_boolean() && x["loop"].get<bool>();
}

int AnimationFile::trackCount(int a) const
{
    const OrderedJson &x = animation(a);
    return x.contains("tracks") ? int(x["tracks"].size()) : 0;
}

AnimationTrackInfo AnimationFile::track(int a, int t) const
{
    const OrderedJson &x = animation(a)["tracks"][size_t(t)];
    const auto text = [&](const char *key) {
        return x.contains(key) && x[key].is_string() ? x[key].get<std::string>() : std::string();
    };
    AnimationTrackInfo info;
    info.node = text("node");
    info.type = text("type");
    info.method = x.contains("method");
    info.member = text(info.method ? "method" : "property");
    info.step = x.contains("step") && x["step"].is_boolean() && x["step"].get<bool>();
    return info;
}

std::vector<AnimationKeyInfo> AnimationFile::keys(int a, int t) const
{
    std::vector<AnimationKeyInfo> out;
    const OrderedJson &x = animation(a)["tracks"][size_t(t)];
    if (!x.contains("keys") || !x["keys"].is_array())
        return out;
    for (const OrderedJson &k : x["keys"])
    {
        AnimationKeyInfo info;
        info.frame = frameOf(k);
        if (k.contains("value"))
            info.value = k["value"];
        if (k.contains("trans") && k["trans"].is_string())
            info.trans = k["trans"].get<std::string>();
        if (k.contains("ease") && k["ease"].is_string())
            info.ease = k["ease"].get<std::string>();
        out.push_back(info);
    }
    return out;
}

int AnimationFile::trackIndex(int a, const std::string &node, const std::string &member) const
{
    for (int t = 0; t < trackCount(a); t++)
    {
        const AnimationTrackInfo info = track(a, t);
        if (info.node == node && info.member == member)
            return t;
    }
    return -1;
}

int AnimationFile::addAnimation(const std::string &name)
{
    if (name.empty() || name.find('/') != std::string::npos || animationIndex(name) >= 0)
        return -1;
    begin();
    OrderedJson a = OrderedJson::object();
    a["name"] = name;
    a["length"] = 1;
    a["loop"] = false;
    a["tracks"] = OrderedJson::array();
    doc_["animations"].push_back(a);
    changed();
    return animationCount() - 1;
}

bool AnimationFile::renameAnimation(int a, const std::string &name)
{
    if (!validAnimation(a) || name.empty() || name.find('/') != std::string::npos || animationIndex(name) >= 0)
        return false;
    begin();
    animation(a)["name"] = name;
    changed();
    return true;
}

bool AnimationFile::removeAnimation(int a)
{
    if (!validAnimation(a))
        return false;
    begin();
    doc_["animations"].erase(size_t(a));
    changed();
    return true;
}

bool AnimationFile::setLength(int a, int frames)
{
    if (!validAnimation(a) || frames < 1 || frames > 65535 || frames == length(a))
        return false;
    begin();
    animation(a)["length"] = secondsOf(frames);
    OrderedJson &tracks = animation(a)["tracks"];
    for (OrderedJson &t : tracks)
        if (t.contains("keys"))
        {
            OrderedJson kept = OrderedJson::array();
            for (const OrderedJson &k : t["keys"])
                if (frameOf(k) <= frames)
                    kept.push_back(k);
            t["keys"] = kept;
        }
    // A track needs a key: one left with none goes.
    for (size_t t = tracks.size(); t-- > 0;)
        if (!tracks[t].contains("keys") || tracks[t]["keys"].empty())
            tracks.erase(t);
    changed();
    return true;
}

bool AnimationFile::setLoop(int a, bool loop)
{
    if (!validAnimation(a) || loop == loops(a))
        return false;
    begin();
    animation(a)["loop"] = loop;
    changed();
    return true;
}

int AnimationFile::addTrack(int a, const AnimationTrackInfo &info, int frame, const OrderedJson &value)
{
    if (!validAnimation(a) || info.node.empty() || info.member.empty() || frame < 0 || frame > length(a) ||
        trackIndex(a, info.node, info.member) >= 0)
        return -1;
    begin();
    OrderedJson t = OrderedJson::object();
    t["node"] = info.node;
    t["type"] = info.type;
    t[info.method ? "method" : "property"] = info.member;
    if (info.step && !info.method)
        t["step"] = true;
    OrderedJson k = OrderedJson::object();
    k["time"] = secondsOf(frame);
    if (!info.method)
        k["value"] = value;
    t["keys"] = OrderedJson::array({k});
    if (!animation(a).contains("tracks"))
        animation(a)["tracks"] = OrderedJson::array();
    animation(a)["tracks"].push_back(t);
    changed();
    return trackCount(a) - 1;
}

bool AnimationFile::removeTrack(int a, int t)
{
    if (!validTrack(a, t))
        return false;
    begin();
    animation(a)["tracks"].erase(size_t(t));
    changed();
    return true;
}

bool AnimationFile::setStep(int a, int t, bool step)
{
    if (!validTrack(a, t) || track(a, t).method || track(a, t).step == step)
        return false;
    begin();
    OrderedJson &x = animation(a)["tracks"][size_t(t)];
    if (step)
    {
        // "step" goes before "keys", as addTrack writes it.
        OrderedJson keys = x["keys"];
        x.erase("keys");
        x["step"] = true;
        x["keys"] = keys;
    }
    else
        x.erase("step");
    changed();
    return true;
}

bool AnimationFile::setKey(int a, int t, int frame, const OrderedJson &value)
{
    if (!validTrack(a, t) || frame < 0 || frame > length(a))
        return false;
    const bool method = track(a, t).method;
    begin();
    OrderedJson &keys = animation(a)["tracks"][size_t(t)]["keys"];
    for (OrderedJson &k : keys)
        if (frameOf(k) == frame)
        {
            if (!method)
                k["value"] = value;
            changed();
            return true;
        }
    OrderedJson k = OrderedJson::object();
    k["time"] = secondsOf(frame);
    if (!method)
        k["value"] = value;
    keys.push_back(k);
    sortKeys(keys);
    changed();
    return true;
}

bool AnimationFile::keyProperty(int a, const std::string &node, const std::string &type, const std::string &property,
                                int frame, const OrderedJson &value)
{
    if (!validAnimation(a) || frame < 0 || frame > length(a))
        return false;
    const int t = trackIndex(a, node, property);
    if (t >= 0)
        return setKey(a, t, frame, value);
    return addTrack(a, {node, type, property, false, false}, frame, value) >= 0;
}

bool AnimationFile::moveKeys(int a, const std::vector<AnimationKeyRef> &refs, int frames)
{
    if (!validAnimation(a) || frames == 0 || refs.empty())
        return false;
    // Keep every moved key inside 0 .. length: the whole selection stops at the edge.
    int lowest = length(a), highest = 0;
    for (const AnimationKeyRef &r : refs)
    {
        if (!validTrack(a, r.track) || r.key < 0 || r.key >= int(keys(a, r.track).size()))
            return false;
        const int f = keys(a, r.track)[size_t(r.key)].frame;
        lowest = std::min(lowest, f);
        highest = std::max(highest, f);
    }
    frames = std::clamp(frames, -lowest, length(a) - highest);
    if (frames == 0)
        return false;
    begin();
    std::set<int> tracks;
    for (const AnimationKeyRef &r : refs)
        tracks.insert(r.track);
    for (int t : tracks)
    {
        OrderedJson &list = animation(a)["tracks"][size_t(t)]["keys"];
        OrderedJson moved = OrderedJson::array(), stayed = OrderedJson::array();
        for (size_t k = 0; k < list.size(); k++)
        {
            const bool picked = std::find(refs.begin(), refs.end(), AnimationKeyRef{t, int(k)}) != refs.end();
            (picked ? moved : stayed).push_back(list[k]);
        }
        std::set<int> landing;
        for (OrderedJson &k : moved)
        {
            k["time"] = secondsOf(frameOf(k) + frames);
            landing.insert(frameOf(k));
        }
        OrderedJson out = OrderedJson::array();
        for (const OrderedJson &k : stayed)
            if (!landing.count(frameOf(k))) // a moved key on its frame replaces it
                out.push_back(k);
        for (const OrderedJson &k : moved)
            out.push_back(k);
        sortKeys(out);
        list = out;
    }
    changed();
    return true;
}

bool AnimationFile::removeKeys(int a, const std::vector<AnimationKeyRef> &refs)
{
    if (!validAnimation(a) || refs.empty())
        return false;
    begin();
    OrderedJson &tracks = animation(a)["tracks"];
    for (int t = trackCount(a) - 1; t >= 0; t--)
    {
        OrderedJson &list = tracks[size_t(t)]["keys"];
        for (int k = int(list.size()) - 1; k >= 0; k--)
            if (std::find(refs.begin(), refs.end(), AnimationKeyRef{t, k}) != refs.end())
                list.erase(size_t(k));
        if (list.empty()) // a track needs a key
            tracks.erase(size_t(t));
    }
    changed();
    return true;
}

bool AnimationFile::setCurve(int a, const std::vector<AnimationKeyRef> &refs, const std::string &trans,
                             const std::string &ease)
{
    const auto &tn = transNames(), &en = easeNames();
    if (!validAnimation(a) || refs.empty() || std::find(tn.begin(), tn.end(), trans) == tn.end() ||
        std::find(en.begin(), en.end(), ease) == en.end())
        return false;
    begin();
    for (const AnimationKeyRef &r : refs)
    {
        if (!validTrack(a, r.track) || track(a, r.track).method)
            continue;
        OrderedJson &list = animation(a)["tracks"][size_t(r.track)]["keys"];
        if (r.key < 0 || r.key >= int(list.size()))
            continue;
        OrderedJson &k = list[size_t(r.key)];
        // The converter's defaults are left out, so a plain key stays short.
        if (trans == "Linear")
            k.erase("trans");
        else
            k["trans"] = trans;
        if (ease == "InOut")
            k.erase("ease");
        else
            k["ease"] = ease;
    }
    changed();
    return true;
}

bool AnimationFile::setKeyValue(int a, AnimationKeyRef r, const OrderedJson &value)
{
    if (!validTrack(a, r.track) || track(a, r.track).method)
        return false;
    OrderedJson &list = animation(a)["tracks"][size_t(r.track)]["keys"];
    if (r.key < 0 || r.key >= int(list.size()))
        return false;
    begin();
    list[size_t(r.key)]["value"] = value;
    changed();
    return true;
}

void AnimationFile::undo()
{
    if (past_.empty())
        return;
    future_.push_back(std::move(doc_));
    doc_ = std::move(past_.back());
    past_.pop_back();
    changed();
}

void AnimationFile::redo()
{
    if (future_.empty())
        return;
    past_.push_back(std::move(doc_));
    doc_ = std::move(future_.back());
    future_.pop_back();
    changed();
}

void AnimationFile::begin()
{
    past_.push_back(doc_);
    future_.clear();
}

void AnimationFile::changed()
{
    revision_++;
    dirty_ = text() != savedText_;
}
