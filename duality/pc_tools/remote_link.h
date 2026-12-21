// The PC host's end of the editor's Remote tree (--remote; remote_messages.h): a thread reads the
// editor's requests from stdin, and the frame loop answers them between frames on stdout, so the
// game's nodes are only touched on the game's own thread. PC only.
#pragma once

namespace remote_link {
// Starts the thread reading stdin (pc_tools::install, with --remote).
void start();
// Answers the requests read since the last call (the answerEditor hook).
void answerRequests();
} // namespace remote_link
