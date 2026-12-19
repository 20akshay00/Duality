// The string table's files in the ROM (docs/game-features-plan.md, F9), written by the build from the
// game's strings.csv (asset_pipeline/strings/string_table_builder.h) and read by translation::.
//
//   strings/languages.bin   StringLanguagesHeader, then `count` codes of LANGUAGE_CODE_SIZE bytes
//                           ("en", "fr", ...), in the CSV's column order: the first is the default.
//   strings/CODE.bin        StringTableHeader, then `count` key hashes (core::hashName, ascending),
//                           `count` offsets into the text, and the text: NUL-terminated Latin-1,
//                           RichTextLabel markup baked (render/text/markup_codes.h).
//
// A key is found by its hash alone (keys aren't in the ROM): the build stops on two keys with the
// same hash.
#pragma once

#include <cstdint>

namespace string_file {

constexpr char LANGUAGES_MAGIC[4] = {'D', 'L', 'L', 'G'};
constexpr char TABLE_MAGIC[4] = {'D', 'L', 'S', 'T'};
constexpr uint16_t VERSION = 1;
constexpr int LANGUAGE_CODE_SIZE = 8; // a code and its NUL: "pt_BR" fits
constexpr int MAX_LANGUAGES = 16;

struct StringLanguagesHeader
{
    char magic[4];
    uint16_t version;
    uint16_t count;
    uint32_t largestTable; // bytes of the largest CODE.bin: the one block every language is read into
};

struct StringTableHeader
{
    char magic[4];
    uint16_t version;
    uint16_t count;
};

static_assert(sizeof(StringLanguagesHeader) == 12 && sizeof(StringTableHeader) == 8, "the files' layout");

} // namespace string_file
