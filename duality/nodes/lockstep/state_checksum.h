// The game state's checksum for lockstep play (C3a, docs/console-plan.md). Consoles that run the same
// inputs from the same start must reach the same state; every few frames each sends this checksum,
// and a mismatch stops the game.
//
// It covers, depth first from the root: every node's type and number of children, and the value of
// every registered property, its own and inherited ones (transforms, velocities, a script's
// DL_FIELDs), plus Random::game()'s position in its sequence. So a script's game state is covered
// once it is a registered field, with nothing to list; a plain member is not.
//
// Left out: a node in the group "local_view" and everything under it: what each console shows its own
// player (a camera that follows them, a HUD). It differs between consoles by design, so it must never
// feed back into game state. A local view left unmarked stops the game on its first frame, which is
// the cheap way to find it; a game state left out would drift silently.
//
// Also left out: properties whose value is a pointer (textures, meshes, sounds, fonts, scenes, strings,
// node paths). They name the same asset on every console, but nothing promises the same address. And a
// TileMapLayer's cells changed at run time: a map that differs shows once it changes something else.

#pragma once

#include <cstdint>

class Node;
class Random;

namespace lockstep {

// The group a game puts its local views in (a scene file's "groups": ["local_view"]).
constexpr const char *LOCAL_VIEW_GROUP = "local_view";

uint32_t stateChecksum(const Node &root, const Random &gameRandom);

} // namespace lockstep
