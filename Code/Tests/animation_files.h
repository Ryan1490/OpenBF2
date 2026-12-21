#pragma once
// [CHOSEN, not recovered] Local fixture for Ryan1490/OpenBF2#9.
#include "../BF2/IO/File/FileManager.h"
#include "../BF2/IO/Stream/MemStream.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
namespace io = dice::hfe::io;

struct Fixtures : io::FileManager
{
    io::IStream* open(const std::string& path, FileMode, FileAccess, unsigned int) override
    {
        std::ifstream input(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(input)), {});
        assert(!bytes.empty());
        auto* file = new io::MemStream;
        file->write(bytes.data(), unsigned(bytes.size()));
        file->seek(io::SEEKORIGIN_BEGIN, 0);
        return static_cast<io::IMemStream*>(file);
    }
};
