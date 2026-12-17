#pragma once

// The DSi's own warm-boot block (os::startSystemSettings). After a warm reset the DSi's menu looks
// at main RAM 0x02000300: when it finds this block ("CNLT") with a valid CRC, it starts the title
// the block names instead of showing its menu. Layout as TWiLight Menu++ fills it
// (settings/arm9/source/common/cardlaunch.h, dsiLaunchSystemSettings).

#include <cstdint>

namespace platform {

constexpr uint32_t DSI_LAUNCHER_PARAM_ADDRESS = 0x02000300;
constexpr int DSI_LAUNCHER_PARAM_SIZE = 0x20;
// The CRC (at 0x06) covers the block from byte 0x08 to its end.
constexpr int DSI_LAUNCHER_PARAM_CRC_START = 0x08;
constexpr int DSI_LAUNCHER_PARAM_CRC_LENGTH = DSI_LAUNCHER_PARAM_SIZE - DSI_LAUNCHER_PARAM_CRC_START;

// Fills `block` to start System Settings, title 00030015-484E42xx ("HNB" + the region letter:
// J Japan, E USA, P Europe, U Australia, C China, K Korea). False for any other letter.
bool systemSettingsLauncherParam(char region, uint8_t (&block)[DSI_LAUNCHER_PARAM_SIZE]);

} // namespace platform
