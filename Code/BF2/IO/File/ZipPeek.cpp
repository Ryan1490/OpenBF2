// [CHOSEN, not recovered] See ZipPeek.h.

#include "ZipPeek.h"

#include "unzip.h"

#include <cstdio>

namespace dice {
namespace hfe {
namespace io {
namespace zippeek {

namespace {

std::size_t number(const std::string& data, std::size_t at, int bytes)
{
    std::size_t value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = value << 8 | static_cast<unsigned char>(data[at + i]);
    return value;
}

std::string piece(std::FILE* file, long from, std::size_t size)
{
    std::string data(size, '\0');
    data.resize(size && std::fseek(file, from, SEEK_SET) == 0 ? std::fread(&data[0], 1, size, file) : 0);
    return data;
}

} // anonymous namespace

// The directory of the archive in one read: levels have thousands of entries, and minizip reads each by itself.
std::vector<Entry> entries(const std::string& archive)
{
    std::vector<Entry> all;
    std::FILE* const file = std::fopen(archive.c_str(), "rb");
    if (!file)
        return all;
    std::fseek(file, 0, SEEK_END);
    const long length = std::ftell(file), tail = length < 65557L ? length : 65557L;     // the end record, its longest comment
    const std::string end = tail > 0 ? piece(file, length - tail, static_cast<std::size_t>(tail)) : std::string();
    const std::size_t record = end.rfind("PK\5\6");
    std::string directory;
    if (record != std::string::npos && record + 22 <= end.size() && number(end, record + 12, 4) < 64u * 1024 * 1024)
        directory = piece(file, static_cast<long>(number(end, record + 16, 4)), number(end, record + 12, 4));
    std::fclose(file);
    for (std::size_t at = 0; at + 46 <= directory.size() && directory.compare(at, 4, "PK\1\2") == 0;)
    {
        const std::size_t name = number(directory, at + 28, 2);
        if (at + 46 + name > directory.size())
            break;
        Entry one;
        one.name = directory.substr(at + 46, name);
        one.check = static_cast<unsigned int>(number(directory, at + 16, 4));
        one.size = static_cast<unsigned int>(number(directory, at + 24, 4));
        all.push_back(one);
        at += 46 + name + number(directory, at + 30, 2) + number(directory, at + 32, 2);
    }
    return all;
}

std::vector<std::string> names(const std::string& archive)
{
    std::vector<std::string> all;
    for (const Entry& one : entries(archive))
        all.push_back(one.name);
    return all;
}

std::string read(const std::string& archive, const std::string& name)
{
    std::string data;
    const unzFile file = unzOpen(archive.c_str());
    if (!file)
        return data;
    unz_file_info info;
    if (unzLocateFile(file, name.c_str(), 2) == UNZ_OK && unzGetCurrentFileInfo(file, &info, 0, 0, 0, 0, 0, 0) == UNZ_OK
        && info.uncompressed_size < 128u * 1024 * 1024 && unzOpenCurrentFile(file) == UNZ_OK)
    {
        data.resize(info.uncompressed_size);
        const int got = data.empty() ? 0 : unzReadCurrentFile(file, &data[0], static_cast<unsigned>(data.size()));
        data.resize(got > 0 ? static_cast<std::size_t>(got) : 0);
        unzCloseCurrentFile(file);
    }
    unzClose(file);
    return data;
}

} // namespace zippeek
} // namespace io
} // namespace hfe
} // namespace dice
