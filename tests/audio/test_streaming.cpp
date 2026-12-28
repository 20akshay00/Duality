// Streamed recordings (docs/learning/streaming.html): IMA-ADPCM, the stream file, the ring between
// the main loop and the interrupt (against ROM files and a PCM stream in the fake
// platform), loops, gaps; the converter's choice of stream or effect and its settings.

#include "duality/asset_pipeline/sound/sound_converter.h"
#include "duality/asset_pipeline/sound/sound_import_settings.h"
#include "duality/asset_pipeline/sound/stream_encoder.h"
#include "duality/audio/audio.h"
#include "duality/audio/ima_adpcm.h"
#include "duality/audio/music_stream.h"
#include "duality/audio/stream_format.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

alignas(4) uint8_t ring[music_stream::RING_BYTES];
const music_stream::BufferRegistration ringRegistration(ring, sizeof ring);

// A test recording: a sweep (so every frame differs), `channels` channels.
MultiPcm sweep(int frames, int rate, int channels)
{
    MultiPcm p;
    p.rate = rate;
    p.channels = channels;
    for (int i = 0; i < frames; i++)
        for (int c = 0; c < channels; c++)
            p.samples.push_back(0.6f * float(std::sin(0.0005 * i * i / 100.0 + c)));
    return p;
}

// Every frame of a stream file, decoded block by block from each block's own state.
std::vector<int16_t> decodeFile(const std::vector<uint8_t> &bytes)
{
    stream_format::Header h;
    std::memcpy(&h, bytes.data(), sizeof h);
    std::vector<int16_t> out;
    for (uint32_t b = 0; b < h.blockCount; b++)
    {
        const uint8_t *block = bytes.data() + sizeof h + b * stream_format::BLOCK_BYTES;
        ima_adpcm::State s[2];
        for (int c = 0; c < h.channels; c++)
        {
            s[c].predictor = int16_t(block[c * 4] | block[c * 4 + 1] << 8);
            s[c].index = block[c * 4 + 2];
        }
        const uint8_t *data = block + stream_format::stateBytes(h.channels);
        const uint32_t count = std::min<uint32_t>(h.framesPerBlock, h.frames - b * h.framesPerBlock);
        for (uint32_t i = 0; i < count; i++)
            if (h.channels == 1)
                out.push_back(ima_adpcm::decode(s[0], (i & 1) ? data[i >> 1] >> 4 : data[i >> 1] & 15));
            else
            {
                out.push_back(ima_adpcm::decode(s[0], data[i] & 15));
                out.push_back(ima_adpcm::decode(s[1], data[i] >> 4));
            }
    }
    return out;
}

// Pulls `frames` frames through the platform's stream, as the interrupt would, calling the
// main loop's update() every `perUpdate` frames (0: never).
std::vector<int16_t> pull(int frames, int channels, int perUpdate)
{
    std::vector<int16_t> out(size_t(frames) * size_t(channels));
    int done = 0;
    while (done < frames)
    {
        const int n = std::min(perUpdate > 0 ? perUpdate : frames, frames - done);
        host_platform::counters().pcmFill(out.data() + size_t(done) * size_t(channels), n);
        done += n;
        if (perUpdate > 0)
            music_stream::update();
    }
    return out;
}

void putFile(const std::string &path, const std::vector<uint8_t> &bytes)
{
    host_platform::counters().romFiles[path] = bytes;
}

} // namespace

TEST(ima_adpcm_follows_a_sound_closely)
{
    ima_adpcm::State enc, dec;
    double error = 0, power = 0;
    for (int i = 0; i < 4000; i++)
    {
        const int16_t s = int16_t(12000 * std::sin(i * 0.08));
        const unsigned n = ima_adpcm::encode(enc, s);
        const int16_t d = ima_adpcm::decode(dec, n);
        CHECK(d == enc.predictor); // the encoder knows exactly what the decoder makes
        if (i > 100)               // past the step size's settling
        {
            error += double(d - s) * (d - s);
            power += double(s) * s;
        }
    }
    CHECK(error / power < 0.001); // better than 30 dB
}

TEST(a_stream_file_has_its_header_and_whole_blocks)
{
    const MultiPcm pcm = sweep(5000, 16000, 2);
    const std::vector<uint8_t> bytes = encodeStream(pcm, 1234);
    stream_format::Header h;
    std::memcpy(&h, bytes.data(), sizeof h);
    CHECK(h.magic == stream_format::MAGIC && h.rate == 16000 && h.channels == 2 && h.frames == 5000);
    CHECK(h.loopStart == 1234 && h.framesPerBlock == stream_format::framesPerBlock(2));
    CHECK(h.blockCount == (5000u + h.framesPerBlock - 1) / h.framesPerBlock);
    CHECK(bytes.size() == sizeof h + h.blockCount * stream_format::BLOCK_BYTES);
    CHECK(decodeFile(bytes).size() == 5000u * 2);
}

TEST(a_stream_plays_through_the_ring_exactly)
{
    host_platform::reset();
    // Mono, longer than the ring (32 blocks of 2040 frames): update() must keep refilling.
    const std::vector<uint8_t> bytes = encodeStream(sweep(100000, 16000, 1), 0);
    putFile("sounds/long.dls", bytes);
    CHECK(music_stream::start("sounds/long.dls", false));
    CHECK(host_platform::counters().pcmRate == 16000 && host_platform::counters().pcmChannels == 1);
    CHECK(music_stream::active());
    const std::vector<int16_t> heard = pull(100000, 1, 600); // ~600 frames a frame at 32 kHz
    CHECK(heard == decodeFile(bytes));
    CHECK(music_stream::gaps() == 0);
    int16_t after[8];
    CHECK(host_platform::counters().pcmFill(after, 8) == 0); // then silence: ended
    CHECK(!music_stream::active() && after[0] == 0);
    music_stream::stop();
    CHECK(host_platform::counters().romFilesOpen == 0 && !host_platform::counters().pcmFill);
}

TEST(a_stream_loops_back_to_its_loop_start)
{
    host_platform::reset();
    const uint32_t loopStart = 5000; // inside block 2 (mono: 2040 frames a block)
    const std::vector<uint8_t> bytes = encodeStream(sweep(9000, 16000, 1), loopStart);
    putFile("sounds/loop.dls", bytes);
    CHECK(music_stream::start("sounds/loop.dls", true));
    const std::vector<int16_t> heard = pull(9000 + 4000 + 4000, 1, 500);
    const std::vector<int16_t> once = decodeFile(bytes);
    CHECK(std::equal(once.begin(), once.end(), heard.begin()));
    // After the end: from the loop start, decoded from its block's own state.
    CHECK(std::equal(once.begin() + loopStart, once.end(), heard.begin() + 9000));
    CHECK(std::equal(once.begin() + loopStart, once.begin() + loopStart + 4000, heard.begin() + 13000));
    CHECK(music_stream::active() && music_stream::gaps() == 0);
    music_stream::stop();
}

TEST(a_stream_starved_of_updates_pauses_and_counts_the_gap)
{
    host_platform::reset();
    const std::vector<uint8_t> bytes = encodeStream(sweep(100000, 16000, 1), 0);
    putFile("sounds/long.dls", bytes);
    CHECK(music_stream::start("sounds/long.dls", false));
    for (int i = 0; i < music_stream::SLOTS; i++) // the ring filled, a few blocks an update
        music_stream::update();
    const int ringFrames = music_stream::SLOTS * stream_format::framesPerBlock(1);
    const std::vector<int16_t> heard = pull(ringFrames + 100, 1, 0); // no update(): only the ring
    const std::vector<int16_t> once = decodeFile(bytes);
    CHECK(std::equal(once.begin(), once.begin() + ringFrames, heard.begin()));
    CHECK(heard[size_t(ringFrames) + 50] == 0 && music_stream::gaps() == 1);
    // The main loop catches up: the music goes on where it stopped.
    music_stream::update();
    const std::vector<int16_t> next = pull(10, 1, 0);
    CHECK(std::equal(next.begin(), next.end(), once.begin() + ringFrames));
    music_stream::stop();
}

// Reading the whole ring when a song starts dropped a frame (about 13 ms of card reads in melonDS):
// start() reads a few blocks, each update() a few more, until the ring is full.
TEST(a_stream_starts_with_a_few_blocks_and_tops_up_a_few_an_update)
{
    host_platform::reset();
    const std::vector<uint8_t> bytes = encodeStream(sweep(100000, 16000, 1), 0);
    putFile("sounds/long.dls", bytes);
    const int fpb = stream_format::framesPerBlock(1);
    CHECK(music_stream::start("sounds/long.dls", false));
    const std::vector<int16_t> first = pull(music_stream::START_BLOCKS * fpb + 100, 1, 0);
    CHECK(first[size_t(music_stream::START_BLOCKS * fpb) + 50] == 0 && music_stream::gaps() == 1);

    CHECK(music_stream::start("sounds/long.dls", false));
    music_stream::update(); // one update: BLOCKS_PER_UPDATE more, no further
    const int ahead = music_stream::START_BLOCKS + music_stream::BLOCKS_PER_UPDATE;
    const std::vector<int16_t> second = pull(ahead * fpb + 100, 1, 0);
    const std::vector<int16_t> once = decodeFile(bytes);
    CHECK(std::equal(once.begin(), once.begin() + ahead * fpb, second.begin()));
    CHECK(second[size_t(ahead * fpb) + 50] == 0 && music_stream::gaps() == 1);
    music_stream::stop();
}

TEST(a_stream_holds_off_its_reads_while_a_camera_starts)
{
    host_platform::reset();
    putFile("sounds/long.dls", encodeStream(sweep(100000, 16000, 1), 0));
    CHECK(music_stream::start("sounds/long.dls", false));
    music_stream::update(); // 8 blocks
    host_platform::counters().cameraStarting = true;
    for (int i = 0; i < 10; i++)
        music_stream::update();
    pull(8 * stream_format::framesPerBlock(1), 1, 0);
    CHECK(music_stream::gaps() == 0);
    CHECK(pull(100, 1, 0)[50] == 0 && music_stream::gaps() == 1);
    music_stream::stop();
}

// A DSi's ARM7 answers nobody while the microphone starts, so a card read then stops the game.
TEST(a_stream_holds_off_its_reads_while_the_microphone_starts)
{
    host_platform::reset();
    const std::vector<uint8_t> bytes = encodeStream(sweep(100000, 16000, 1), 0);
    putFile("sounds/long.dls", bytes);
    const int fpb = stream_format::framesPerBlock(1);
    CHECK(music_stream::start("sounds/long.dls", false));
    music_stream::update(); // 8 blocks
    host_platform::counters().micStarting = true;
    for (int i = 0; i < 10; i++)
        music_stream::update();
    const std::vector<int16_t> once = decodeFile(bytes);
    std::vector<int16_t> heard = pull(5 * fpb, 1, 0);
    CHECK(music_stream::gaps() == 0);
    music_stream::update(); // 3 blocks left: read all the same, rather than fall silent
    const std::vector<int16_t> more = pull(7 * fpb, 1, 0);
    heard.insert(heard.end(), more.begin(), more.end());
    CHECK(std::equal(heard.begin(), heard.end(), once.begin()) && music_stream::gaps() == 0);
    CHECK(pull(100, 1, 0)[50] == 0 && music_stream::gaps() == 1); // 12 blocks in all: the ten updates read none
    music_stream::stop();
}

TEST(a_stream_plays_at_its_volume_and_rejects_other_files)
{
    host_platform::reset();
    const std::vector<uint8_t> bytes = encodeStream(sweep(3000, 8000, 2), 0);
    putFile("sounds/s.dls", bytes);
    CHECK(music_stream::start("sounds/s.dls", false));
    music_stream::setVolume(512);
    const std::vector<int16_t> heard = pull(100, 2, 0);
    const std::vector<int16_t> once = decodeFile(bytes);
    for (int i = 0; i < 200; i++)
        CHECK(heard[size_t(i)] == int16_t((once[size_t(i)] * 512) >> 10));
    music_stream::setVolume(1024);

    putFile("sounds/bad.dls", {1, 2, 3, 4});
    CHECK(!music_stream::start("sounds/bad.dls", false) && !music_stream::active());
    CHECK(!music_stream::start("sounds/none.dls", false));
    CHECK(host_platform::counters().romFilesOpen == 0);
}

// --- The converter -------------------------------------------------------------------------

TEST(sound_reads_mp3_keeping_stereo)
{
    MultiPcm tone;
    std::vector<std::string> errors;
    CHECK(readRecording("tests/data/sounds/tone.mp3", tone, errors));
    CHECK(tone.channels == 2 && tone.rate == 22050 && tone.seconds() > 0.25 && tone.seconds() < 0.4);
    float peak = 0;
    for (float s : tone.samples)
        peak = std::max(peak, std::fabs(s));
    CHECK(peak > 0.08f); // a tone (ffmpeg's sine is at 1/8), not silence
}

TEST(a_recording_is_streamed_when_long_or_asked)
{
    SoundImportSettings s;
    CHECK(!isStreamed(s, 9.5) && isStreamed(s, 10.5));
    s.stream = 0;
    CHECK(!isStreamed(s, 60));
    s.stream = 1;
    CHECK(isStreamed(s, 0.5));
}

TEST(sound_import_settings_are_checked)
{
    SoundImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseSoundImportSettings(R"({ "stream": true, "loopStart": 12.5, "rate": 22050, "mono": true })", "x",
                                   s, errors));
    CHECK(s.stream == 1 && s.loopStart == 12.5 && s.rate == 22050 && s.mono);
    CHECK(!parseSoundImportSettings(R"({ "loop": 3, "rate": 100 })", "x", s, errors));
    CHECK(errors.size() == 2 && errors[0].find("unknown key 'loop'") != std::string::npos);
}

TEST(a_streamed_recording_is_written_with_its_settings)
{
    const std::string to = "build/tests/streams/sounds/song.dls";
    SoundImportSettings s;
    s.mono = true;
    s.rate = 8000;
    s.loopStart = 0.25;
    std::vector<std::string> errors;
    CHECK(writeStream("song.wav", sweep(16000, 16000, 2), s, to, errors));
    std::FILE *f = std::fopen(to.c_str(), "rb");
    CHECK(f);
    stream_format::Header h;
    CHECK(f && std::fread(&h, sizeof h, 1, f) == 1);
    if (f)
        std::fclose(f);
    CHECK(h.channels == 1 && h.rate == 8000 && h.frames == 8000 && h.loopStart == 2000);
    s.loopStart = 5;
    CHECK(!writeStream("song.wav", sweep(16000, 16000, 2), s, to, errors));
    CHECK(errors.back().find("past the end") != std::string::npos);
}

TEST(sound_cpp_has_the_ring_only_with_streams)
{
    const std::string streams = soundToCpp({}, {{nullptr, SoundKind::Stream, 0, 0}}, {"music/title"});
    CHECK(streams.find("{\"music/title\", SoundKind::Stream, 0, 0}") != std::string::npos);
    CHECK(streams.find("dlSoundBankData{nullptr, 0u") != std::string::npos);
    CHECK(streams.find("music_stream::BufferRegistration") != std::string::npos);
    const std::string effects = soundToCpp({1, 2}, {{nullptr, SoundKind::Effect, 0, 3}}, {"a"});
    CHECK(effects.find("music_stream") == std::string::npos);
}
