// [CHOSEN, not recovered] see ProfileTable.h
#include "ProfileTable.h"
#include <algorithm>
#include <cstring>

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {
struct Entry { std::uint64_t key; std::uint8_t ps; };
const Entry kTable[] =
{
#include "ProfileTable.inc"
    { 0xFFFFFFFFFFFFFFFFull, 0 }   // end marker, keeps the array non-empty; the key is never produced
};
const std::size_t kCount = sizeof(kTable) / sizeof(kTable[0]) - 1;
}

std::uint64_t profileKey(const char* name, const void* source, std::size_t length)
{
    std::uint64_t h = 1469598103934665603ull;
    for (const char* p = name; *p; ++p)
        h = (h ^ static_cast<unsigned char>(*p)) * 1099511628211ull;
    h = (h ^ static_cast<unsigned char>('|')) * 1099511628211ull;
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (std::size_t i = 0; i < length; ++i)
        h = (h ^ s[i]) * 1099511628211ull;
    return h == 0xFFFFFFFFFFFFFFFFull ? h - 1 : h;
}

bool profileTableLookup(std::uint64_t key, int& psIndex)
{
    const Entry* const end = kTable + kCount;
    const Entry* const it = std::lower_bound(kTable, end, key, [](const Entry& e, std::uint64_t k) { return e.key < k; });
    if (it == end || it->key != key)
        return false;
    psIndex = it->ps;
    return true;
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice
