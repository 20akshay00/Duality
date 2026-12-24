// A path looked up with its exact capitals. Windows and macOS open "Map.txt" as "map.txt" and the DS
// doesn't, so a wrong capital would work on the PC host and fail only on the console.

#pragma once

#include <filesystem>
#include <optional>

// `path` (UTF-8, '/' between its parts; "" is `root` itself) under `root`, or nothing if a part isn't there
// under exactly that name.
std::optional<std::filesystem::path> exactCasePath(const std::filesystem::path &root, const char *path);
