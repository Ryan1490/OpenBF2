#pragma once
// [CHOSEN, not recovered] docs/navmesh.md, "In the level's archive". A zip written again with one file put into it, in place of the one of that name if there
// is one: every other entry keeps its bytes, its time and its order. Nothing from the engine here: Code/Tests/archive_put.cpp.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace io {
namespace archiveput {

typedef std::vector<unsigned char> Bytes;

struct Entry
{
    std::string name;
    std::size_t record = 0, recordSize = 0;     // in the directory
    std::size_t from = 0, size = 0;             // all that belongs to it: its header, its name, its bytes, and what follows them
};

struct File
{
    std::string name;                       // with '/'
    unsigned short method = 0;              // 0 as it is, 8 deflated
    unsigned int crc = 0, size = 0;         // of the file, unpacked
    Bytes packed;
    unsigned short time = 0, date = 0x21;   // as MS-DOS writes them
};

inline unsigned int number(const Bytes& from, std::size_t at, int bytes)
{
    unsigned int value = 0;
    for (int i = bytes; i-- > 0;)
        value = value << 8 | from[at + i];
    return value;
}
inline void append(Bytes& to, unsigned int value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        to.push_back(static_cast<unsigned char>(value >> (8 * i) & 0xFF));
}
inline void set(Bytes& in, std::size_t at, unsigned int value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        in[at + i] = static_cast<unsigned char>(value >> (8 * i) & 0xFF);
}
inline bool isSame(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const char x = a[i] == '\\' ? '/' : a[i], y = b[i] == '\\' ? '/' : b[i];
        if (std::tolower(static_cast<unsigned char>(x)) != std::tolower(static_cast<unsigned char>(y)))
            return false;
    }
    return true;
}

// `directory`, `end`: where that begins, and the record that ends the archive.
inline bool list(const Bytes& zip, std::vector<Entry>& entries, std::size_t& directory, std::size_t& end, std::string& error)
{
    entries.clear();
    error = "it is no zip, or a damaged one";
    const std::size_t kEnd = 22, kRecord = 46, kHeader = 30;
    if (zip.size() < kEnd)
        return false;
    bool found = false;
    for (std::size_t back = kEnd; back <= zip.size() && back <= kEnd + 0xFFFF && !found; ++back)
    {
        end = zip.size() - back;
        found = number(zip, end, 4) == 0x06054b50 && number(zip, end + 20, 2) == back - kEnd;
    }
    if (!found)
        return false;
    const unsigned int count = number(zip, end + 10, 2), size = number(zip, end + 12, 4);
    directory = number(zip, end + 16, 4);
    if (count == 0xFFFF || directory == 0xFFFFFFFFu || number(zip, end + 4, 4) != 0)
    {
        error = "it is a zip of a kind that the game does not read";
        return false;
    }
    if (directory > end || size > end - directory)
        return false;
    std::vector<std::size_t> starts;
    std::size_t at = directory;
    for (unsigned int i = 0; i < count; ++i)
    {
        if (at + kRecord > end || number(zip, at, 4) != 0x02014b50)
            return false;
        Entry one;
        const unsigned int name = number(zip, at + 28, 2);
        one.record = at;
        one.recordSize = kRecord + name + number(zip, at + 30, 2) + number(zip, at + 32, 2);
        one.from = number(zip, at + 42, 4);
        if (at + one.recordSize > end || one.from + kHeader > directory || number(zip, one.from, 4) != 0x04034b50)
            return false;
        one.name.assign(zip.begin() + at + kRecord, zip.begin() + at + kRecord + name);
        one.size = kHeader + number(zip, one.from + 26, 2) + number(zip, one.from + 28, 2) + number(zip, at + 20, 4);
        starts.push_back(one.from);
        entries.push_back(one);
        at += one.recordSize;
    }
    std::sort(starts.begin(), starts.end());
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const std::vector<std::size_t>::const_iterator next = std::upper_bound(starts.begin(), starts.end(), entries[i].from);
        const std::size_t room = (next == starts.end() ? directory : *next) - entries[i].from;
        if (entries[i].size > room)
            return false;
        // What stands between an entry and the next one belongs to it: a descriptor of its sizes, or nothing.
        if (number(zip, entries[i].from + 6, 2) & 8)
            entries[i].size = room;
    }
    error.clear();
    return true;
}

inline bool put(const Bytes& zip, const File& file, Bytes& out, std::string& error)
{
    std::vector<Entry> entries;
    std::size_t directory = 0, end = 0;
    if (!list(zip, entries, directory, end, error))
        return false;
    out.clear();
    out.reserve(zip.size() + file.packed.size() + 256);
    Bytes records;
    unsigned int count = 0;
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (isSame(entries[i].name, file.name))
            continue;
        const std::size_t record = records.size();
        records.insert(records.end(), zip.begin() + entries[i].record, zip.begin() + entries[i].record + entries[i].recordSize);
        set(records, record + 42, static_cast<unsigned int>(out.size()), 4);
        out.insert(out.end(), zip.begin() + entries[i].from, zip.begin() + entries[i].from + entries[i].size);
        ++count;
    }
    const std::size_t at = out.size();
    const unsigned long long whole = static_cast<unsigned long long>(at) + file.packed.size() + records.size() + 2 * file.name.size() + 256;
    if (whole > 0x7FFFFFFFull || count >= 0xFFFE)
    {
        error = "it would become too large for the game";
        return false;
    }
    const unsigned int packed = static_cast<unsigned int>(file.packed.size()), name = static_cast<unsigned int>(file.name.size());
    append(out, 0x04034b50, 4);
    Bytes fields;                               // the same in the header and in the directory
    append(fields, 20, 2);
    append(fields, 0, 2);
    append(fields, file.method, 2);
    append(fields, file.time, 2);
    append(fields, file.date, 2);
    append(fields, file.crc, 4);
    append(fields, packed, 4);
    append(fields, file.size, 4);
    append(fields, name, 2);
    append(fields, 0, 2);
    out.insert(out.end(), fields.begin(), fields.end());
    out.insert(out.end(), file.name.begin(), file.name.end());
    out.insert(out.end(), file.packed.begin(), file.packed.end());
    append(records, 0x02014b50, 4);
    append(records, 20, 2);
    records.insert(records.end(), fields.begin(), fields.end());
    append(records, 0, 2);                      // no comment, on the first disk, nothing special about it
    append(records, 0, 2);
    append(records, 0, 2);
    append(records, 0, 4);
    append(records, static_cast<unsigned int>(at), 4);
    records.insert(records.end(), file.name.begin(), file.name.end());
    ++count;
    const unsigned int where = static_cast<unsigned int>(out.size());
    out.insert(out.end(), records.begin(), records.end());
    const std::size_t last = out.size();
    out.insert(out.end(), zip.begin() + end, zip.end());        // with its comment
    set(out, last + 8, count, 2);
    set(out, last + 10, count, 2);
    set(out, last + 12, static_cast<unsigned int>(records.size()), 4);
    set(out, last + 16, where, 4);
    return true;
}

// Whether `now` holds everything of `before` but that file, byte for byte, and in its order: asked before one takes the place of the other.
inline bool keeps(const Bytes& before, const Bytes& now, const std::string& name, std::string& error)
{
    std::vector<Entry> old, fresh;
    std::size_t directory = 0, end = 0;
    if (!list(before, old, directory, end, error) || !list(now, fresh, directory, end, error))
        return false;
    error = "what has been written is not what it should be";
    std::size_t next = 0;
    for (std::size_t i = 0; i < old.size(); ++i)
    {
        if (isSame(old[i].name, name))
            continue;
        if (next >= fresh.size() || fresh[next].name != old[i].name || fresh[next].size != old[i].size
            || !std::equal(before.begin() + old[i].from, before.begin() + old[i].from + old[i].size, now.begin() + fresh[next].from))
            return false;
        ++next;
    }
    if (next + 1 != fresh.size() || !isSame(fresh[next].name, name))
        return false;
    error.clear();
    return true;
}

} // namespace archiveput
} // namespace io
} // namespace hfe
} // namespace dice
