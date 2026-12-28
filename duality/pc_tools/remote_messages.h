// The messages between the editor and the PC host during Play, for the editor's Remote tree and
// its live Inspector (F12b; docs/archive/architecture.md, "The Remote tree"). The editor starts the host with
// --remote and writes requests to its stdin; the host answers on stdout, between its log lines,
// each answer one line starting with ANSWER_MARK (the editor's Output hides those). Requests and
// answers are one JSON object a line. The transport stays out of this file, so a DSi over Wi-Fi
// could answer the same messages.
//
//   editor -> game                                   game -> editor
//   {"ask":"tree"}                                   {"tree":[ROOT, ...]}
//                                                      ROOT/NODE: {"id":N,"name":"Hud","type":"CanvasLayer",
//                                                                  "children":[NODE, ...]}; a root has "engine"
//   {"ask":"node","id":N}                            {"node":N,"type":"Enemy","values":{"speed":2.5, ...},
//                                                     "readOnly":["texture", ...]}  or  {"node":N,"gone":true}
//   {"ask":"set","id":N,"property":"speed",          the node's answer as above, with "edited":"speed", and
//    "value":3}                                        "error":"why" when the value wasn't set
//   {"ask":"nodes","type":"Enemy",             {"nodes":[{"id":N,"path":"Enemies/Bat","type":"Bat",
//    "properties":["position"]}                  "values":{"position":[12,40]}}, ...]}: that type and those
//                                                 derived from it; without "type" every node, without
//                                                 "properties" no values
//   (unasked, whenever it changes)                   {"scenes":["level2","map"],"window":[X,Y,W,H]}
//
// The last one is what a restart needs to come back to the same place (--scene, --scene-other,
// --window): the scenes running, the main engine's first, and the game window's place on the desktop.
// Unasked, so the editor has it even when the game has since panicked and answers nothing.
//
// "node" and "set" take "path" in place of "id", as a scene file writes it ("." is the root; the main
// engine's tree is searched first), and "properties", a list, to be answered with those alone. A program
// that steps the game (step_session.h) asks these too.
//
// N is the node's address in the host: stable while the node lives; once it is freed the id is
// "gone", unless a new node took its memory, which then answers for it (its type says so).
// Values are written as scene files write them (property_json.h).
#pragma once

namespace remote_messages {
inline constexpr char ANSWER_MARK = '\x1e'; // ASCII's record separator: never in a log line
inline constexpr const char *HOST_FLAG = "--remote";
} // namespace remote_messages
