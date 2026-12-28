// --step: a program plays the game frame by frame. The game stands still until a request on stdin asks
// for something, one JSON object a line, and each is answered by one line on stdout (all the host's
// other output goes to stderr). For coding agents and test scripts, which can look at the game before
// they choose the next buttons; site/internals/pc-host.md, "Stepping".
//
//   {"ask":"step","frames":30,"hold":"Right"}    -> {"frame":29,"scenes":["play"]}
//        `hold` is what an input script holds (input_script.h): "A Right", "touch 40 96 -> 200 96"; without
//        it, nothing. "frame" is the last frame shown, counted from 0 as replays count.
//   {"ask":"capture","path":"build/look"}        -> {"saved":"build/look.png"}: both screens
//   {"ask":"quit"}, or the end of the input         the host quits
//   anything else                                   remote_messages.h: "tree", "node", "nodes", "set"
//
// A request that can't be done is answered with {"error":"why"}, and the game stays where it is.

#pragma once

class InputScript;

namespace step_session {

// Keeps stdout for the answers alone. Call before anything is printed.
void start();

// Answers requests until one asks for frames: `script` then holds their input, from `frame` (the next
// to run) to `lastFrame`. False: quit.
bool next(int frame, InputScript &script, int &lastFrame);

} // namespace step_session
