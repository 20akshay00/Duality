#include "duality/core/input/mic_level.h"

int micLevelOf(const int8_t *samples, int count)
{
    if (count <= 0)
        return 0;
    int32_t sum = 0;
    for (int i = 0; i < count; i++)
        sum += samples[i];
    const int32_t mean = sum / count;
    int32_t deviation = 0;
    for (int i = 0; i < count; i++)
    {
        const int32_t d = samples[i] - mean;
        deviation += d < 0 ? -d : d;
    }
    // mean |d| / 128, doubled, as fx12: deviation * 2 * 4096 / (128 * count).
    const int32_t level = deviation * 64 / count;
    return level > 4096 ? 4096 : int(level);
}
