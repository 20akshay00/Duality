// The PC host's pictures of the game, for --capture and for a session that steps it (--step). PC only.

#pragma once

#include <string>

namespace pc_host {

// Both screens as the console shows them (top above bottom) in one 256x384 PNG, its folder made if
// missing. "" when written, else why not.
std::string saveScreens(const std::string &path);

} // namespace pc_host
