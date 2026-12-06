// The file of a streamed recording (docs/learning/streaming.html): written by the sound converter
// (duality/asset_pipeline/sound/stream_encoder.h) into the ROM's files (build/nitrofs/sounds/NAME.dls),
// read by audio/music_stream.h.
//
//   header   32 bytes (StreamHeader)
//   blocks   blockCount blocks of BLOCK_BYTES, each decodable on its own:
//              per channel, the decoder's state before the block's first frame
//              (int16 predictor, uint8 index, uint8 0);
//              then the frames, 4 bits per sample: mono, two frames a byte (the first in
//              the low 4 bits); stereo, one frame a byte (left low, right high).
//
// Blocks that stand alone make looping simple: the loop restarts at the block holding
// loopStart, decoded from its own state, its first frames skipped. Little-endian, as both
// the DS and the PC are.

#pragma once

#include <cstdint>

namespace stream_format {

constexpr uint32_t MAGIC = 0x31534C44; // "DLS1"
constexpr int BLOCK_BYTES = 1024;

struct Header
{
    uint32_t magic = MAGIC;
    uint32_t rate = 0;           // frames per second (at most 32768)
    uint16_t channels = 1;       // 1 or 2
    uint16_t framesPerBlock = 0; // framesPerBlock(channels)
    uint32_t frames = 0;         // in the recording
    uint32_t loopStart = 0;      // the frame a loop goes back to
    uint32_t blockCount = 0;
    uint32_t reserved[2] = {};
};
static_assert(sizeof(Header) == 32);

constexpr int stateBytes(int channels) { return 4 * channels; }
constexpr int framesPerBlock(int channels)
{
    return channels == 1 ? (BLOCK_BYTES - stateBytes(1)) * 2 : BLOCK_BYTES - stateBytes(2);
}

} // namespace stream_format
