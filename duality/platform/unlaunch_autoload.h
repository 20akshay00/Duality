#pragma once

// Unlaunch's autoload block (os::rebootInto). A DSi with Unlaunch installed looks at main RAM
// 0x02000800 after a warm reset: when it finds this block with a valid CRC there, it starts the
// file the block names instead of showing its menu. Main RAM survives the reset; the hardware
// set-up doesn't. Layout from GBATEK ("DSi Unlaunch"), as TWiLight Menu++ fills it
// (quickmenu/arm9/source/main.cpp, unlaunchRomBoot).

#include <cstdint>

namespace platform {

constexpr uint32_t UNLAUNCH_AUTOLOAD_ADDRESS = 0x02000800;
constexpr int UNLAUNCH_AUTOLOAD_SIZE = 0x400;
// The CRC covers the block from byte 0x10 to its end.
constexpr int UNLAUNCH_CRC_START = 0x10;
constexpr int UNLAUNCH_CRC_LENGTH = UNLAUNCH_AUTOLOAD_SIZE - UNLAUNCH_CRC_START;
// The path: UTF-16 from byte 0x38, at most this many characters before its terminating 0.
constexpr int UNLAUNCH_PATH_MAX = 0x102;

// The DS BIOS's CRC-16 (swiCRC16; CRC-16/MODBUS): reflected polynomial 0xA001, from `start`.
uint16_t biosCrc16(uint16_t start, const uint8_t *data, int size);

// Fills `block` to start `devicePath` ("sdmc:/_nds/x.nds", Unlaunch's own device names).
// False when the path is empty, too long or not ASCII; `block` is then undefined.
bool unlaunchAutoload(const char *devicePath, uint8_t (&block)[UNLAUNCH_AUTOLOAD_SIZE]);

} // namespace platform
