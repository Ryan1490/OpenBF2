// [CHOSEN, not recovered] docs/navmesh.md. How the files of the navigation mesh are written and read.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHBYTES_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHBYTES_H

#include <cstring>
#include <string>
#include <vector>

#include "NavmeshFile.h"

namespace dice {
namespace hfe {
namespace ai {

template <class T>
void put(std::vector<unsigned char>& out, const T& value)
{
    const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

inline void put(std::vector<unsigned char>& out, const std::string& text)
{
    put(out, static_cast<unsigned int>(text.size()));
    out.insert(out.end(), text.begin(), text.end());
}

template <class T>
void putAll(std::vector<unsigned char>& out, const std::vector<T>& values)
{
    put(out, static_cast<unsigned int>(values.size()));
    const unsigned char* const bytes = values.empty() ? 0 : reinterpret_cast<const unsigned char*>(&values[0]);
    out.insert(out.end(), bytes, bytes + values.size() * sizeof(T));
}

// Never beyond the end of what it was given, whatever the file says.
class NavmeshReader
{
public:
    NavmeshReader(const unsigned char* data, std::size_t size) : m_data(data), m_left(size), m_good(true) {}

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
    template <class T>
    T take()
    {
        T value = T();
        if (const unsigned char* const bytes = take(sizeof(T)))
            std::memcpy(&value, bytes, sizeof(T));
        return value;
    }
    void text(std::string& out)
    {
        const unsigned int size = take<unsigned int>();
        if (const unsigned char* const bytes = take(static_cast<std::size_t>(size)))
            out.assign(bytes, bytes + size);
    }
    template <class T>
    void all(std::vector<T>& out)
    {
        const std::size_t count = take<unsigned int>();
        if (count > m_left / sizeof(T))
            m_good = false;
        const unsigned char* const bytes = m_good ? take(count * sizeof(T)) : 0;
        if (!bytes || !count)
            return;
        out.resize(count);
        std::memcpy(&out[0], bytes, count * sizeof(T));
    }
    bool good() const { return m_good; }
    std::size_t left() const { return m_left; }

private:
    const unsigned char* m_data;
    std::size_t m_left;
    bool m_good;
};

std::size_t sizeOf(const std::vector<NavmeshPiece>& pieces);
void putPieces(std::vector<unsigned char>& out, const std::vector<NavmeshPiece>& pieces);
bool takePieces(NavmeshReader& in, std::vector<NavmeshPiece>& pieces);

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
