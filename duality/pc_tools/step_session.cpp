#include "duality/pc_tools/step_session.h"
#include "duality/app.h"
#include "duality/core/input/input_script.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/pc_tools/remote_answers.h"
#include "duality/pc_tools/scene_files.h"
#include "duality/platform/pc/screen_capture.h"
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

using json = nlohmann::json;

namespace {

constexpr int MOST_FRAMES = 1'000'000; // in one step, as --capture's limit
std::FILE *answers = nullptr;

void reply(const std::string &line)
{
    std::fprintf(answers, "%s\n", line.c_str());
    std::fflush(answers);
}

void reply(const json &answer) { reply(answer.dump(-1, ' ', false, json::error_handler_t::replace)); }

// "" when `script` holds the step's input, else why not.
std::string readStep(const json &request, int frame, InputScript &script, int &lastFrame)
{
    const json frames = request.value("frames", json(1)), hold = request.value("hold", json(""));
    if (!frames.is_number_integer() || frames.get<int64_t>() < 1 || frames.get<int64_t>() > MOST_FRAMES)
        return "\"frames\" is a whole number from 1 to " + std::to_string(MOST_FRAMES);
    if (!hold.is_string() || hold.get<std::string>().find_first_of("\n#") != std::string::npos)
        return "\"hold\" is text such as \"A Right\" or \"touch 128 96\"";
    const std::string held = hold.get<std::string>();
    const int last = frame + frames.get<int>() - 1;
    std::string line;
    if (held.find_first_not_of(" \t") != std::string::npos)
        line = std::to_string(frame) + "-" + std::to_string(last) + " " + held;
    InputScript read;
    std::vector<std::string> errors;
    if (!InputScript::parse(line, read, errors))
        return errors.front().substr(errors.front().find(": ") + 2); // without its "line 1: "
    script = read;
    lastFrame = last;
    return "";
}

} // namespace

namespace step_session {

void start()
{
    std::fflush(stdout);
#ifdef _WIN32
    answers = _fdopen(_dup(1), "wb");
    _dup2(2, 1);
#else
    answers = fdopen(dup(1), "w");
    dup2(2, 1);
#endif
}

bool next(int frame, InputScript &script, int &lastFrame)
{
    if (frame > 0)
        reply(json{{"frame", frame - 1}, {"scenes", scene_files::running()}});
    std::string line;
    while (std::getline(std::cin, line))
    {
        if (line.find_first_not_of(" \t\r") == std::string::npos)
            continue;
        const json request = json::parse(line, nullptr, false);
        const std::string ask = request.is_object() && request.contains("ask") && request["ask"].is_string()
                                    ? request["ask"].get<std::string>()
                                    : "";
        if (ask == "quit")
            return false;
        if (ask == "step")
        {
            const std::string problem = readStep(request, frame, script, lastFrame);
            if (problem.empty())
                return true;
            reply(json{{"error", problem}});
        }
        else if (ask == "capture")
        {
            std::string path = request.contains("path") && request["path"].is_string() ? request["path"].get<std::string>() : "";
            if (!path.ends_with(".png"))
                path += ".png";
            const std::string problem = path == ".png" ? "\"path\" names the picture to write"
                                        : frame == 0   ? "no frame has been shown yet: step first"
                                                       : pc_host::saveScreens(path);
            reply(problem.empty() ? json{{"saved", path}} : json{{"error", problem}});
        }
        else
            reply(remote_answers::answer({app::stage().tree(Engine::Main).root(), app::stage().tree(Engine::Sub).root()}, line));
    }
    return false;
}

} // namespace step_session
