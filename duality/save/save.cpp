#include "duality/save/save.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include <cstdio>
#include <initializer_list>

// The file (docs/save-data.html, section 4), little-endian:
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

bool exists(const FileName &f) { return platform::readFile(f.text, nullptr, 0) >= 0; }

uint32_t checksum(const uint8_t *file, int size)
{
    uint32_t crc = core::crc32(file, 16);
    return core::crc32(file + HEADER_BYTES, uint32_t(size - HEADER_BYTES), crc);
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
        detail::put(out + at, f.id, 4);
        out[at + 4] = uint8_t(f.type);
        detail::put(out + at + 5, f.size, 2);
        f.write(object, out + at + RECORD_HEADER_BYTES);
        at += RECORD_HEADER_BYTES + f.size;
    }
    for (int i = 0; i < 4; i++)
        out[i] = MAGIC[i];
    detail::put(out + 4, FORMAT_VERSION, 2);
    detail::put(out + 6, uint32_t(type.count), 2);
    detail::put(out + 8, type.id, 4);
    detail::put(out + 12, uint32_t(at - HEADER_BYTES), 4);
    detail::put(out + 16, checksum(out, at), 4);
    return at;
}

Result decode(const SaveType &type, void *object, const uint8_t *in, int size)
{
    // The header, the checksum, and every record's bounds, before anything is changed.
    if (size < HEADER_BYTES || in[0] != MAGIC[0] || in[1] != MAGIC[1] || in[2] != MAGIC[2] || in[3] != MAGIC[3])
        return Result::Corrupt;
    if (detail::get(in + 4, 2) != FORMAT_VERSION || detail::get(in + 8, 4) != type.id)
        return Result::Corrupt; // a newer format, or another struct's file
    if (detail::get(in + 12, 4) != uint32_t(size - HEADER_BYTES) || detail::get(in + 16, 4) != checksum(in, size))
        return Result::Corrupt;
    const int count = int(detail::get(in + 6, 2));
    int at = HEADER_BYTES;
    for (int r = 0; r < count; r++)
    {
        if (at + RECORD_HEADER_BYTES > size)
            return Result::Corrupt;
        at += RECORD_HEADER_BYTES + int(detail::get(in + at + 5, 2));
        if (at > size)
            return Result::Corrupt;
    }
    if (at != size)
        return Result::Corrupt;

    // Each record into its member, if there is one of the same type.
    at = HEADER_BYTES;
    for (int r = 0; r < count; r++)
    {
        const uint32_t id = detail::get(in + at, 4);
        const Type recordType = Type(in[at + 4]);
        const int valueBytes = int(detail::get(in + at + 5, 2));
        const Field *f = findField(type, id);
        if (f && f->type == recordType)
        {
            // Fixed-size types must have their size; arrays and strings take any.
            const bool sized = recordType == Type::String || recordType == Type::Array8 ||
                               recordType == Type::Array16 || recordType == Type::Array32;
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
        if (n <= DL_SAVE_BYTES && decode(type, object, buffer_, n) == Result::Loaded)
            return i == 0 ? Result::Loaded : Result::Recovered;
        damaged = true;
    }
    return damaged ? Result::Corrupt : Result::Missing;
}

Result storeType(const SaveType &type, const void *object, const char *slot)
{
    if (!available())
        return Result::Unavailable;
    const FileName sav = fileName(slot, "sav"), tmp = fileName(slot, "tmp"), bak = fileName(slot, "bak");
    const int size = encode(type, object, buffer_);

    // 1. The new save, complete, beside the old one.
    if (!platform::writeFile(tmp.text, buffer_, size))
    {
        platform::removeFile(tmp.text);
        return Result::WriteFailed;
    }
    // 2. The old one becomes the backup (a stale backup goes first: renames don't replace).
    if (exists(sav) && !(platform::removeFile(bak.text) && platform::renameFile(sav.text, bak.text)))
        return Result::WriteFailed;
    // 3. The new one takes its place; 4. the backup goes.
    if (!platform::renameFile(tmp.text, sav.text))
        return Result::WriteFailed;
    platform::removeFile(bak.text);
    return Result::Stored;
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
