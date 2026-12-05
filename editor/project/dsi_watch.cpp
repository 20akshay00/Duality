// See dsi_watch.h.

#include "editor/project/dsi_watch.h"

void DsiWatch::toggle(OutputLog &log)
{
    if (watcher_.running())
    {
        watcher_.stop();
        log.info("DSi: stopped watching");
        return;
    }
    log.info("DSi: watching (Project > Watch the DSi turns it off)");
    watcher_.start("", [this](const remote::WatchEvent &event) {
        std::lock_guard lock(mutex_);
        pending_.push_back(event);
    });
}

std::optional<std::vector<BuildProblem>> DsiWatch::poll(OutputLog &log)
{
    std::vector<remote::WatchEvent> events;
    {
        std::lock_guard lock(mutex_);
        events.swap(pending_);
    }
    std::optional<std::vector<BuildProblem>> problems;
    for (const remote::WatchEvent &event : events)
    {
        if (!event.isMessage)
        {
            log.info("DSi: " + event.status);
            continue;
        }
        const remote::WatchMessage &message = event.message;
        if (message.kind == remote::WatchKind::Frames)
            continue;
        const std::string line = remote::describeWatchMessage(message);
        if (line.empty())
            continue;
        if (message.kind == remote::WatchKind::Panic)
        {
            log.error("DSi: " + line);
            BuildProblem problem;
            problem.file = message.panicFile;
            problem.line = message.panicLine;
            problem.message = "panic on the DSi: " + message.text;
            problems = std::vector<BuildProblem>{problem};
            continue;
        }
        if (message.kind == remote::WatchKind::Program)
            problems = std::vector<BuildProblem>{}; // a new run: the last panic is history
        if (message.kind == remote::WatchKind::Dropped)
            log.warning("DSi: " + line);
        else
            log.info("DSi: " + line);
    }
    return problems;
}
