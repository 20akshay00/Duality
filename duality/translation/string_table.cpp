#include "duality/translation/string_table.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/platform/os.h"
#include "duality/platform/platform.h"
#include "duality/translation/string_file.h"

#include <cstring>

namespace translation {

namespace {

char codes[string_file::MAX_LANGUAGES][string_file::LANGUAGE_CODE_SIZE] = {};
int codeCount = 0;
int current = -1;
int asked = -1; // setLanguage's, for applyLanguageChange

uint8_t *block = nullptr; // largestTable bytes, made by init()
uint32_t blockSize = 0;
// The current table, inside the block.
int entryCount = 0;
const uint32_t *hashes = nullptr;
const uint32_t *offsets = nullptr;
const char *texts = nullptr;
uint32_t textBytes = 0;

uint16_t revision_ = 1;

// Reads a whole ROM file into `to` (at most `capacity` bytes); the bytes read, or -1 if there is no such file.
int readFile(const char *path, void *to, uint32_t capacity)
{
    const int file = platform::openRomFile(path);
    if (file < 0)
        return -1;
    const int read = platform::readRomFile(file, to, int(capacity));
    platform::closeRomFile(file);
    return read;
}

int indexOf(const char *code)
{
    for (int i = 0; i < codeCount; i++)
        if (std::strcmp(codes[i], code) == 0)
            return i;
    return -1;
}

} // namespace

void init()
{
    reset();
    string_file::StringLanguagesHeader header;
    const int file = platform::openRomFile("strings/languages.bin");
    if (file < 0)
        return; // the game has no strings.csv
    const bool headerRead = platform::readRomFile(file, &header, int(sizeof header)) == int(sizeof header);
    DL_ASSERT(headerRead && std::memcmp(header.magic, string_file::LANGUAGES_MAGIC, 4) == 0 &&
                  header.version == string_file::VERSION,
              "strings/languages.bin isn't a strings table of this engine's version: build the game again");
    DL_ASSERT(header.count > 0 && header.count <= string_file::MAX_LANGUAGES,
              "strings/languages.bin: %d languages (1 to %d)", int(header.count), string_file::MAX_LANGUAGES);
    const int codeBytes = header.count * string_file::LANGUAGE_CODE_SIZE;
    DL_ASSERT(platform::readRomFile(file, codes, codeBytes) == codeBytes, "strings/languages.bin is cut short");
    platform::closeRomFile(file);
    codeCount = header.count;
    for (int i = 0; i < codeCount; i++)
        codes[i][string_file::LANGUAGE_CODE_SIZE - 1] = '\0';

    // The one allocation: every language is read into this block.
    blockSize = header.largestTable;
    block = new uint8_t[blockSize];
    if (!setLanguage(consoleLanguage()))
        setLanguage(codes[0]);
    applyLanguageChange();
}

void reset()
{
    delete[] block;
    block = nullptr;
    blockSize = 0;
    codeCount = 0;
    current = asked = -1;
    entryCount = 0;
    hashes = offsets = nullptr;
    texts = nullptr;
    textBytes = 0;
    revision_ = uint16_t(revision_ + 1 == 0 ? 1 : revision_ + 1); // labels translated before look again
}

int languageCount() { return codeCount; }

const char *languageAt(int index) { return index >= 0 && index < codeCount ? codes[index] : ""; }

const char *language() { return current >= 0 ? codes[current] : ""; }

bool setLanguage(const char *code)
{
    const int index = code ? indexOf(code) : -1;
    if (index < 0)
        return false;
    asked = index;
    return true;
}

bool applyLanguageChange()
{
    const int index = asked;
    asked = -1;
    if (index < 0 || index == current)
        return false;
    char path[32];
    std::strcpy(path, "strings/");
    std::strcat(path, codes[index]);
    std::strcat(path, ".bin");
    const int size = readFile(path, block, blockSize);
    DL_ASSERT(size >= int(sizeof(string_file::StringTableHeader)), "%s is missing from the ROM's files", path);

    string_file::StringTableHeader header;
    std::memcpy(&header, block, sizeof header);
    DL_ASSERT(std::memcmp(header.magic, string_file::TABLE_MAGIC, 4) == 0 && header.version == string_file::VERSION,
              "%s isn't a strings table of this engine's version: build the game again", path);
    const uint32_t indexBytes = sizeof header + 8u * header.count;
    DL_ASSERT(uint32_t(size) >= indexBytes, "%s is cut short", path);
    entryCount = header.count;
    hashes = reinterpret_cast<const uint32_t *>(block + sizeof header); // 4-byte aligned: new[] and an 8-byte header
    offsets = hashes + entryCount;
    texts = reinterpret_cast<const char *>(block + indexBytes);
    textBytes = uint32_t(size) - indexBytes;
    DL_ASSERT(textBytes > 0 && texts[textBytes - 1] == '\0', "%s: the text doesn't end in a NUL", path);
    current = index;
    revision_ = uint16_t(revision_ + 1 == 0 ? 1 : revision_ + 1);
    return true;
}

const char *consoleLanguage()
{
    switch (os::language())
    {
    case os::Language::Japanese: return "ja";
    case os::Language::English: return "en";
    case os::Language::French: return "fr";
    case os::Language::German: return "de";
    case os::Language::Italian: return "it";
    case os::Language::Spanish: return "es";
    case os::Language::Chinese: return "zh";
    case os::Language::Korean: return "ko";
    }
    return "en";
}

const char *find(const char *key)
{
    if (entryCount == 0 || !key || !*key)
        return nullptr;
    const uint32_t hash = core::hashName(key);
    int low = 0, high = entryCount; // binary search over the sorted hashes
    while (low < high)
    {
        const int mid = (low + high) / 2;
        if (hashes[mid] < hash)
            low = mid + 1;
        else
            high = mid;
    }
    if (low == entryCount || hashes[low] != hash)
        return nullptr;
    return offsets[low] < textBytes ? texts + offsets[low] : nullptr;
}

uint16_t revision() { return revision_; }

} // namespace translation
