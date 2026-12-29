// See dsi_watch.h.

#include "editor/project/builds/dsi_watch.h"

void DsiWatch::toggle(OutputLog &log)
{
    if (watcher_.running())
    {
        watcher_.stop();
        log.info("DSi: stopped watching");
        return;
    }
    log.info("DSi: watching (Project > Watch the DSi turns it off)");
    start("");
}

std::optional<std::string> DsiWatch::takeProgramStarted()
{
    std::optional<std::string> out;
    out.swap(programStarted_);
    return out;
}

bool DsiWatch::receiverRunning() const
{
    return program_ == dsi_link::RECEIVER_PROGRAM;
}

void DsiWatch::ensureWatching(const std::string &mac, OutputLog &log)
{
    if (watcher_.running())
        return;
    log.info("DSi: watching (Project > Watch the DSi turns it off)");
    start(mac);
}

void DsiWatch::start(const std::string &mac)
{
    watcher_.start(mac, [this](const dsi_link::WatchEvent &event) {
        std::lock_guard lock(mutex_);
        pending_.push_back(event);
    });
}

std::optional<std::vector<BuildProblem>> DsiWatch::poll(OutputLog &log)
{
    std::vector<dsi_link::WatchEvent> events;
    {
        std::lock_guard lock(mutex_);
        events.swap(pending_);
    }
    std::optional<std::vector<BuildProblem>> problems;
    for (const dsi_link::WatchEvent &event : events)
    {
        if (!event.isMessage)
        {
            log.info("DSi: " + event.status);
            continue;
        }
        const dsi_link::WatchMessage &message = event.message;
        if (message.kind == dsi_link::WatchKind::Frames)
        {
            if (!receiverRunning()) // dlreceive's own frames say nothing about the game
                frames_.add(message.frames);
            continue;
        }
        const std::string line = dsi_link::describeWatchMessage(message);
        if (line.empty())
            continue;
        if (message.kind == dsi_link::WatchKind::Panic)
        {
            log.error("DSi: " + line);
            BuildProblem problem;
            problem.file = message.panicFile;
            problem.line = message.panicLine;
            problem.message = "panic on the DSi: " + message.text;
            problems = std::vector<BuildProblem>{problem};
            continue;
        }
        if (message.kind == dsi_link::WatchKind::Program)
        {
            problems = std::vector<BuildProblem>{}; // a new run: the last panic is history
            frames_.clear();                        // and so are the last one's figures
            program_ = message.text;
            programStarted_ = message.text;
        }
        if (message.kind == dsi_link::WatchKind::Dropped)
            log.warning("DSi: " + line);
        else
            log.info("DSi: " + line);
    }
    return problems;
}
