// Recorded music, streamed from the ROM's files (docs/learning/streaming.html). Engine-internal:
// games call audio::playMusic, which uses this for a recording (SoundKind::Stream).
//
// Two buffers between the cartridge and the speaker:
//
//   file (IMA-ADPCM blocks)  --update(), main loop-->  the ring: SLOTS blocks (32 KB, ~1 s)
//   the ring  --fill(), Maxmod's timer interrupt (PC: the audio thread)-->  16-bit samples
//
// update() runs once a frame and reads whole blocks into free slots (about one a frame at
// 32 kHz stereo), at most BLOCKS_PER_UPDATE a call; fill() decodes them as the hardware asks.
// start() reads only START_BLOCKS, and the updates after it fill the rest of the ring: reading
// the whole ring at once took about 13 ms in melonDS, a dropped frame on the frame a song starts. The two run at the same time
// (fill interrupts update), so they share only two counters, each written by one side:
// blocks written, blocks played. If the main loop stalls for longer than the ring lasts
// (a long scene load), fill() runs out: the music pauses there (silence) and gaps() counts
// it. Looping: after the last block, update() goes back to the block holding the loop's
// start, and that slot says how many of its frames to skip.
//
// The ring is the game's: the generated sound.cpp defines it only when the game has a
// streamed recording, so other games don't pay its 32 KB.

#pragma once

#include "duality/audio/stream_format.h"

#include <cstdint>

namespace music_stream {

constexpr int SLOTS = 32;
constexpr int SLOT_BYTES = 4 + stream_format::BLOCK_BYTES; // the slot's frames: to skip, to play
constexpr int RING_BYTES = SLOTS * SLOT_BYTES;
constexpr int START_BLOCKS = 4;      // read by start(): about 1/8 s at 32 kHz stereo, 7 frames
constexpr int BLOCKS_PER_UPDATE = 4; // at most, by one update(): several times what a frame plays
// While a DSi's microphone or camera starts (platform::micStarting, cameraStarting), a read would stop the
// game: update() leaves the ring alone unless fewer blocks than this are left (1/8 s). The microphone's
// start takes a third of the ring, a camera's up to half.
constexpr int BLOCKS_WHILE_MIC_STARTS = 4;

// The generated sound.cpp hands over the ring with one of these (a global).
struct BufferRegistration
{
    BufferRegistration(uint8_t *memory, int bytes);
};

// Starts the recording in `path` (a ROM file: "sounds/NAME.dls"), replacing any; false
// (and silence) if there's no such file or it isn't a stream.
bool start(const char *path, bool loop);
void stop();
void update();              // the main loop's part: once a frame
bool active();              // started and not yet played to its end
void setVolume(int volume); // 0-1024
uint32_t gaps();            // times the ring ran dry since start (resource monitor)

// The platform's part (platform::PcmFill): `frames` frames, interleaved if stereo;
// silence for what isn't there. Returns the frames that were music.
int fill(int16_t *out, int frames);

} // namespace music_stream
