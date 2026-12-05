// See rom_receiver.h.

#if defined(DL_LINK)

#include "duality/platform/nds/remote/rom_receiver.h"

#include "duality/core/hash.h"
#include "duality/platform/nds/remote/socket_io.h"

#include <nds.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace remote {

namespace {

constexpr int DATA_TIMEOUT_SECONDS = 10; // with no byte arriving, mid-transfer
constexpr u32 BUFFER_BYTES = 32 * 1024;

alignas(32) u8 buffer[BUFFER_BYTES];

bool fileExists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

u32 crcOfFile(const char *path, u32 expectedSize, bool &sizeMatches)
{
    sizeMatches = false;
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    u32 crc = 0, total = 0;
    for (;;)
    {
        size_t got = fread(buffer, 1, sizeof buffer, file);
        if (got == 0)
            break;
        crc = core::crc32(buffer, u32(got), crc);
        total += u32(got);
    }
    fclose(file);
    sizeMatches = total == expectedSize;
    return crc;
}

// "error <why>\n" to the PC, and why for the caller.
const char *refuse(int socketId, const char *why)
{
    char reply[64];
    snprintf(reply, sizeof reply, "error %s\n", why);
    sendText(socketId, reply);
    return why;
}

} // namespace

bool prepareRomFolder()
{
    mkdir(DIRECTORY, 0777);
    if (!fileExists(ROM_PATH) && fileExists(OLD_PATH))
    {
        rename(OLD_PATH, ROM_PATH);
        return true;
    }
    return false;
}

u32 loadOrMakePairingCode()
{
    if (FILE *file = fopen(PAIRING_PATH, "r"))
    {
        unsigned code = 0;
        int read = fscanf(file, "%u", &code);
        fclose(file);
        if (read == 1 && code >= 1000 && code <= 9999)
            return code;
    }
    srand(u32(time(nullptr)) ^ (u32(REG_VCOUNT) << 16) ^ TIMER0_DATA);
    u32 code = 1000 + u32(rand()) % 9000;
    if (FILE *file = fopen(PAIRING_PATH, "w"))
    {
        fprintf(file, "%lu\n", static_cast<unsigned long>(code));
        fclose(file);
    }
    return code;
}

const char *receiveRom(int socketId, const ConnectionHeader &header, u32 pairingCode, RomProgress progress)
{
    if (header.pairingCode != pairingCode)
        return refuse(socketId, "wrong pairing code");
    if (header.romSize == 0 || header.romSize > MAX_ROM_BYTES)
        return refuse(socketId, "size out of range");
    FILE *part = fopen(PART_PATH, "wb");
    if (!part)
        return refuse(socketId, "can't write the SD card");
    sendText(socketId, "go\n");

    u32 have = 0, crc = 0;
    bool written = true;
    while (have < header.romSize)
    {
        u32 chunk = header.romSize - have;
        if (chunk > BUFFER_BYTES)
            chunk = BUFFER_BYTES;
        if (!receiveExactly(socketId, buffer, chunk, DATA_TIMEOUT_SECONDS))
            break;
        crc = core::crc32(buffer, chunk, crc);
        if (fwrite(buffer, 1, chunk, part) != chunk)
        {
            written = false;
            break;
        }
        have += chunk;
        if (progress)
            progress(have, header.romSize);
    }
    if (fclose(part) != 0)
        written = false;

    const char *failure = nullptr;
    if (have < header.romSize)
        failure = written ? "transfer cut off" : "SD card full or failing";
    else if (crc != header.romCrc32)
        failure = "checksum differs (network)";
    else
    {
        bool sizeMatches = false;
        u32 crcOnCard = crcOfFile(PART_PATH, header.romSize, sizeMatches);
        if (!sizeMatches || crcOnCard != header.romCrc32)
            failure = "checksum differs (SD card)";
    }
    if (failure)
    {
        remove(PART_PATH);
        return refuse(socketId, failure);
    }

    // The swap (rom_receiver.h).
    remove(OLD_PATH);
    bool hadRom = fileExists(ROM_PATH);
    if ((hadRom && rename(ROM_PATH, OLD_PATH) != 0) || rename(PART_PATH, ROM_PATH) != 0)
        return refuse(socketId, "can't rename on the SD card");
    remove(OLD_PATH);
    sendText(socketId, "ok\n");
    return nullptr;
}

} // namespace remote

#endif // DL_LINK
