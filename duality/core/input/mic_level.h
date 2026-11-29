// How loud a stretch of microphone samples is, as input::micLevel reports it (fx12 raw: 0 silent,
// 4096 loud: a firm blow, a shout). Both platforms measure their samples with this, so the
// threshold means the same on the DS and the PC.
//
// The mean absolute deviation from the stretch's own mean, doubled: the DC offset of the
// microphone's converter doesn't count, and a full-scale sine reaches about 1.27 (clipped to 1).
// A blow is broadband noise that saturates the microphone: near 1. Speech: 0.2-0.6. A quiet
// room: below 0.05.

#pragma once

#include <cstdint>

int micLevelOf(const int8_t *samples, int count);
