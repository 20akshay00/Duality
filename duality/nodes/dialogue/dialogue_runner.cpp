#include "duality/nodes/dialogue/dialogue_runner.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/dialogue/story_functions.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/story/loaded_story.h"
#include "duality/translation/string_table.h"

#include <cstring>

DL_TYPE(DialogueRunner,
        DL_FIELD(story),
        DL_FIELD(autostart),
        DL_FIELD(knot),
        DL_SIGNAL(lineShown),
        DL_SIGNAL(choicesOffered),
        DL_SIGNAL(tagged),
        DL_SIGNAL(ended),
        DL_METHOD(start),
        DL_METHOD(advance),
        DL_METHOD(choose));

using Phase = LoadedStory::Phase;

DialogueRunner *DialogueRunner::firstPlaying_ = nullptr;

DialogueRunner *DialogueRunner::playing(const char *story)
{
    for (DialogueRunner *r = firstPlaying_; r; r = r->nextPlaying_)
        if (std::strcmp(r->story, story) == 0)
            return r;
    return nullptr;
}

LoadedStory &DialogueRunner::story_() const
{
    DL_ASSERT(story && story[0], "DialogueRunner '%s': no story set", name());
    DL_ASSERT(loaded_ || !isInsideTree(), "DialogueRunner '%s': no story '%s' (dialogue/%s.ink in the game's folder)",
              name(), story, story);
    DL_ASSERT(loaded_, "DialogueRunner '%s': used outside the tree (its story is loaded when it enters)", name());
    return *loaded_;
}

void DialogueRunner::useItemBag(AnyItemBag &bag)
{
    itemBag_ = &bag;
    if (loaded_)
        ::useItemBag(*loaded_, &bag);
}

void DialogueRunner::useGameFlags(AnyGameFlags &flags) { ::useGameFlags(&flags); }

void DialogueRunner::engineEnterTree()
{
    // A missing story stops the game only when it is used (story_()): the editor's preview has
    // no story files, and a scene with a runner must still show there.
    loaded_ = story && story[0] ? story::load(story, translation::language()) : nullptr;
    if (!loaded_)
    {
        debug::log("DialogueRunner '%s': no story '%s' (dialogue/%s.ink); it stays silent", name(), story, story);
        return;
    }
    DL_ASSERT(!loaded_->held, "DialogueRunner '%s': another runner in the tree plays '%s' already", name(), story);
    loaded_->held = true;
    if (itemBag_)
        ::useItemBag(*loaded_, itemBag_);
    else if (!loaded_->hasFunctions()) // bound, so a call without a bag names the fix
        ::useItemBag(*loaded_, nullptr);
    nextPlaying_ = firstPlaying_;
    firstPlaying_ = this;
    // A story carried over from another scene: choices still on offer are offered again (to this
    // scene's views); a story that ended doesn't end twice.
    announced_ = loaded_->phase() == Phase::Ended;
    if (autostart)
        start(knot);
}

void DialogueRunner::engineExitTree()
{
    if (loaded_)
    {
        loaded_->held = false;
        for (DialogueRunner **at = &firstPlaying_; *at; at = &(*at)->nextPlaying_)
            if (*at == this)
            {
                *at = nextPlaying_;
                break;
            }
        nextPlaying_ = nullptr;
    }
    loaded_ = nullptr;
}

void DialogueRunner::engineProcess()
{
    if (loaded_)
        pump();
}

void DialogueRunner::start(const char *where)
{
    const bool found = story_().start(where);
    DL_ASSERT(found, "DialogueRunner '%s': story '%s' has no knot '%s'", name(), story, where);
    announced_ = false;
    pump();
}

void DialogueRunner::advance()
{
    LoadedStory &s = story_();
    if (s.phase() != Phase::Line && s.phase() != Phase::Waiting)
        return;
    s.advance();
    announced_ = false;
    pump();
}

void DialogueRunner::choose(int index)
{
    story_().choose(index);
    announced_ = false;
    pump();
}

void DialogueRunner::pump()
{
    LoadedStory &s = story_();
    // A line with only tags has no text: its tags are emitted and the next line fetched at once.
    // Bounded: each pass either ends the fetch for this frame or uses up a line.
    for (int lines = 0; lines < 8; lines++)
    {
        if (s.phase() == Phase::Fetching)
        {
            if (!s.fetch(FETCH_BUDGET_MICROS))
            {
                idle_frames::requestFrame();
                return; // more next frame
            }
            for (int i = 0; i < s.tagCount(); i++)
            {
                // "speaker: wizard" -> "speaker", "wizard". The name is copied: the tag is the story's.
                const char *t = s.tagAt(i);
                while (*t == ' ')
                    t++;
                const char *colon = std::strchr(t, ':');
                char tagName[32];
                size_t length = colon ? size_t(colon - t) : std::strlen(t);
                while (length > 0 && t[length - 1] == ' ')
                    length--;
                length = length < sizeof tagName - 1 ? length : sizeof tagName - 1;
                std::memcpy(tagName, t, length);
                tagName[length] = 0;
                const char *value = colon ? colon + 1 : "";
                while (*value == ' ')
                    value++;
                tagged.emit(tagName, value);
            }
            if (s.line()[0] == 0)
            {
                s.advance();
                continue;
            }
            lineShown.emit(s.line());
            return;
        }
        if (announced_)
            return;
        if (s.phase() == Phase::Choices)
        {
            announced_ = true;
            choicesOffered.emit(s.choiceCount());
        }
        else if (s.phase() == Phase::Ended)
        {
            announced_ = true;
            ended.emit();
        }
        return;
    }
}

const char *DialogueRunner::line() const { return story_().line(); }
const char *DialogueRunner::tag(const char *tagName) const { return story_().tag(tagName); }
int DialogueRunner::choiceCount() const { return story_().choiceCount(); }
const char *DialogueRunner::choiceText(int index) const { return story_().choiceText(index); }

bool DialogueRunner::isRunning() const
{
    return loaded_ && loaded_->phase() != Phase::Ended && (loaded_->phase() != Phase::Waiting || loaded_->line()[0]);
}

int DialogueRunner::getInt(const char *variable, int fallback) const { return story_().getInt(variable, fallback); }
bool DialogueRunner::setInt(const char *variable, int value) { return story_().setInt(variable, value); }
bool DialogueRunner::getBool(const char *variable, bool fallback) const
{
    return story_().getBool(variable, fallback);
}
bool DialogueRunner::setBool(const char *variable, bool value) { return story_().setBool(variable, value); }
const char *DialogueRunner::getString(const char *variable, const char *fallback) const
{
    return story_().getString(variable, fallback);
}
bool DialogueRunner::setString(const char *variable, const char *value) { return story_().setString(variable, value); }

int DialogueRunner::save(uint8_t *out, int capacity) const { return story_().save(out, capacity); }

bool DialogueRunner::restore(const uint8_t *data, int size)
{
    const bool restored = story_().restore(data, size);
    announced_ = story_().phase() == Phase::Ended; // choices on offer are offered again
    return restored;
}

void DialogueRunner::unloadStory(const char *storyName) { story::unload(storyName); }

void DialogueRunner::reloadStory()
{
    if (!isInsideTree())
    {
        story::unload(story); // the next time it enters, it loads the current language's
        return;
    }
    engineExitTree(); // lets go of the story, so it can be unloaded
    story::unload(story);
    const bool wasAutostart = autostart;
    autostart = false; // the game starts it (it reloads after a language change, not a scene change)
    engineEnterTree();
    autostart = wasAutostart;
}
