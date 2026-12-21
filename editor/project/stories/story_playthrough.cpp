#include "editor/project/stories/story_playthrough.h"
#include "duality/nodes/dialogue/story_functions.h"

#include "duality/asset_pipeline/fonts/latin1_text.h" // stories hold Latin-1; ImGui draws UTF-8
#include "duality/asset_pipeline/fonts/markup_baker.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <exception>

namespace {

// A save of a dialogue story is a few hundred bytes to a few KB (D3's measurements); this is room
// to spare, trimmed to the size written.
constexpr int SAVE_ROOM = 64 * 1024;

// Far above any line's cost: the editor fetches a whole line at once.
constexpr uint32_t WHOLE_LINE_BUDGET = 1000000;

} // namespace

StoryPlaythrough::~StoryPlaythrough()
{
    story_.close();
    if (gameFlags() == &flags_)
        useGameFlags(nullptr);
}

void StoryPlaythrough::load(const std::string &name, std::vector<uint8_t> compiled, const std::string &knot)
{
    name_ = name;
    compiled_ = std::move(compiled);
    restart(knot);
}

void StoryPlaythrough::restart(const std::string &knot)
{
    story_.close();
    transcript_.clear();
    choices_.clear();
    steps_.clear();
    ended_ = false;
    error_.clear();
    peaks_.clear();
    if (compiled_.empty())
        return;
    try
    {
        // openBytes takes a new[] copy: the story keeps it until close().
        uint8_t *bytes = new uint8_t[compiled_.size()];
        std::copy(compiled_.begin(), compiled_.end(), bytes);
        story_.openBytes(name_.c_str(), bytes, int(compiled_.size()));
        useItemBag(story_, &bag_);
        useGameFlags(&flags_); // the editor plays one story at a time
        if (!story_.start(knot.c_str()))
            return stop("the story has no knot '" + knot + "'");
    }
    catch (const std::exception &e)
    {
        return stop(e.what());
    }
    catch (...)
    {
        return stop("the engine stopped");
    }
    run();
}

void StoryPlaythrough::choose(int index)
{
    if (index < 0 || index >= int(choices_.size()) || !error_.empty())
        return;
    try
    {
        Step step;
        step.save.resize(SAVE_ROOM);
        step.save.resize(size_t(story_.save(step.save.data(), SAVE_ROOM)));
        step.transcriptSize = transcript_.size();
        step.bag = bag_;
        step.flags = flags_;
        transcript_.push_back({true, choices_[size_t(index)], {}});
        story_.choose(index);
        steps_.push_back(std::move(step));
    }
    catch (const std::exception &e)
    {
        return stop(e.what());
    }
    catch (...)
    {
        return stop("the engine stopped");
    }
    choices_.clear();
    run();
}

void StoryPlaythrough::stepBack()
{
    if (steps_.empty())
        return;
    Step step = std::move(steps_.back());
    steps_.pop_back();
    transcript_.resize(step.transcriptSize);
    bag_ = step.bag;
    flags_ = step.flags;
    error_.clear();
    ended_ = false;
    try
    {
        if (!story_.restore(step.save.data(), int(step.save.size())))
            return stop("the save taken before that choice can't be read back");
    }
    catch (const std::exception &e)
    {
        return stop(e.what());
    }
    catch (...)
    {
        return stop("the engine stopped");
    }
    choices_.clear();
    for (int i = 0; i < story_.choiceCount(); i++)
        choices_.push_back(utf8FromLatin1(unbakeMarkup(story_.choiceText(i))));
}

void StoryPlaythrough::run()
{
    try
    {
        for (int lines = 0;;)
        {
            switch (story_.phase())
            {
            case LoadedStory::Phase::Fetching:
                if (story_.fetch(WHOLE_LINE_BUDGET))
                {
                    Entry entry{false, utf8FromLatin1(unbakeMarkup(story_.line())), {}};
                    for (int i = 0; i < story_.tagCount(); i++)
                        entry.tags.push_back(story_.tagAt(i));
                    transcript_.push_back(std::move(entry));
                    samplePeaks();
                    if (++lines == MAX_LINES_PER_RUN)
                        return stop("stopped after " + std::to_string(MAX_LINES_PER_RUN) +
                                    " lines without a choice (does the story loop on its own?)");
                    story_.advance();
                }
                break;
            case LoadedStory::Phase::Line:
            case LoadedStory::Phase::Waiting:
                story_.advance();
                break;
            case LoadedStory::Phase::Choices:
                samplePeaks();
                for (int i = 0; i < story_.choiceCount(); i++)
                    choices_.push_back(utf8FromLatin1(unbakeMarkup(story_.choiceText(i))));
                return;
            case LoadedStory::Phase::Ended:
                ended_ = true;
                return;
            }
        }
    }
    catch (const std::exception &e)
    {
        stop(e.what());
    }
    catch (...)
    {
        stop("the engine stopped");
    }
}

void StoryPlaythrough::stop(const std::string &why)
{
    error_ = why;
    choices_.clear();
}

std::string StoryPlaythrough::valueText(const StoryVariable &variable) const
{
    if (!story_.isOpen())
        return "";
    const char *name = variable.name.c_str();
    switch (variable.kind)
    {
    case StoryVariable::Kind::Int: return std::to_string(story_.getInt(name));
    case StoryVariable::Kind::Bool: return story_.getBool(name) ? "true" : "false";
    case StoryVariable::Kind::String: return story_.getString(name);
    default: return "";
    }
}

bool StoryPlaythrough::setValue(const StoryVariable &variable, const std::string &text)
{
    if (!story_.isOpen() || !error_.empty())
        return false;
    const char *name = variable.name.c_str();
    switch (variable.kind)
    {
    case StoryVariable::Kind::Int:
    {
        char *end = nullptr;
        const long value = std::strtol(text.c_str(), &end, 10);
        if (text.empty() || *end != 0 || value < INT32_MIN || value > INT32_MAX)
            return false;
        return story_.setInt(name, int32_t(value));
    }
    case StoryVariable::Kind::Bool:
        if (text != "true" && text != "false")
            return false;
        return story_.setBool(name, text == "true");
    case StoryVariable::Kind::String:
        try
        {
            return story_.setString(name, text.c_str());
        }
        catch (...) // the string block full
        {
            return false;
        }
    default: return false;
    }
}

void StoryPlaythrough::samplePeaks()
{
    if (!story_.isOpen())
        return;
    LoadedStory::LimitUse uses[16];
    const int n = std::min(story_.limitUses(uses, 16), 16);
    peaks_.resize(size_t(n), 0);
    for (int i = 0; i < n; i++)
        peaks_[size_t(i)] = std::max(peaks_[size_t(i)], uses[i].used);
}

std::vector<StoryPlaythrough::LimitRow> StoryPlaythrough::limits() const
{
    if (!story_.isOpen())
        return {};
    LoadedStory::LimitUse uses[16];
    const int n = std::min(story_.limitUses(uses, 16), 16);
    std::vector<LimitRow> rows;
    for (int i = 0; i < n; i++)
    {
        const int peak = size_t(i) < peaks_.size() ? std::max(peaks_[size_t(i)], uses[i].used) : uses[i].used;
        rows.push_back({uses[i].setting, uses[i].used, peak, uses[i].capacity});
    }
    return rows;
}

void StoryPlaythrough::setItemCount(const ItemDef &item, int count)
{
    const int now = bag_.count(item.hash);
    if (count > now)
        bag_.add(item.hash, count - now);
    else if (count < now)
        bag_.remove(item.hash, now - count);
}
