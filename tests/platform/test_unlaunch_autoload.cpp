// Tests for platform/unlaunch_autoload and os::rebootInto's checks.

#include "duality/platform/os.h"
#include "duality/platform/unlaunch_autoload.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>

using namespace platform;

namespace {

uint16_t at16(const uint8_t *block, int at) { return uint16_t(block[at] | block[at + 1] << 8); }

std::string pathIn(const uint8_t *block)
{
    std::string path;
    for (int at = 0x38; at < UNLAUNCH_AUTOLOAD_SIZE && at16(block, at) != 0; at += 2)
        path += char(at16(block, at));
    return path;
}

} // namespace

TEST(bios_crc16_is_crc16_modbus)
{
    const char *check = "123456789"; // the CRC catalogue's check string
    CHECK(biosCrc16(0xFFFF, reinterpret_cast<const uint8_t *>(check), 9) == 0x4B37);
    CHECK(biosCrc16(0xFFFF, nullptr, 0) == 0xFFFF);
}

TEST(unlaunch_autoload_block_layout)
{
    static uint8_t block[UNLAUNCH_AUTOLOAD_SIZE];
    std::memset(block, 0xAA, sizeof block); // leftovers must not survive
    CHECK(unlaunchAutoload("sdmc:/_nds/TWiLightMenu/main.srldr", block));
    CHECK(std::memcmp(block, "AutoLoadInfo", 12) == 0);
    CHECK(at16(block, 0x0C) == 0x3F0);
    CHECK(at16(block, 0x0E) == biosCrc16(0xFFFF, block + 0x10, 0x3F0));
    CHECK(block[0x10] == 0x03 && block[0x11] == 0 && block[0x12] == 0 && block[0x13] == 0);
    CHECK(at16(block, 0x14) == 0x7FFF && at16(block, 0x16) == 0x7FFF);
    for (int at = 0x18; at < 0x38; at++)
        CHECK(block[at] == 0);
    CHECK(pathIn(block) == "sdmc:/_nds/TWiLightMenu/main.srldr");
    CHECK(block[UNLAUNCH_AUTOLOAD_SIZE - 1] == 0);
}

TEST(unlaunch_autoload_refuses_bad_paths)
{
    static uint8_t block[UNLAUNCH_AUTOLOAD_SIZE];
    CHECK(!unlaunchAutoload("", block));
    CHECK(!unlaunchAutoload("sdmc:/caf\xC3\xA9.nds", block));
    std::string longest(UNLAUNCH_PATH_MAX, 'a');
    CHECK(unlaunchAutoload(longest.c_str(), block));
    CHECK(at16(block, 0x38 + 2 * UNLAUNCH_PATH_MAX) == 0); // still ends in a 0
    CHECK(!unlaunchAutoload((longest + "a").c_str(), block));
}

TEST(reboot_into_checks_the_file_then_hands_over_the_block)
{
    host_platform::card() = {};
    CHECK(std::strcmp(os::rebootInto("_nds/TWiLightMenu/main.srldr"), "no such file on the SD card") == 0);
    CHECK(host_platform::card().rebootBlock.empty());

    host_platform::card().files["_nds/TWiLightMenu/main.srldr"] = {1, 2, 3};
    os::rebootInto("_nds/TWiLightMenu/main.srldr");
    const std::vector<uint8_t> &block = host_platform::card().rebootBlock;
    CHECK(int(block.size()) == UNLAUNCH_AUTOLOAD_SIZE && pathIn(block.data()) == "sdmc:/_nds/TWiLightMenu/main.srldr");

    host_platform::card() = {};
    host_platform::card().present = false;
    CHECK(std::strcmp(os::rebootInto("a.nds"), "the file must be on the DSi's SD card") == 0);
    host_platform::card() = {};
}
