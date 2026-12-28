#include "duality/pc_tools/remote_link.h"
#include "duality/app.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/pc_tools/remote_answers.h"
#include "duality/pc_tools/remote_messages.h"
#include <cstdio>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

std::mutex requestsLock;
std::vector<std::string> requests; // read, not yet answered

} // namespace

namespace remote_link {

void start()
{
    // Detached: it waits in getline until the editor closes the pipe, or the host exits under it.
    std::thread([] {
        std::string line;
        while (std::getline(std::cin, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            std::lock_guard<std::mutex> lock(requestsLock);
            requests.push_back(std::move(line));
        }
    }).detach();
}

void answerRequests()
{
    std::vector<std::string> now;
    {
        std::lock_guard<std::mutex> lock(requestsLock);
        now.swap(requests);
    }
    if (now.empty())
        return;
    const remote_answers::SceneRoots roots{app::stage().tree(Engine::Main).root(),
                                           app::stage().tree(Engine::Sub).root()};
    for (const std::string &request : now)
        std::printf("%c%s\n", remote_messages::ANSWER_MARK, remote_answers::answer(roots, request).c_str());
    std::fflush(stdout);
}

void reportPlace(const std::string &place)
{
    static std::string sent;
    if (place == sent)
        return;
    sent = place;
    std::printf("%c%s\n", remote_messages::ANSWER_MARK, place.c_str());
    std::fflush(stdout);
}

} // namespace remote_link
