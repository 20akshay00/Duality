#include "duality/save/save.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

// The file (docs/learning/save-data.html, section 4), little-endian:
//   header (20 bytes)
//     char[4] magic        "DLSV"
//     u16     version      FORMAT_VERSION
//     u16     recordCount
//     u32     typeId       core::hashName(the struct's saved name)
//     u32     payloadBytes the records' bytes
//     u32     crc32        of the 16 bytes before it, then of the records
//   records
//     u32 fieldId; u8 type; u16 size; value[size]

namespace save {

namespace {

constexpr uint8_t MAGIC[4] = {'D', 'L', 'S', 'V'};
constexpr uint16_t FORMAT_VERSION = 1;
constexpr int MAX_SLOT = 32;

uint8_t buffer_[DL_SAVE_BYTES + 1]; // one byte more: a longer file is detected

// "save" + ".sav" -> "save.sav"
struct FileName
{
    char text[MAX_SLOT + 5];
};

FileName fileName(const char *slot, const char *extension)
{
    DL_ASSERT(slot && slot[0], "save: a slot needs a name");
    FileName f;
    int n = std::snprintf(f.text, sizeof f.text, "%s.%s", slot, extension);
    DL_ASSERT(n > 0 && n < int(sizeof f.text), "save: slot name '%s' is longer than %d characters", slot, MAX_SLOT);
    return f;
}

bool fileExists(const FileName &f) { return platform::readFile(f.text, nullptr, 0) >= 0; }

uint32_t checksum(const uint8_t *file, int size)
{
    uint32_t crc = core::crc32(file, 16);
    return core::crc32(file + HEADER_BYTES, uint32_t(size - HEADER_BYTES), crc);
}

// The header, the checksum and every record's bounds, whichever struct wrote the file.
bool isIntact(const uint8_t *in, int size)
{
    using detail::get;
    if (size < HEADER_BYTES || size > DL_SAVE_BYTES || std::memcmp(in, MAGIC, 4) != 0)
        return false;
    if (get<uint16_t>(in + 4) != FORMAT_VERSION) // a newer format
        return false;
    if (get<uint32_t>(in + 12) != uint32_t(size - HEADER_BYTES) || get<uint32_t>(in + 16) != checksum(in, size))
        return false;
    const int count = get<uint16_t>(in + 6);
    int at = HEADER_BYTES;
    for (int r = 0; r < count; r++)
    {
        if (at + RECORD_HEADER_BYTES > size)
            return false;
        at += RECORD_HEADER_BYTES + get<uint16_t>(in + at + 5);
        if (at > size)
            return false;
    }
    return at == size;
}

// Tries the slot's files in the order a load does: `accept(size)` looks at each one in buffer_ and says
// whether it will do.
template <class Accept>
Result readSlot(const char *slot, Accept &&accept)
{
    if (!available())
        return Result::Unavailable;
    // save.tmp before save.bak: a complete .tmp is newer (the store stopped between renames).
    const FileName names[] = {fileName(slot, "sav"), fileName(slot, "tmp"), fileName(slot, "bak")};
    bool damaged = false;
    for (int i = 0; i < 3; i++)
    {
        const int n = platform::readFile(names[i].text, buffer_, DL_SAVE_BYTES + 1);
        if (n < 0)
            continue;
        if (accept(n))
            return i == 0 ? Result::Loaded : Result::Recovered;
        damaged = true;
    }
    return damaged ? Result::Corrupt : Result::Missing;
}

// Writes the first `size` bytes of buffer_ as the slot's save.
Result writeSlot(const char *slot, int size)
{
    const FileName sav = fileName(slot, "sav"), tmp = fileName(slot, "tmp"), bak = fileName(slot, "bak");

    // 1. The new save, complete, beside the old one.
    if (!platform::writeFile(tmp.text, buffer_, size))
    {
        platform::removeFile(tmp.text);
        return Result::WriteFailed;
    }
    // 2. The old one becomes the backup (a stale backup goes first: renames don't replace).
    if (fileExists(sav) && !(platform::removeFile(bak.text) && platform::renameFile(sav.text, bak.text)))
        return Result::WriteFailed;
    // 3. The new one takes its place; 4. the backup goes.
    if (!platform::renameFile(tmp.text, sav.text))
        return Result::WriteFailed;
    platform::removeFile(bak.text);
    return Result::Stored;
}

const Field *findField(const SaveType &type, uint32_t id)
{
    for (int i = 0; i < type.count; i++)
        if (type.fields[i].id == id)
            return &type.fields[i];
    return nullptr;
}

} // namespace

const char *resultName(Result result)
{
    switch (result)
    {
    case Result::Loaded: return "Loaded";
    case Result::Recovered: return "Recovered";
    case Result::Missing: return "Missing";
    case Result::Corrupt: return "Corrupt";
    case Result::Unavailable: return "Unavailable";
    case Result::Stored: return "Stored";
    case Result::WriteFailed: return "WriteFailed";
    case Result::Erased: return "Erased";
    }
    return "?";
}

int encode(const SaveType &type, const void *object, uint8_t *out)
{
    int at = HEADER_BYTES;
    for (int i = 0; i < type.count; i++)
    {
        const Field &f = type.fields[i];
        detail::put(out + at, f.id);
        out[at + 4] = uint8_t(f.type);
        detail::put(out + at + 5, f.size);
        f.write(object, out + at + RECORD_HEADER_BYTES);
        at += RECORD_HEADER_BYTES + f.size;
    }
    std::memcpy(out, MAGIC, 4);
    detail::put(out + 4, FORMAT_VERSION);
    detail::put(out + 6, uint16_t(type.count));
    detail::put(out + 8, type.id);
    detail::put(out + 12, uint32_t(at - HEADER_BYTES));
    detail::put(out + 16, checksum(out, at));
    return at;
}

Result decode(const SaveType &type, void *object, const uint8_t *in, int size)
{
    // The whole file is checked before anything is changed.
    using detail::get;
    if (!isIntact(in, size) || get<uint32_t>(in + 8) != type.id) // damaged, or another struct's file
        return Result::Corrupt;

    // Each record into its member, if there is one of the same type.
    const int count = get<uint16_t>(in + 6);
    int at = HEADER_BYTES;
    for (int r = 0; r < count; r++)
    {
        const uint32_t id = get<uint32_t>(in + at);
        const ValueType recordType = ValueType(in[at + 4]);
        const int valueBytes = get<uint16_t>(in + at + 5);
        const Field *f = findField(type, id);
        if (f && f->type == recordType)
        {
            // Fixed-size types must have their size; arrays and strings take any.
            const bool sized = recordType == ValueType::String || recordType == ValueType::Array8 ||
                               recordType == ValueType::Array16 || recordType == ValueType::Array32;
            if (sized || valueBytes == f->size)
                f->read(object, in + at + RECORD_HEADER_BYTES, valueBytes);
        }
        at += RECORD_HEADER_BYTES + valueBytes;
    }
    return Result::Loaded;
}

bool available() { return platform::storageAvailable(); }

Result loadType(const SaveType &type, void *object, const char *slot)
{
    return readSlot(slot, [&](int size) { return decode(type, object, buffer_, size) == Result::Loaded; });
}

Result storeType(const SaveType &type, const void *object, const char *slot)
{
    if (!available())
        return Result::Unavailable;
    return writeSlot(slot, encode(type, object, buffer_));
}

bool exists(const char *slot)
{
    const Result found = readSlot(slot, [](int size) { return isIntact(buffer_, size); });
    return found == Result::Loaded || found == Result::Recovered;
}

Result copy(const char *from, const char *to)
{
    int size = 0;
    const Result found = readSlot(from, [&](int n) { return isIntact(buffer_, size = n); });
    if (found != Result::Loaded && found != Result::Recovered)
        return found;
    return std::strcmp(from, to) == 0 ? Result::Stored : writeSlot(to, size);
}

Result erase(const char *slot)
{
    if (!available())
        return Result::Unavailable;
    bool ok = true;
    for (const char *ext : {"sav", "tmp", "bak"})
        ok &= platform::removeFile(fileName(slot, ext).text);
    return ok ? Result::Erased : Result::WriteFailed;
}

} // namespace save
