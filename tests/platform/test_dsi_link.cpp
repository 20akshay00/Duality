// Tests for platform/dsi_link: the newest events kept, the request taken once.

#include "duality/platform/dsi_link.h"
#include "tests/check.h"

#include <cstdio>
#include <cstring>
#include <string>

TEST(dsi_link_keeps_the_newest_events)
{
    const uint32_t serialBefore = dsi_link::status().eventSerial;
    for (int i = 0; i < dsi_link::EVENT_LINES + 2; i++)
    {
        char line[16];
        std::snprintf(line, sizeof line, "event %d", i);
        dsi_link::addEvent(line);
    }
    const dsi_link::Status &s = dsi_link::status();
    CHECK(s.eventCount == dsi_link::EVENT_LINES);
    CHECK(s.eventSerial == serialBefore + dsi_link::EVENT_LINES + 2);
    CHECK(std::strcmp(s.events[0], "event 2") == 0); // the two oldest are gone
    CHECK(std::strcmp(s.events[dsi_link::EVENT_LINES - 1], "event 6") == 0);

    // A long line is cut to EVENT_CHARS.
    dsi_link::addEvent(std::string(100, 'x').c_str());
    CHECK(std::strlen(s.events[dsi_link::EVENT_LINES - 1]) == size_t(dsi_link::EVENT_CHARS));
}

TEST(dsi_link_request_is_taken_once)
{
    CHECK(dsi_link::takeRequest() == dsi_link::Request::None);
    dsi_link::request(dsi_link::Request::QuitToMenu);
    dsi_link::request(dsi_link::Request::RunLastBuild); // the newest wins
    CHECK(dsi_link::takeRequest() == dsi_link::Request::RunLastBuild);
    CHECK(dsi_link::takeRequest() == dsi_link::Request::None);
}
