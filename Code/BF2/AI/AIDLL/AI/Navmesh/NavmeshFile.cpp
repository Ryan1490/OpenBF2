// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshFile.h"

#include <cstring>

namespace dice {
namespace hfe {
namespace ai {

namespace {

const unsigned int kMagic = 0x32464E42;         // "BNF2"

template <class T>
void put(std::vector<unsigned char>& out, const T& value)
{
    const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

class Reader
{
public:
    Reader(const unsigned char* data, std::size_t size) : m_data(data), m_left(size), m_good(true) {}

    template <class T>
    T take()
    {
        T value = T();
        if (const unsigned char* const bytes = take(sizeof(T)))
            std::memcpy(&value, bytes, sizeof(T));
        return value;
    }
    const unsigned char* take(std::size_t size)
    {
        if (!m_good || size > m_left)
        {
            m_good = false;
            return 0;
        }
        const unsigned char* const here = m_data;
        m_data += size;
        m_left -= size;
        return here;
    }
    bool good() const { return m_good; }

private:
    const unsigned char* m_data;
    std::size_t m_left;
    bool m_good;
};

} // namespace

unsigned long long navmeshHash(const void* data, std::size_t size, unsigned long long seed)
{
    const unsigned long long prime = 0x9E3779B97F4A7C15ull;
    const unsigned char* at = static_cast<const unsigned char*>(data);
    unsigned long long hash = seed ^ (size * prime);
    for (; size >= 8; size -= 8, at += 8)
    {
        unsigned long long word;
        std::memcpy(&word, at, 8);
        hash = (hash ^ word) * prime;
        hash ^= hash >> 32;
    }
    unsigned long long last = 0;
    std::memcpy(&last, at, size);
    hash = (hash ^ last) * prime;
    return hash ^ (hash >> 29);
}

void writeNavmesh(unsigned long long key, const std::vector<NavmeshPiece>& pieces, std::vector<unsigned char>& out)
{
    out.clear();
    std::size_t size = 64;
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        size += 64 + pieces[i].frame.size() + pieces[i].tiles.size() * sizeof(unsigned int);
        for (std::size_t j = 0; j < pieces[i].tiles.size(); ++j)
            size += pieces[i].tiles[j].size();
    }
    out.reserve(size);                              // tens of megabytes: growing into them would take three times as much
    put(out, kMagic);
    put(out, kNavmeshVersion);
    put(out, key);
    put(out, static_cast<unsigned int>(pieces.size()));
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        const NavmeshPiece& piece = pieces[i];
        put(out, piece.body);
        put(out, static_cast<unsigned int>(piece.frame.size()));
        out.insert(out.end(), piece.frame.begin(), piece.frame.end());
        put(out, piece.grid.originX);
        put(out, piece.grid.originZ);
        put(out, piece.grid.size);
        put(out, piece.grid.across);
        put(out, piece.grid.along);
        for (std::size_t j = 0; j < piece.tiles.size(); ++j)
        {
            put(out, static_cast<unsigned int>(piece.tiles[j].size()));
            out.insert(out.end(), piece.tiles[j].begin(), piece.tiles[j].end());
        }
    }
    put(out, navmeshHash(&out[0], out.size(), key));
}

bool readNavmesh(unsigned long long key, const std::vector<unsigned char>& file, std::vector<NavmeshPiece>& pieces)
{
    pieces.clear();
    unsigned long long hash;
    if (file.size() < sizeof(hash) + 20)
        return false;
    std::memcpy(&hash, &file[file.size() - sizeof(hash)], sizeof(hash));
    Reader in(&file[0], file.size() - sizeof(hash));
    if (in.take<unsigned int>() != kMagic || in.take<unsigned int>() != kNavmeshVersion || in.take<unsigned long long>() != key
        || navmeshHash(&file[0], file.size() - sizeof(hash), key) != hash)
        return false;
    const unsigned int count = in.take<unsigned int>();
    for (unsigned int i = 0; i < count && in.good(); ++i)
    {
        pieces.push_back(NavmeshPiece());
        NavmeshPiece& piece = pieces.back();
        piece.body = in.take<unsigned int>();
        const unsigned int letters = in.take<unsigned int>();
        if (const unsigned char* const name = in.take(letters))
            piece.frame.assign(name, name + letters);
        piece.grid.originX = in.take<float>();
        piece.grid.originZ = in.take<float>();
        piece.grid.size = in.take<float>();
        piece.grid.across = in.take<int>();
        piece.grid.along = in.take<int>();
        if (!in.good() || piece.body >= kNavmeshBodies || piece.grid.across < 0 || piece.grid.along < 0
            || piece.grid.across > 4096 || piece.grid.along > 4096)
            return false;
        piece.tiles.resize(piece.grid.count());
        for (std::size_t j = 0; j < piece.tiles.size() && in.good(); ++j)
        {
            const unsigned int size = in.take<unsigned int>();
            if (const unsigned char* const bytes = in.take(size))
                piece.tiles[j].assign(bytes, bytes + size);
        }
    }
    return in.good();
}

} // namespace ai
} // namespace hfe
} // namespace dice
