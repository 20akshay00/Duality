#include "duality/replay_checks.h"

#include "duality/app.h"
#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/core/input/input_script.h"
#include "duality/core/random.h"
#include "duality/frame_watch.h"
#include "duality/nodes/lockstep/state_checksum.h"
#include "duality/platform/platform.h"
#include "duality/save/save.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

struct ReplayCheckRuns
{
    int runs = 0;
};
DL_SAVE(ReplayCheckRuns, runs)

namespace {

constexpr const char *REPORT_FILE = "duality_checks.txt";
constexpr int REPEAT_FRAMES = 600; // the finished report goes to the log again this often: Wi-Fi may join late

struct Check
{
    std::string scene, other; // `other`: the second screen's, or empty
    std::string scriptName;
    InputScript script;
    int lastFrame = 0;
    std::vector<std::string> erase;
};

struct Checks
{
    std::vector<Check> list;
    std::vector<std::string> problems;
    std::vector<std::string> report;
    int running = -1;
};
// Function-local: startReplayChecks runs during static initialisation.
Checks &checks()
{
    static Checks c;
    return c;
}

void report(const std::string &line)
{
    Checks &c = checks();
    c.report.push_back(line);
    debug::log("%s", line.c_str());
    std::string all;
    for (const std::string &l : c.report)
        all += l + "\n";
    platform::writeCardFile(REPORT_FILE, reinterpret_cast<const uint8_t *>(all.data()), int(all.size()));
}

uint32_t checksumOf(Engine engine)
{
    const Node *root = app::stage().tree(engine).root();
    return root ? lockstep::stateChecksum(*root, Random::game()) : 0;
}

void applyCheck(int frame, input::RawInput &raw) { checks().list[size_t(checks().running)].script.apply(frame, raw); }

const char *checkEnded();

void startNext()
{
    Checks &c = checks();
    c.running++;
    const Check &check = c.list[size_t(c.running)];
    for (const std::string &slot : check.erase)
        save::erase(slot.c_str());
    // Before it runs: the last line then names the check that hung or stopped with a message.
    char line[96];
    std::snprintf(line, sizeof line, "start %d/%d %s", c.running + 1, int(c.list.size()), check.scriptName.c_str());
    report(line);
    app::startOver(check.scene.c_str(), check.other.c_str(),
                   {applyCheck, check.lastFrame, check.scriptName.c_str(), checkEnded});
}

void repeatReport(int frame, input::RawInput &)
{
    if (frame > 0 && frame % REPEAT_FRAMES == 0)
        for (const std::string &line : checks().report)
            debug::log("%s", line.c_str());
}

const char *checkEnded()
{
    Checks &c = checks();
    const Check &check = c.list[size_t(c.running)];
    const FrameWatch &watch = app::frameWatch();
    char times[200], line[320];
    std::snprintf(line, sizeof line, "state %s %08x %08x", check.scriptName.c_str(), unsigned(checksumOf(Engine::Main)),
                  unsigned(checksumOf(Engine::Sub)));
    report(line);
    FrameWatch::summarize(watch.worstSecond(), times, sizeof times);
    std::snprintf(line, sizeof line, "times %s dropped %u in all; worst second: %s", check.scriptName.c_str(),
                  unsigned(watch.dropped()), times);
    report(line);
    FrameWatch::summarize(watch.worstFrame(), times, sizeof times);
    std::snprintf(line, sizeof line, "times %s %s", check.scriptName.c_str(), times);
    report(line);
    if (c.running + 1 < int(c.list.size()))
    {
        startNext();
        return nullptr;
    }
    report("end");
    app::playReplay({repeatReport, 0x7FFFFFFF, "report", nullptr});
    return "all checks ran: duality_checks";
}

void firstFrame(int, input::RawInput &)
{
    Checks &c = checks();
    DL_ASSERT(c.problems.empty(), "checks: %s", c.problems.front().c_str());
    ReplayCheckRuns runs;
    const save::Result loaded = save::load(runs, "runs");
    runs.runs++;
    const save::Result stored = save::store(runs, "runs");
    char line[96];
    std::snprintf(line, sizeof line, "runs %d (load %s, store %s)", runs.runs, save::resultName(loaded),
                  save::resultName(stored));
    report(line);
}

const char *firstFrameEnded()
{
    startNext();
    return nullptr;
}

// One line of the list, or a problem.
void readLine(const std::string &line, int number, const ReplayCheckScript *scripts, int count)
{
    Checks &c = checks();
    auto problem = [&](const std::string &what) {
        c.problems.push_back("line " + std::to_string(number) + " of the list: " + what);
    };
    std::istringstream words(line.substr(0, line.find('#')));
    Check check;
    if (!(words >> check.scene))
        return;
    if (!(words >> check.scriptName))
        return problem("a scene and a script are needed");
    if (const size_t plus = check.scene.find('+'); plus != std::string::npos)
    {
        check.other = check.scene.substr(plus + 1);
        check.scene.resize(plus);
    }
    const ReplayCheckScript *script = nullptr;
    for (int i = 0; i < count; i++)
        if (check.scriptName == scripts[i].name)
            script = &scripts[i];
    if (!script)
        return problem("no script " + check.scriptName);
    std::vector<std::string> errors;
    if (!InputScript::parse(script->text, check.script, errors))
        return problem(check.scriptName + ", " + errors.front());
    check.lastFrame = check.script.lastFrame();
    for (int f = 0; f <= check.lastFrame; f++)
        if (check.script.lidClosedAt(f))
            return problem(check.scriptName + " closes the lid, which nothing on a console could open again");
    for (std::string word; words >> word;)
    {
        if (word.rfind("erase=", 0) == 0)
        {
            std::istringstream slots(word.substr(6));
            for (std::string slot; std::getline(slots, slot, ',');)
                check.erase.push_back(slot);
        }
        else if (word.find_first_not_of("0123456789") == std::string::npos)
            check.lastFrame = std::max(check.lastFrame, std::atoi(word.c_str()));
        else
            return problem("'" + word + "' is neither a frame number nor erase=SLOT,...");
    }
    c.list.push_back(std::move(check));
}

} // namespace

bool startReplayChecks(const char *list, const ReplayCheckScript *scripts, int count)
{
    std::istringstream lines(list);
    int number = 0;
    for (std::string line; std::getline(lines, line);)
        readLine(line, ++number, scripts, count);
    if (checks().list.empty() && checks().problems.empty())
        checks().problems.push_back("the list is empty");
    app::playReplay({firstFrame, 0, "checks", firstFrameEnded});
    return true;
}
