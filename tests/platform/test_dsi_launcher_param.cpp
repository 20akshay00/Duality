// Tests for platform/dsi_launcher_param and os::startSystemSettings / the wireless switch.

#include "duality/platform/dsi_launcher_param.h"
#include "duality/platform/os.h"
#include "duality/platform/unlaunch_autoload.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <initializer_list>
#include <vector>

using namespace platform;

TEST(system_settings_launcher_param_layout)
{
    uint8_t block[DSI_LAUNCHER_PARAM_SIZE];
    std::memset(block, 0xAA, sizeof block); // leftovers must not survive
    CHECK(systemSettingsLauncherParam('P', block));
    // TWiLight's block for a European DSi: "CNLT", 0x1801, CRC, HNBP + 00030015 twice, 0x17, 0.
    const uint8_t expected[DSI_LAUNCHER_PARAM_SIZE] = {
        'T', 'L', 'N', 'C', 0x01, 0x18, 0, 0, 'P', 'B', 'N', 'H', 0x15, 0x00, 0x03, 0x00,
        'P', 'B', 'N', 'H', 0x15, 0x00, 0x03, 0x00, 0x17, 0, 0, 0, 0, 0, 0, 0};
    CHECK(std::memcmp(block, expected, 6) == 0);
    CHECK(std::memcmp(block + 8, expected + 8, DSI_LAUNCHER_PARAM_SIZE - 8) == 0);
    const uint16_t crc = biosCrc16(0xFFFF, expected + 8, DSI_LAUNCHER_PARAM_CRC_LENGTH);
    CHECK(block[6] == uint8_t(crc) && block[7] == uint8_t(crc >> 8));
}

TEST(system_settings_launcher_param_refuses_unknown_regions)
{
    uint8_t block[DSI_LAUNCHER_PARAM_SIZE];
    for (char region : {'J', 'E', 'P', 'U', 'C', 'K'})
        CHECK(systemSettingsLauncherParam(region, block));
    for (char region : {'\0', 'X', 'p', '2'})
        CHECK(!systemSettingsLauncherParam(region, block));
}

TEST(start_system_settings_hands_the_block_to_the_platform)
{
    host_platform::reset();
    CHECK(os::startSystemSettings('X') != nullptr);
    CHECK(host_platform::card().rebootBlock.empty());
    CHECK(os::startSystemSettings('E') != nullptr); // the test platform restarts nothing
    const std::vector<uint8_t> &block = host_platform::card().rebootBlock;
    CHECK(block.size() == size_t(DSI_LAUNCHER_PARAM_SIZE) && block[8] == 'E');
}

TEST(wireless_switch_reads_back)
{
    host_platform::reset();
    bool on = false;
    CHECK(os::readWirelessOn(on) == nullptr && on);
    CHECK(os::setWirelessOn(false) == nullptr);
    CHECK(os::readWirelessOn(on) == nullptr && !on);
}
