// [CHOSEN, not recovered] docs/retail-fixes.md, "A name from elsewhere is no command".
#ifndef BF2_CORE_SCRIPTTEXT_H
#define BF2_CORE_SCRIPTTEXT_H

#include <cstddef>
#include <string>

namespace dice {
namespace hfe {

// What a script may hold between two quotes: one word of one line. The console reads 1022 letters of a line, and leaves the rest of the
// file when there are more.
inline std::string scriptText(const std::string& text, std::size_t longest = 255)
{
    std::string out(text, 0, longest);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const unsigned char c = static_cast<unsigned char>(out[i]);
        if (c == '"')
            out[i] = '\'';
        else if (c < 0x20 || c == 0x7f)
            out[i] = ' ';
    }
    return out;
}

// Letters and digits, at least one: what a script may hold without quotes.
inline bool isPlainWord(const std::string& text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
            return false;
    }
    return !text.empty();
}

} // namespace hfe
} // namespace dice

#endif // BF2_CORE_SCRIPTTEXT_H
