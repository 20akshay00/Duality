// Reading files anywhere on the card: a launcher's ROM list, a picture or level a player put
// there. Read only; a game's own data goes through save.h. Paths are from the card's root,
// so the same path works on a DSi's SD card ("sd:/") and a flashcart's ("fat:/"); on the PC
// host the card is a folder (--card FOLDER, or DUALITY_CARD_DIR).
//
//     uint8_t header[0x200];
//     if (card::read("roms/nds/game.nds", 0, header, sizeof header) == sizeof header) ...
//     card::listFolder("roms/nds", [&](const char *name, bool isFolder) { ... });

#pragma once

#include "duality/platform/platform.h"

#include <cstdint>
#include <type_traits>

/// @page Card files
/// Reads files anywhere on the SD card, read only: a launcher's list of ROMs, a picture a
/// player put on the card. A game's own data goes through save data instead.
///
/// Paths are from the card's root ("roms/nds/game.nds"; "" is the root), so the same path
/// works on a DSi's own SD card and a flashcart's. On the PC host the card is a folder: run it
/// with `--card FOLDER`, or set DUALITY_CARD_DIR. Without a card every call fails.
///
///     uint8_t header[0x200];
///     card::read("roms/nds/game.nds", 0, header, sizeof header);
///     card::listFolder("roms/nds", [&](const char *name, bool isFolder) { ... });
///
/// Each call opens the file or folder and closes it again, and blocks while it reads: read at
/// a quiet moment (a scene's start), not every frame.
namespace card {

/// Reads at most `capacity` bytes of the file at `path`, from byte `offset` on. Returns how
/// many it read (fewer near the file's end, 0 past it), or -1 if there is no such file or no card.
inline int read(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    return platform::readCardFile(path, offset, out, capacity);
}

/// Calls `each(name, isFolder)` once for every file and folder in the folder at `path`, in the
/// card's order (not sorted). Returns false if there is no such folder or no card. `name` is
/// valid only during the call.
template <class Each>
bool listFolder(const char *path, Each &&each)
{
    using Function = std::remove_reference_t<Each>; // a lambda, or a reference to one
    return platform::listCardFolder(
        path,
        [](const char *name, bool isFolder, void *context) { (*static_cast<Function *>(context))(name, isFolder); },
        const_cast<void *>(static_cast<const void *>(&each)));
}

} // namespace card
