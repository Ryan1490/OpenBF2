// [CHOSEN, not recovered] The characters of one row of a list box. Retail fix "List box rows are cut at 250
// entries, and colour codes write past the row buffer" (docs/retail-fixes.md). From AndreasLauvhjell/OpenBF2CE
// 58494422d (GPL-3.0).
#ifndef MENU_LISTBOXCHARACTERBUFFER_H
#define MENU_LISTBOXCHARACTERBUFFER_H

#include <cstddef>
#include <vector>

namespace dice {
namespace meme {

/// Keeps the first 256 entries on the stack, as retail does with all of them, and further ones on the heap.
class ListBoxCharacterBuffer
{
public:
    /// The entry at `index`, which must not be negative. Write it before it is read, as with an array.
    int& operator[](int index)
    {
        if (index < kOnStack)
            return m_first[index];
        const std::size_t further = static_cast<std::size_t>(index - kOnStack);
        if (further >= m_further.size())
            m_further.resize(further + kGrowth, 0);
        return m_further[further];
    }

private:
    static const int kOnStack = 256;
    static const std::size_t kGrowth = 64;
    int m_first[kOnStack];
    std::vector<int> m_further;
};

} // namespace meme
} // namespace dice

#endif // MENU_LISTBOXCHARACTERBUFFER_H
