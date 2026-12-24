// A game's own files in the ROM: the project's files/ folder, packed as it is (duality.mk, FILES_STAMP) into
// the ROM's file system under files/, apart from the engine's (sounds/, maps/, dialogue/, strings/).

#pragma once

#include "duality/platform/platform.h"

#include <cstdint>
#include <type_traits>

/// @page ROM files
/// Reads a game's own files from the ROM: long texts, recorded paths, levels in a format of the game's
/// own. Every file in the project's `files/` folder is packed into the ROM as it is, with its name and its
/// subfolders. Names that start with a dot are left out. The files are read-only and take no
/// memory until they are read.
///
/// Paths are from `files/` ("letters/harbour.txt" is `files/letters/harbour.txt`; "" is the folder
/// itself), with the capitals of the file's name.
///
///     static uint8_t letter[512];
///     const int bytes = rom::read("letters/harbour.txt", 0, letter, sizeof letter);
///     rom::listFolder("letters", [&](const char *name, bool isFolder) { ... });
///
/// Each call opens the file or folder and closes it again, and blocks while it works: use it at
/// a quiet moment (a scene's start, a menu choice), not every frame. Opening takes about 1 ms and each
/// 4 KB about 1 ms more, so read a long file in large pieces. Tables, translated text, art and
/// sound have their own folders, which the build checks and converts.
namespace rom {

/// Reads at most `capacity` bytes of the file at `path`, from byte `offset` on. Returns how
/// many it read (fewer near the file's end, 0 past it), or -1 if there is no such file.
inline int read(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    return platform::readGameFile(path, offset, out, capacity);
}

/// The size of the file at `path` in bytes, or -1 if there is no such file.
inline int size(const char *path)
{
    return platform::gameFileSize(path);
}

/// Calls `each(name, isFolder)` once for every file and folder in the folder at `path`, in no
/// particular order. Returns false if there is no such folder. `name` is valid only during the call.
template <class Each>
bool listFolder(const char *path, Each &&each)
{
    using Function = std::remove_reference_t<Each>; // a lambda, or a reference to one
    return platform::listGameFolder(
        path,
        [](const char *name, bool isFolder, void *context) { (*static_cast<Function *>(context))(name, isFolder); },
        const_cast<void *>(static_cast<const void *>(&each)));
}

} // namespace rom
