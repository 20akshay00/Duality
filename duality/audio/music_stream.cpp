#include "duality/audio/music_stream.h"

#include "duality/audio/ima_adpcm.h"
#include "duality/core/assert.h"
#include "duality/core/math/scalar/intrinsics.h" // DL_HOT
#include "duality/platform/camera.h"
#include "duality/platform/platform.h"

#include <atomic>
#include <cstring>

namespace {

using stream_format::BLOCK_BYTES;
using music_stream::SLOT_BYTES;
using music_stream::SLOTS;

uint8_t *ring_ = nullptr; // SLOTS slots: uint16 skip, uint16 count, then the block

// --- The main loop's side (update) ---
int file_ = -1;
stream_format::Header header_;
bool loop_ = false;
uint32_t nextBlock_ = 0;   // the block to read next
bool loopPending_ = false; // the next block read is the loop's first: its slot skips frames

// --- Shared: each written by one side ---
std::atomic<uint32_t> written_{0};  // blocks in the ring so far (update)
std::atomic<uint32_t> played_{0};   // blocks finished (fill)
std::atomic<bool> readAll_{false};  // update: the last block is in the ring, no loop
std::atomic<bool> ended_{true};     // fill: played to the end
std::atomic<int> volume_{1024};     // update's caller
std::atomic<uint32_t> gaps_{0};     // fill

// --- The interrupt's side (fill) ---
bool slotOpen_ = false;
const uint8_t *data_ = nullptr; // the open slot's frames
int count_ = 0, pos_ = 0;       // its frames to play, and how many are done
ima_adpcm::State state_[2];

uint8_t *slot(uint32_t n) { return ring_ + (n % SLOTS) * SLOT_BYTES; }

uint16_t read16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }

// Reads up to `blocks` blocks into free slots, stopping when the ring is full (or the file is done).
void refill(int blocks)
{
    const uint32_t fpb = header_.framesPerBlock;
    for (; blocks > 0 && file_ >= 0 && !readAll_.load(std::memory_order_relaxed); blocks--)
    {
        const uint32_t w = written_.load(std::memory_order_relaxed);
        if (w - played_.load(std::memory_order_acquire) >= SLOTS)
            return; // full
        uint8_t *s = slot(w);
        if (platform::readRomFile(file_, s + 4, BLOCK_BYTES) != BLOCK_BYTES)
        {
            readAll_.store(true, std::memory_order_release); // a short file: end here
            return;
        }
        const uint32_t first = nextBlock_ * fpb; // the block's first frame
        const uint32_t count = header_.frames - first < fpb ? header_.frames - first : fpb;
        const uint32_t skip = loopPending_ ? header_.loopStart - first : 0;
        s[0] = uint8_t(skip), s[1] = uint8_t(skip >> 8);
        s[2] = uint8_t(count), s[3] = uint8_t(count >> 8);
        loopPending_ = false;
        written_.store(w + 1, std::memory_order_release);
        if (++nextBlock_ >= header_.blockCount)
        {
            if (!loop_)
            {
                readAll_.store(true, std::memory_order_release);
                return;
            }
            nextBlock_ = header_.loopStart / fpb;
            platform::seekRomFile(file_, uint32_t(sizeof(stream_format::Header)) + nextBlock_ * BLOCK_BYTES);
            loopPending_ = true;
        }
    }
}

// Decodes `n` frames of the open slot into `out` (nullptr: skipped), at `volume`. In ITCM as
// ARM code on the DS: it runs for every sample, about 65,000 a second in stereo.
DL_HOT void decode(int16_t *out, int n, int volume);
void decode(int16_t *out, int n, int volume)
{
    const int channels = header_.channels;
    for (int i = 0; i < n; i++, pos_++)
    {
        if (channels == 1)
        {
            const uint8_t byte = data_[pos_ >> 1];
            const int16_t s = ima_adpcm::decode(state_[0], (pos_ & 1) ? byte >> 4 : byte & 15);
            if (out)
                out[i] = int16_t((s * volume) >> 10);
        }
        else
        {
            const uint8_t byte = data_[pos_];
            const int16_t l = ima_adpcm::decode(state_[0], byte & 15);
            const int16_t r = ima_adpcm::decode(state_[1], byte >> 4);
            if (out)
            {
                out[i * 2] = int16_t((l * volume) >> 10);
                out[i * 2 + 1] = int16_t((r * volume) >> 10);
            }
        }
    }
}

} // namespace

namespace music_stream {

BufferRegistration::BufferRegistration(uint8_t *memory, int bytes)
{
    DL_ASSERT(bytes >= RING_BYTES, "music_stream: the ring needs %d bytes", RING_BYTES);
    ring_ = memory;
}

bool start(const char *path, bool loop)
{
    stop();
    DL_ASSERT(ring_, "music_stream: no ring (the generated sound.cpp defines it when there are recordings)");
    file_ = platform::openRomFile(path);
    if (file_ < 0)
        return false;
    stream_format::Header h;
    const bool ok = platform::readRomFile(file_, &h, int(sizeof h)) == int(sizeof h) &&
                    h.magic == stream_format::MAGIC && (h.channels == 1 || h.channels == 2) &&
                    h.framesPerBlock == stream_format::framesPerBlock(h.channels) && h.blockCount > 0 &&
                    h.rate > 0 && h.loopStart < h.frames;
    if (!ok)
    {
        stop();
        return false;
    }
    header_ = h;
    loop_ = loop;
    nextBlock_ = 0;
    loopPending_ = false;
    written_ = 0;
    played_ = 0;
    readAll_ = false;
    ended_ = false;
    gaps_ = 0;
    slotOpen_ = false;
    refill(music_stream::START_BLOCKS); // a few blocks before the first samples are asked for
    platform::startPcmStream(int(h.rate), h.channels, fill);
    return true;
}

void stop()
{
    platform::stopPcmStream(); // fill() doesn't run after this
    if (file_ >= 0)
        platform::closeRomFile(file_);
    file_ = -1;
    ended_ = true;
}

void update()
{
    const uint32_t left = written_.load(std::memory_order_relaxed) - played_.load(std::memory_order_acquire);
    if ((platform::micStarting() || platform::cameraStarting()) && left >= uint32_t(BLOCKS_WHILE_MIC_STARTS))
        return;
    refill(BLOCKS_PER_UPDATE);
}

bool active() { return file_ >= 0 && !ended_.load(std::memory_order_acquire); }

void setVolume(int volume) { volume_.store(volume < 0 ? 0 : volume > 1024 ? 1024 : volume, std::memory_order_relaxed); }

uint32_t gaps() { return gaps_.load(std::memory_order_relaxed); }

int fill(int16_t *out, int frames)
{
    const int channels = header_.channels;
    const int volume = volume_.load(std::memory_order_relaxed);
    int done = 0;
    while (done < frames && !ended_.load(std::memory_order_relaxed))
    {
        if (!slotOpen_)
        {
            const uint32_t p = played_.load(std::memory_order_relaxed);
            if (p == written_.load(std::memory_order_acquire))
            {
                if (readAll_.load(std::memory_order_acquire))
                    ended_.store(true, std::memory_order_release);
                else // (one writer: a load and a store; the ARM9 has no atomic add)
                    gaps_.store(gaps_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
                break;
            }
            const uint8_t *s = slot(p);
            const int skip = read16(s);
            count_ = read16(s + 2);
            for (int c = 0; c < channels; c++)
            {
                const uint8_t *st = s + 4 + c * 4;
                state_[c].predictor = int16_t(read16(st));
                state_[c].index = st[2] > 88 ? 88 : st[2];
            }
            data_ = s + 4 + stream_format::stateBytes(channels);
            pos_ = 0;
            slotOpen_ = true;
            decode(nullptr, skip < count_ ? skip : count_, 0);
        }
        int n = count_ - pos_;
        if (n > frames - done)
            n = frames - done;
        decode(out + done * channels, n, volume);
        done += n;
        if (pos_ >= count_)
        {
            slotOpen_ = false;
            played_.store(played_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
        }
    }
    std::memset(out + done * channels, 0, size_t(frames - done) * size_t(channels) * sizeof(int16_t));
    return done;
}

} // namespace music_stream
