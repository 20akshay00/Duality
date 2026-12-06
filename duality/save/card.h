// Files anywhere on the card: a launcher's ROM list, a picture or level a player put there,
// another program's settings file. A game's own data goes through save.h. Paths are from the card's root,
// so the same path works on a DSi's SD card ("sd:/") and a flashcart's ("fat:/"); on the PC
// host the card is a folder (--card FOLDER, or DUALITY_CARD_DIR).
//
//     uint8_t header[0x200];
//     if (card::read("roms/nds/game.nds", 0, header, sizeof header) == sizeof header) ...
//     card::listFolder("roms/nds", [&](const char *name, bool isFolder) { ... });
//     card::write("_nds/app/settings.ini", text, length);

#pragma once

#include "duality/platform/platform.h"

#include <cstdint>
#include <type_traits>

/// @page Card files
/// Reads and writes files anywhere on the SD card: a launcher's list of ROMs, a picture a
/// player put on the card, another program's settings file. A game's own data goes through save
/// data instead.
///
/// Paths are from the card's root ("roms/nds/game.nds"; "" is the root), so the same path
/// works on a DSi's own SD card and a flashcart's. On the PC host the card is a folder: run it
/// with `--card FOLDER`, or set DUALITY_CARD_DIR. Without a card every call fails.
///
///     uint8_t header[0x200];
///     card::read("roms/nds/game.nds", 0, header, sizeof header);
///     card::listFolder("roms/nds", [&](const char *name, bool isFolder) { ... });
///     card::write("_nds/app/settings.ini", text, length);
///
/// Each call opens the file or folder and closes it again, and blocks while it works: use it at
/// a quiet moment (a scene's start, a menu choice), not every frame.
namespace card {

/// Reads at most `capacity` bytes of the file at `path`, from byte `offset` on. Returns how
/// many it read (fewer near the file's end, 0 past it), or -1 if there is no such file or no card.
inline int read(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    return platform::readCardFile(path, offset, out, capacity);
}

/// Creates or replaces the whole file at `path` with `size` bytes of `data`; its folder must exist.
/// Returns true once the new file is in place.
///
/// The bytes go to "<path>.new" first; only when all of them are written is the old file removed
/// and the new one renamed into place. A failed write (a full card) leaves the old file as it was.
/// If the power goes in the moment between, "<path>.new" holds the new content.
inline bool write(const char *path, const uint8_t *data, int size)
{
    return platform::writeCardFile(path, data, size);
}

/// The card's root as other programs write paths on it: "sd:/" on a DSi's own SD card, "fat:/"
/// on a flashcart, "" without a card. A path for another program is this plus a path from the
/// root. PC host: "sd:/".
inline const char *root()
{
    return platform::cardRoot();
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
