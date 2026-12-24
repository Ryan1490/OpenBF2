// [CHOSEN, not recovered] DX11 renderer: the words of an effect's shader text, for the parts of the layer that rewrite it.
#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace bf2gfx11 {

struct Token {
    size_t begin = 0, end = 0;
    bool ident = false;
    char punct = 0;
};

inline bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// The tokens of text[from, to) without comments and preprocessor lines.
inline std::vector<Token> tokens(const std::string& text, size_t from, size_t to)
{
    std::vector<Token> out;
    bool lineStart = true;
    for (size_t i = from; i < to;) {
        const char c = text[i];
        if (c == '\n') { lineStart = true; ++i; continue; }
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        if (c == '/' && i + 1 < to && text[i + 1] == '/') {
            while (i < to && text[i] != '\n') ++i;
            continue;
        }
        if (c == '/' && i + 1 < to && text[i + 1] == '*') {
            const size_t close = text.find("*/", i + 2);
            i = close == std::string::npos ? to : close + 2;
            continue;
        }
        if (c == '#' && lineStart) {
            while (i < to && text[i] != '\n') ++i;
            continue;
        }
        lineStart = false;
        Token t;
        t.begin = i;
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            while (i < to && identChar(text[i])) ++i;
            t.ident = true;
        } else if (std::isdigit(static_cast<unsigned char>(c)) ||
                   (c == '.' && i + 1 < to && std::isdigit(static_cast<unsigned char>(text[i + 1])))) {
            while (i < to && (identChar(text[i]) || text[i] == '.')) ++i;
        } else if (c == '"') {
            for (++i; i < to && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            i = std::min(to, i + 1);
        } else {
            t.punct = c;
            ++i;
        }
        t.end = i;
        out.push_back(t);
    }
    return out;
}

} // namespace bf2gfx11
