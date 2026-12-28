// [CHOSEN, not recovered] Retail fix "A client reads the list of maps within its block" (docs/retail-fixes.md).
// What a block of a server holds, one after the other and never past its end. Numbers have the order of the host, as they were written.
#ifndef GAME_BLOCKREADER_H
#define GAME_BLOCKREADER_H

#include <cstring>
#include <string>

namespace dice {
namespace hfe {

class BlockReader
{
public:
    BlockReader(const unsigned char* data, unsigned int size) : m_at(data), m_left(data ? size : 0u) {}

    // False when the block has no more of it; the value stays as it was then.
    bool read(unsigned short& value)
    {
        if (m_left < sizeof(value))
            return false;
        std::memcpy(&value, m_at, sizeof(value));
        pass(sizeof(value));
        return true;
    }

    // The length in 16 bits, then so many bytes.
    bool read(std::string& text)
    {
        unsigned short length = 0;
        if (!read(length) || m_left < length)
            return false;
        text.assign(reinterpret_cast<const char*>(m_at), length);
        pass(length);
        return true;
    }

private:
    void pass(unsigned int bytes)
    {
        m_at += bytes;
        m_left -= bytes;
    }

    const unsigned char* m_at;
    unsigned int         m_left;
};

} // namespace hfe
} // namespace dice

#endif // GAME_BLOCKREADER_H
