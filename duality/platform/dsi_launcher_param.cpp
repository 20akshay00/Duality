#include "duality/platform/dsi_launcher_param.h"

#include "duality/platform/unlaunch_autoload.h"

#include <cstring>

namespace platform {

namespace {

void put16(uint8_t *at, uint16_t value)
{
    at[0] = uint8_t(value);
    at[1] = uint8_t(value >> 8);
}

void put32(uint8_t *at, uint32_t value)
{
    put16(at, uint16_t(value));
    put16(at + 2, uint16_t(value >> 16));
}

} // namespace

bool systemSettingsLauncherParam(char region, uint8_t (&block)[DSI_LAUNCHER_PARAM_SIZE])
{
    if (region == 0 || std::strchr("JEPUCK", region) == nullptr)
        return false;
    std::memset(block, 0, sizeof block);
    put32(block + 0x00, 0x434E4C54); // "CNLT"
    put16(block + 0x04, 0x1801);
    // The title ID twice: its low word as bytes (region, 'B', 'N', 'H'), then 0x00030015.
    for (int copy = 0; copy < 2; copy++)
    {
        const int at = 0x08 + 8 * copy;
        block[at + 0] = uint8_t(region);
        block[at + 1] = 'B';
        block[at + 2] = 'N';
        block[at + 3] = 'H';
        put32(block + at + 4, 0x00030015);
    }
    put32(block + 0x18, 0x17); // a NAND title (0x13 would be the cartridge)
    put16(block + 0x06, biosCrc16(0xFFFF, block + DSI_LAUNCHER_PARAM_CRC_START, DSI_LAUNCHER_PARAM_CRC_LENGTH));
    return true;
}

} // namespace platform
