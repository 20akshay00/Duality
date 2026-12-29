// See rom_receiver.h.

#if defined(DL_LINK)

#include "duality/platform/nds/dsi_link/rom_receiver.h"

#include "duality/core/hash.h"
#include "duality/platform/nds/dsi_link/socket_io.h"
#include "duality/platform/platform.h"

#include <nds.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace dsi_link {

namespace {

constexpr int DATA_TIMEOUT_SECONDS = 10; // with no byte arriving, mid-transfer
constexpr u32 BUFFER_BYTES = 32 * 1024;

alignas(32) u8 buffer[BUFFER_BYTES];

bool fileExists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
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

const char *RomReceiver::begin(int socketId, const ConnectionHeader &header, u32 pairingCode)
{
    socket_ = socketId;
    failure_ = nullptr;
    if (header.pairingCode != pairingCode)
        return refuse(socketId, "wrong pairing code");
    if (header.romSize == 0 || header.romSize > MAX_ROM_BYTES)
        return refuse(socketId, "size out of range");
    file_ = fopen(PART_PATH, "wb");
    if (!file_)
        return refuse(socketId, "can't write the SD card");
    sendText(socketId, "go\n");
    total_ = header.romSize;
    expectedCrc_ = header.romCrc32;
    have_ = fill_ = checked_ = crc_ = 0;
    written_ = true;
    lastByteAt_ = long(time(nullptr));
    stage_ = Stage::Receiving;
    return nullptr;
}

bool RomReceiver::step(u32 budgetMicros)
{
    const u32 startTicks = platform::ticks();
    if (stage_ == Stage::Receiving)
        stepReceiving(startTicks, budgetMicros);
    if (stage_ == Stage::Checking)
        stepChecking(startTicks, budgetMicros);
    return stage_ == Stage::Idle;
}

void RomReceiver::stepReceiving(u32 startTicks, u32 budgetMicros)
{
    while (stage_ == Stage::Receiving)
    {
        if (budgetMicros && platform::ticksToMicros(platform::ticks() - startTicks) >= budgetMicros)
            return;
        u32 chunk = total_ - have_;
        if (chunk > BUFFER_BYTES)
            chunk = BUFFER_BYTES;
        int got = recv(socket_, buffer + fill_, chunk - fill_, 0);
        if (got > 0)
        {
            fill_ += u32(got);
            lastByteAt_ = long(time(nullptr));
            if (fill_ < chunk)
                continue;
            // A whole chunk: into the CRC and onto the card.
            crc_ = core::crc32(buffer, chunk, crc_);
            if (fwrite(buffer, 1, chunk, file_) != chunk)
            {
                written_ = false;
                finishReceiving();
                return;
            }
            have_ += chunk;
            fill_ = 0;
            if (have_ == total_)
                finishReceiving();
            continue;
        }
        if (got == 0 || (errno != EWOULDBLOCK && errno != EAGAIN) ||
            long(time(nullptr)) > lastByteAt_ + DATA_TIMEOUT_SECONDS)
        {
            finishReceiving(); // closed by the PC, a network error, or silence
            return;
        }
        cothread_yield(); // the IP stack runs in its own thread (socket_io.h)
    }
}

void RomReceiver::finishReceiving()
{
    if (fclose(file_) != 0)
        written_ = false;
    file_ = nullptr;
    if (have_ < total_)
        return fail(written_ ? "transfer cut off" : "SD card full or failing");
    if (crc_ != expectedCrc_)
        return fail("checksum differs (network)");
    // Read it back: the card must hold what arrived.
    file_ = fopen(PART_PATH, "rb");
    if (!file_)
        return fail("checksum differs (SD card)");
    crc_ = 0;
    stage_ = Stage::Checking;
}

void RomReceiver::stepChecking(u32 startTicks, u32 budgetMicros)
{
    while (stage_ == Stage::Checking)
    {
        if (budgetMicros && platform::ticksToMicros(platform::ticks() - startTicks) >= budgetMicros)
            return;
        size_t got = fread(buffer, 1, sizeof buffer, file_);
        if (got == 0)
        {
            finishChecking();
            return;
        }
        crc_ = core::crc32(buffer, u32(got), crc_);
        checked_ += u32(got);
    }
}

void RomReceiver::finishChecking()
{
    fclose(file_);
    file_ = nullptr;
    if (checked_ != total_ || crc_ != expectedCrc_)
        return fail("checksum differs (SD card)");

    // The swap (the comment at the top of rom_receiver.h).
    remove(OLD_PATH);
    bool hadRom = fileExists(ROM_PATH);
    if ((hadRom && rename(ROM_PATH, OLD_PATH) != 0) || rename(PART_PATH, ROM_PATH) != 0)
        return fail("can't rename on the SD card");
    remove(OLD_PATH);
    sendText(socket_, "ok\n");
    stage_ = Stage::Idle;
}

void RomReceiver::fail(const char *why)
{
    if (file_)
        fclose(file_);
    file_ = nullptr;
    remove(PART_PATH);
    failure_ = refuse(socket_, why);
    stage_ = Stage::Idle;
}

} // namespace dsi_link

#endif // DL_LINK
