// [CHOSEN, not recovered] Which of the words that there are was probably meant, for what OpenBF2 tells about a line of a mod (docs/mod-functions.md).
#ifndef CORE_NEARWORD_H
#define CORE_NEARWORD_H

#include <algorithm>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

inline std::string lowerWord(std::string word)
{
    for (char& one : word)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    return word;
}

// The letters to put in, to take out or to change; two beside each other the wrong way round are one. Capitals count for nothing.
inline int lettersApart(const std::string& one, const std::string& other)
{
    const std::string a = lowerWord(one), b = lowerWord(other);
    std::vector<std::vector<int> > way(a.size() + 1, std::vector<int>(b.size() + 1));
    for (std::size_t i = 0; i <= a.size(); ++i)
        for (std::size_t k = 0; k <= b.size(); ++k)
        {
            if (!i || !k)
            {
                way[i][k] = static_cast<int>(i + k);
                continue;
            }
            way[i][k] = (std::min)((std::min)(way[i - 1][k], way[i][k - 1]) + 1, way[i - 1][k - 1] + (a[i - 1] != b[k - 1] ? 1 : 0));
            if (i > 1 && k > 1 && a[i - 1] == b[k - 2] && a[i - 2] == b[k - 1])
                way[i][k] = (std::min)(way[i][k], way[i - 2][k - 2] + 1);
        }
    return way[a.size()][b.size()];
}

// The nearest one of `all`, no more than `most` letters away; empty: none is.
inline std::string nearWord(const std::string& word, const std::vector<std::string>& all, int most)
{
    std::string best;
    for (const std::string& one : all)
    {
        const int away = lettersApart(word, one);
        if (away <= most)
        {
            most = away - 1;
            best = one;
        }
    }
    return best;
}

} // namespace hfe
} // namespace dice

#endif // CORE_NEARWORD_H
