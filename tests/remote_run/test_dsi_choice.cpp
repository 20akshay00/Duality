// chooseDsi (remote_run/dsi_choice.h): which DSi Play sends to, from Find's answers.

#include "remote_run/dsi_choice.h"
#include "remote_run/protocol.h"
#include "tests/check.h"

#include <map>

namespace {

remote::FoundDsi dsi(const std::string &mac, uint32_t version = remote::LINK_VERSION)
{
    remote::FoundDsi d;
    d.address = "192.168.137.36";
    d.mac = mac;
    d.ownerName = "Alice";
    d.linkVersion = version;
    return d;
}

struct Codes
{
    std::map<std::string, uint32_t> saved;
    uint32_t operator()(const std::string &mac) const
    {
        const auto found = saved.find(mac);
        return found == saved.end() ? 0 : found->second;
    }
};

} // namespace

TEST(dsi_choice_nothing_answered)
{
    CHECK(remote::chooseDsi({}, "", Codes{}).kind == remote::DsiChoiceKind::NoneFound);
}

TEST(dsi_choice_ignores_dsis_with_another_link_version)
{
    const remote::DsiChoice c = remote::chooseDsi({dsi("aaaaaaaaaaaa", 1)}, "", Codes{});
    CHECK(c.kind == remote::DsiChoiceKind::OldLink);
    CHECK(c.candidates.size() == 1);
}

TEST(dsi_choice_one_dsi_never_paired_needs_its_code)
{
    const remote::DsiChoice c = remote::chooseDsi({dsi("aaaaaaaaaaaa")}, "", Codes{});
    CHECK(c.kind == remote::DsiChoiceKind::NeedsCode);
    CHECK(c.chosen.mac == "aaaaaaaaaaaa");
}

TEST(dsi_choice_prefers_the_dsi_sent_to_last)
{
    Codes codes{{{"aaaaaaaaaaaa", 1111}, {"bbbbbbbbbbbb", 2222}}};
    const remote::DsiChoice c = remote::chooseDsi({dsi("aaaaaaaaaaaa"), dsi("bbbbbbbbbbbb")}, "bbbbbbbbbbbb", codes);
    CHECK(c.kind == remote::DsiChoiceKind::Chosen);
    CHECK(c.chosen.mac == "bbbbbbbbbbbb");
    CHECK(c.pairingCode == 2222);
}

TEST(dsi_choice_takes_the_only_paired_dsi_among_several)
{
    Codes codes{{{"bbbbbbbbbbbb", 2222}}};
    const remote::DsiChoice c = remote::chooseDsi({dsi("aaaaaaaaaaaa"), dsi("bbbbbbbbbbbb")}, "", codes);
    CHECK(c.kind == remote::DsiChoiceKind::Chosen);
    CHECK(c.chosen.mac == "bbbbbbbbbbbb");
}

TEST(dsi_choice_asks_when_several_could_be_meant)
{
    Codes codes{{{"aaaaaaaaaaaa", 1111}, {"bbbbbbbbbbbb", 2222}}};
    // The one sent to last didn't answer: both paired ones are as likely.
    const remote::DsiChoice c =
        remote::chooseDsi({dsi("aaaaaaaaaaaa"), dsi("bbbbbbbbbbbb"), dsi("cccccccccccc", 1)}, "dddddddddddd", codes);
    CHECK(c.kind == remote::DsiChoiceKind::Several);
    CHECK(c.candidates.size() == 2); // not the one with the old link
}

TEST(dsi_choice_remembered_dsi_without_a_code_still_needs_one)
{
    const remote::DsiChoice c = remote::chooseDsi({dsi("aaaaaaaaaaaa"), dsi("bbbbbbbbbbbb")}, "aaaaaaaaaaaa", Codes{});
    CHECK(c.kind == remote::DsiChoiceKind::NeedsCode);
    CHECK(c.chosen.mac == "aaaaaaaaaaaa");
}
