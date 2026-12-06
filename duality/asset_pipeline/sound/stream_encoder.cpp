#include "duality/asset_pipeline/sound/stream_encoder.h"

#include "duality/audio/ima_adpcm.h"
#include "duality/audio/stream_format.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

std::vector<uint8_t> encodeStream(const MultiPcm &pcm, uint32_t loopStart)
{
    using namespace stream_format;
    const int channels = pcm.channels == 2 ? 2 : 1;
    const uint32_t frames = uint32_t(pcm.frames());
    const int fpb = framesPerBlock(channels);
    Header h;
    h.rate = uint32_t(pcm.rate);
    h.channels = uint16_t(channels);
    h.framesPerBlock = uint16_t(fpb);
    h.frames = frames;
    h.loopStart = frames ? std::min(loopStart, frames - 1) : 0;
    h.blockCount = (frames + uint32_t(fpb) - 1) / uint32_t(fpb);

    std::vector<uint8_t> out(sizeof h + size_t(h.blockCount) * BLOCK_BYTES, 0);
    std::memcpy(out.data(), &h, sizeof h);

    auto sample = [&](uint32_t frame, int c) {
        const float v = pcm.samples[size_t(frame) * size_t(pcm.channels) + size_t(c)];
        return int16_t(std::clamp(int(std::lround(v * 32767.0f)), -32768, 32767));
    };
    ima_adpcm::State state[2];
    for (int c = 0; c < channels; c++)
        state[c].predictor = frames ? sample(0, c) : 0; // starts where the sound starts: no click
    for (uint32_t b = 0; b < h.blockCount; b++)
    {
        uint8_t *block = out.data() + sizeof h + size_t(b) * BLOCK_BYTES;
        for (int c = 0; c < channels; c++)
        {
            const uint16_t p = uint16_t(int16_t(state[c].predictor));
            block[c * 4] = uint8_t(p);
            block[c * 4 + 1] = uint8_t(p >> 8);
            block[c * 4 + 2] = uint8_t(state[c].index);
        }
        uint8_t *data = block + stateBytes(channels);
        const uint32_t first = b * uint32_t(fpb);
        const uint32_t count = std::min<uint32_t>(uint32_t(fpb), frames - first);
        for (uint32_t i = 0; i < count; i++)
        {
            if (channels == 1)
            {
                const unsigned n = ima_adpcm::encode(state[0], sample(first + i, 0));
                data[i >> 1] |= uint8_t((i & 1) ? n << 4 : n);
            }
            else
            {
                const unsigned l = ima_adpcm::encode(state[0], sample(first + i, 0));
                const unsigned r = ima_adpcm::encode(state[1], sample(first + i, 1));
                data[i] = uint8_t(l | r << 4);
            }
        }
    }
    return out;
}

bool writeStream(const std::string &path, const MultiPcm &recording, const SoundImportSettings &settings,
                 const std::string &to, std::vector<std::string> &errors)
{
    namespace fs = std::filesystem;
    MultiPcm pcm = settings.mono && recording.channels > 1 ? toMono(recording) : recording;
    pcm = resample(pcm, settings.rate ? std::min(settings.rate, MAX_STREAM_RATE) : MAX_STREAM_RATE);
    if (settings.loopStart > 0 && settings.loopStart >= pcm.seconds())
    {
        char text[96];
        std::snprintf(text, sizeof text, ": error: \"loopStart\" %.2f s is past the end (%.2f s)", settings.loopStart,
                      pcm.seconds());
        errors.push_back(path + text);
        return false;
    }
    const std::vector<uint8_t> bytes = encodeStream(pcm, uint32_t(settings.loopStart * pcm.rate + 0.5));
    std::error_code ec;
    fs::create_directories(fs::path(to).parent_path(), ec);
    std::ofstream out(fs::path(to), std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
    if (!out)
    {
        errors.push_back(path + ": error: can't write " + to);
        return false;
    }
    return true;
}
