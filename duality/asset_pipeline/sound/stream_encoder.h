// The stream encoder: a recording -> the bytes of a stream file (audio/stream_format.h),
// IMA-ADPCM in blocks that each decode on their own. PC only; run by the sound converter.
//
// The encoder's state runs on across blocks, so a stream played straight through decodes
// exactly as encoded; each block also records that state at its start, which is what a
// loop's jump back needs.

#pragma once

#include "duality/asset_pipeline/sound/sound_converter.h"
#include "duality/asset_pipeline/sound/sound_import_settings.h"

#include <cstdint>
#include <vector>

// `pcm` has 1 or 2 channels at a rate of at most 32768; `loopStart` is a frame (clamped
// into the recording).
std::vector<uint8_t> encodeStream(const MultiPcm &pcm, uint32_t loopStart);

// A recording as read, with its import settings applied (mono, rate, loopStart), encoded into
// the file `to` (folders made). False, with errors as "path: error: ..." (`path`: the recording),
// if the loop point is past its end or the file can't be written.
bool writeStream(const std::string &path, const MultiPcm &recording, const SoundImportSettings &settings,
                 const std::string &to, std::vector<std::string> &errors);
