// [CHOSEN, not recovered] docs/orders.md. The words of the pages that have parts: "#" or "#1", "#2" in a text. Part of ModernMenuUi.cpp's side.
#ifndef MENU_MODERN_WORDS_H
#define MENU_MODERN_WORDS_H

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

typedef std::function<std::string(const std::string&)> Texts;

inline std::vector<std::string> cut(const std::string& text, char at)
{
    std::vector<std::string> parts(1);
    for (const char one : text)
        if (one == at)
            parts.push_back(std::string());
        else
            parts.back() += one;
    return parts;
}

inline std::string filled(std::string text, const std::string& where, const std::string& with)
{
    const std::size_t at = text.find(where);
    return at == std::string::npos ? text : text.replace(at, where.size(), with);
}

// The text of a key; without one, which is what gives the key back, that which ends in ".other" instead of its last word.
inline std::string textOr(const Texts& text, const std::string& key)
{
    const std::string own = text(key);
    return own.empty() || own == key ? text(key.substr(0, key.rfind('.') + 1) + "other") : own;
}

// "@post.our.guns" is a text of the page, "@told.near|Reactors" one with a word in it, anything else is what it says.
inline std::string part(const Texts& text, const std::string& word)
{
    if (word.empty() || word[0] != '@')
        return word;
    const std::size_t with = word.find('|');
    return with == std::string::npos ? text(word.substr(1)) : filled(text(word.substr(1, with - 1)), "#", word.substr(with + 1));
}

// Where somebody has been sent, in a line that has no room for more: likewise, and a place that is none of the flags is short, for the map shows where it is.
inline std::string placeSaid(const Texts& text, const std::string& place)
{
    const bool bare = !place.empty() && place.find_first_not_of("-0123456789/") == std::string::npos;          // "52/184"
    return bare || place.compare(0, 11, "@told.near|") == 0 ? text("told.point") : part(text, place);
}

// In capitals, with the letters that have accents: Latin, Greek and Cyrillic in UTF-8. RmlUi changes those of ASCII alone.
inline std::string capitals(const std::string& text)
{
    std::string all;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char one = static_cast<unsigned char>(text[i]);
        if (one < 0x80)
        {
            all += static_cast<char>(one >= 'a' && one <= 'z' ? one - 32 : one);
            continue;
        }
        if (one < 0xC2 || one > 0xDF || i + 1 >= text.size())
        {
            all += text[i];
            continue;
        }
        unsigned int code = (one & 0x1Fu) << 6 | (static_cast<unsigned char>(text[++i]) & 0x3Fu);
        if (code >= 0xE0 && code <= 0xFE && code != 0xF7)
            code -= 0x20;
        else if (code == 0xFF)
            code = 0x178;
        else if ((code >= 0x100 && code <= 0x137) || (code >= 0x14A && code <= 0x177))
            code &= ~1u;
        else if ((code >= 0x139 && code <= 0x148) || (code >= 0x179 && code <= 0x17E))
            code -= code & 1u ? 0u : 1u;
        else if (code >= 0x3B1 && code <= 0x3C9 && code != 0x3C2)
            code -= 0x20;
        else if (code >= 0x430 && code <= 0x44F)
            code -= 0x20;
        else if (code >= 0x450 && code <= 0x45F)
            code -= 0x50;
        all += static_cast<char>(0xC0 | code >> 6);
        all += static_cast<char>(0x80 | (code & 0x3F));
    }
    return all;
}

// FieldMessage: "\x1fkey\x1fpart\x1fpart".
inline std::string spoken(const Texts& text, const std::string& words)
{
    if (words.empty() || words[0] != '\x1f')
        return words;
    const std::vector<std::string> parts = cut(words.substr(1), '\x1f');
    std::string all = textOr(text, parts[0]);
    for (std::size_t i = 1; i < parts.size(); ++i)
        all = filled(all, "#" + std::to_string(i), part(text, parts[i]));
    return all;
}

} // namespace modernmenu

#endif // MENU_MODERN_WORDS_H
