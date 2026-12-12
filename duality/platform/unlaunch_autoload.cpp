#include "duality/platform/unlaunch_autoload.h"

#include <cstring>

namespace platform {

uint16_t biosCrc16(uint16_t start, const uint8_t *data, int size)
{
    uint16_t crc = start;
    for (int i = 0; i < size; i++)
    {
        crc = uint16_t(crc ^ data[i]);
        for (int bit = 0; bit < 8; bit++)
            crc = (crc & 1u) ? uint16_t((crc >> 1) ^ 0xA001u) : uint16_t(crc >> 1);
    }
    return crc;
}

namespace {

void put16(uint8_t *at, uint16_t value)
{
    at[0] = uint8_t(value);
    at[1] = uint8_t(value >> 8);
}

} // namespace

bool unlaunchAutoload(const char *devicePath, uint8_t (&block)[UNLAUNCH_AUTOLOAD_SIZE])
{
    const size_t length = std::strlen(devicePath);
    if (length == 0 || length > size_t(UNLAUNCH_PATH_MAX))
        return false;
    for (size_t i = 0; i < length; i++)
        if (uint8_t(devicePath[i]) >= 0x80)
            return false;

    std::memset(block, 0, sizeof block); // bytes 0x18 on are reserved and must be zero
    std::memcpy(block, "AutoLoadInfo", 12);
    put16(block + 0x0C, uint16_t(UNLAUNCH_CRC_LENGTH)); // fixed: 0x3F0
    block[0x10] = 0x03;                                 // flags: bit 0 start the file, bit 1 use the colours
    put16(block + 0x14, 0x7FFF);                        // top and bottom screen colour while it loads: white,
    put16(block + 0x16, 0x7FFF);                        // as TWiLight's
    for (size_t i = 0; i < length; i++)
        put16(block + 0x38 + 2 * i, uint8_t(devicePath[i]));
    put16(block + 0x0E, biosCrc16(0xFFFF, block + UNLAUNCH_CRC_START, UNLAUNCH_CRC_LENGTH));
    return true;
}

} // namespace platform
