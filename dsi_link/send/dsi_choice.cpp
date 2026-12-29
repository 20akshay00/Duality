// See dsi_choice.h.

#include "dsi_link/send/dsi_choice.h"

#include "dsi_link/protocol.h"

namespace dsi_link {

DsiChoice chooseDsi(const std::vector<FoundDsi> &found, const std::string &rememberedMac,
                    const std::function<uint32_t(const std::string &)> &savedCode)
{
    DsiChoice choice;
    std::vector<FoundDsi> current;
    for (const FoundDsi &dsi : found)
        if (dsi.linkVersion == LINK_VERSION)
            current.push_back(dsi);
    if (current.empty())
    {
        choice.kind = found.empty() ? DsiChoiceKind::NoneFound : DsiChoiceKind::OldLink;
        choice.candidates = found;
        return choice;
    }

    auto take = [&](const FoundDsi &dsi) {
        choice.chosen = dsi;
        choice.pairingCode = savedCode(dsi.mac);
        choice.kind = choice.pairingCode != 0 ? DsiChoiceKind::Chosen : DsiChoiceKind::NeedsCode;
        return choice;
    };
    for (const FoundDsi &dsi : current)
        if (!rememberedMac.empty() && dsi.mac == rememberedMac)
            return take(dsi);
    const FoundDsi *paired = nullptr;
    int pairedCount = 0;
    for (const FoundDsi &dsi : current)
        if (savedCode(dsi.mac) != 0)
        {
            paired = &dsi;
            pairedCount++;
        }
    if (pairedCount == 1)
        return take(*paired);
    if (current.size() == 1)
        return take(current.front());
    choice.kind = DsiChoiceKind::Several;
    choice.candidates = current;
    return choice;
}

} // namespace dsi_link
