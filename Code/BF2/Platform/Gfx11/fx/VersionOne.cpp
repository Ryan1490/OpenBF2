// [CHOSEN, not recovered] DX11 renderer: the constants of pixel shaders 1.1 to 1.4. See VersionOne.h.
#include "VersionOne.h"
#include "ShaderTokens.h"
#include <set>

namespace bf2gfx11 {

std::string limitConstants(const std::string& text, const bf2fx::src::Effect& effect)
{
    using bf2fx::src::Base;
    std::set<std::string> constants;
    for (const bf2fx::src::Variable& v : effect.globals) {
        const bool real = v.type.base == Base::Half || v.type.base == Base::Float || v.type.base == Base::Double;
        if (real && !v.arraySize && !v.unsizedArray && !v.has("static") && !v.has("const")) constants.insert(v.name);
    }
    const std::vector<Token> t = tokens(text, 0, text.size());
    const auto word = [&](size_t i) { return text.substr(t[i].begin, t[i].end - t[i].begin); };
    std::string out;
    size_t at = 0, head = 0;                    // copied up to here; first token of the declaration that a block belongs to
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i].punct == ';') { head = i + 1; continue; }
        if (t[i].punct != '{') continue;
        size_t close = i;
        for (int level = 0; close < t.size(); ++close) {
            if (t[close].punct == '{') ++level;
            if (t[close].punct == '}' && !--level) break;
        }
        const auto assigned = [&](size_t k) {   // X = 1, X.xy *= 2, X[1] += 3, X++: the effects of xpack move their time on
            size_t n = k + 1;
            if (n < close && t[n].punct == '.') n += 2;
            if (n < close && t[n].punct == '[') {
                while (n < close && t[n].punct != ']') ++n;
                ++n;
            }
            if (n + 1 >= close) return false;
            const char a = t[n].punct, b = t[n].end == t[n + 1].begin ? t[n + 1].punct : 0;
            if (a == '=') return b != '=';
            return (a == '+' || a == '-' || a == '*' || a == '/') && (b == '=' || ((a == '+' || a == '-') && b == a));
        };
        std::set<std::string> own;              // a word after a word is a declaration: a type and its name
        for (size_t k = head + 1; k < close; ++k) {
            if (!t[k].ident) continue;
            const std::string before = t[k - 1].ident ? word(k - 1) : std::string("return");
            if ((before != "return" && before != "else") || (t[k - 1].punct != '.' && assigned(k))) own.insert(word(k));
        }
        for (size_t k = i + 1; k < close; ++k) {
            if (!t[k].ident || t[k - 1].punct == '.' || (k + 1 < close && t[k + 1].punct == '(')) continue;
            const std::string name = word(k);
            if (!constants.count(name) || own.count(name)) continue;
            out.append(text, at, t[k].begin - at);
            out += "clamp(" + name + ", -1, 1)";
            at = t[k].end;
        }
        i = close;
        head = close + 1;
    }
    out.append(text, at, text.size() - at);
    return out;
}

} // namespace bf2gfx11
