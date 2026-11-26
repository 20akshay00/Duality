// Tests for the PC host's effect log (platform/pc/monitor/effect_log.h): what the
// resource monitor lists as playing.

#include "duality/audio/audio.h"
#include "duality/platform/pc/monitor/effect_log.h"
#include "tests/check.h"

namespace {
const SoundEntry CATCH{"fruit/catch", SoundKind::Effect, 5, 20};
const SoundEntry CLICK{"ui/click", SoundKind::Effect, 6, 4};
} // namespace

TEST(effect_log_lists_effects_until_their_length_passes)
{
    EffectLog log;
    PlayingEffect playing[EffectLog::RECORDS];
    CHECK(log.playing(0, playing, EffectLog::RECORDS) == 0);
    log.record(CATCH, 20, 0, 100);
    log.record(CLICK, 10, 7, 100);
    CHECK(log.playing(100, playing, EffectLog::RECORDS) == 2);
    CHECK(log.playing(110, playing, EffectLog::RECORDS) == 1);
    CHECK(playing[0].sound == &CATCH && playing[0].framesLeft == 10);
    CHECK(log.playing(120, playing, EffectLog::RECORDS) == 0);
}

TEST(effect_log_forgets_stopped_effects_and_overwrites_the_first_to_end)
{
    EffectLog log;
    PlayingEffect playing[EffectLog::RECORDS];
    log.record(CLICK, 50, 7, 0);
    log.stop(7);
    log.stop(0); // handle 0: no effect is stoppable by it
    CHECK(log.playing(1, playing, EffectLog::RECORDS) == 0);

    for (int i = 0; i < EffectLog::RECORDS; i++)
        log.record(CATCH, 100 + i, 0, 0); // full: ends at 100..115
    log.record(CLICK, 200, 0, 0);         // replaces the one ending at 100
    CHECK(log.playing(0, playing, EffectLog::RECORDS) == EffectLog::RECORDS);
    CHECK(log.playing(100, playing, EffectLog::RECORDS) == EffectLog::RECORDS);
}
