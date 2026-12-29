// Which DSi Play sends to (docs/learning/remote-run.html, step R5, decision D10), from the answers to a
// Find. Plain C++ (tested in tests/dsi_link): the network and the pairing file stay with the caller.
//
//   1. Only DSis that speak this link (LINK_VERSION) count.
//   2. The DSi this project sent to last, if it answered.
//   3. Else the only DSi with a saved pairing code; else the only DSi that answered.
//   4. Else several: the editor asks which.
// A chosen DSi with no saved pairing code needs it typed first.

#pragma once

#include "dsi_link/send/sender.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace dsi_link {

enum class DsiChoiceKind : unsigned char
{
    Chosen,    // `chosen`, with its saved `pairingCode`
    NeedsCode, // `chosen` has no saved pairing code: ask for the one its screen shows
    Several,   // `candidates` (two or more): ask which
    NoneFound, // nothing answered
    OldLink,   // only DSis with another link version answered (`candidates`)
};

struct DsiChoice
{
    DsiChoiceKind kind = DsiChoiceKind::NoneFound;
    FoundDsi chosen;
    uint32_t pairingCode = 0;
    std::vector<FoundDsi> candidates;
};

// `savedCode(mac)`: the pairing code kept for a DSi, 0 for none (loadPairingCode in the editor).
DsiChoice chooseDsi(const std::vector<FoundDsi> &found, const std::string &rememberedMac,
                    const std::function<uint32_t(const std::string &)> &savedCode);

} // namespace dsi_link
