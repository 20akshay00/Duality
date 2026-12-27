#include "duality/input_replay.h"

#include "duality/app.h"
#include "duality/core/assert.h"
#include "duality/core/input/input_script.h"

#include <string>
#include <vector>

namespace {

// Function-local statics: startReplay runs during static initialisation, in any order with this file's.
InputScript &script()
{
    static InputScript s;
    return s;
}
std::vector<std::string> &problems()
{
    static std::vector<std::string> p;
    return p;
}
const char *name_ = "";
void (*startProfile_)() = nullptr;
const char *(*finishProfile_)(int frames) = nullptr;

void applyReplay(int frame, input::RawInput &raw)
{
    if (frame == 0) // panics wait for the first frame: the screens work by then
    {
        DL_ASSERT(problems().empty(), "replay %s: %s", name_, problems().front().c_str());
        for (int f = 0; f <= script().lastFrame(); f++)
            DL_ASSERT(!script().lidClosedAt(f), "replay %s: frame %d closes the lid, which a replay on the DS "
                                                "can't open again", name_, f);
        if (startProfile_)
            startProfile_();
    }
    script().apply(frame, raw);
}

const char *replayEnded() { return finishProfile_ ? finishProfile_(script().lastFrame() + 1) : nullptr; }

} // namespace

bool startReplay(const char *scriptText, const char *name)
{
    name_ = name;
    InputScript::parse(scriptText, script(), problems());
    app::playReplay({applyReplay, script().lastFrame(), name, replayEnded});
    return true;
}

bool profileReplay(void (*start)(), const char *(*finish)(int frames))
{
    startProfile_ = start;
    finishProfile_ = finish;
    return true;
}
