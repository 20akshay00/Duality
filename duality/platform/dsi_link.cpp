#include "duality/platform/dsi_link.h"

#include <cstring>

namespace dsi_link {

namespace {

Status status_;
Request waiting_ = Request::None;

} // namespace

const Status &status() { return status_; }
Status &writableStatus() { return status_; }

void request(Request what) { waiting_ = what; }

Request takeRequest()
{
    const Request what = waiting_;
    waiting_ = Request::None;
    return what;
}

void addEvent(const char *line)
{
    if (status_.eventCount == EVENT_LINES)
    {
        std::memmove(status_.events[0], status_.events[1], sizeof status_.events[0] * (EVENT_LINES - 1));
        status_.eventCount--;
    }
    char *to = status_.events[status_.eventCount++];
    std::strncpy(to, line, EVENT_CHARS);
    to[EVENT_CHARS] = '\0';
    status_.eventSerial++;
}

} // namespace dsi_link
