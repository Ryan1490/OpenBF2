// [CHOSEN, not recovered] DX11 renderer: what one shader reads of the text of its effect. See EffectText.h.
#include "EffectText.h"
#include "ShaderTokens.h"
#include <algorithm>
#include <set>

namespace bf2gfx11 {
namespace {

std::vector<std::string> wordsIn(const std::string& text)
{
    std::vector<std::string> out;
    for (const Token& t : tokens(text, 0, text.size()))
        if (t.ident) out.push_back(text.substr(t.begin, t.end - t.begin));
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// text[from, to) with one blank for each run of them and without #line. False at another directive.
bool plain(const std::string& text, size_t from, size_t to, std::string& out)
{
    bool lineStart = from == 0 || text[from - 1] == '\n', blank = false;
    for (size_t i = from; i < to;) {
        const char c = text[i];
        if (c == '\n' || c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            lineStart = lineStart || c == '\n';
            blank = true;
            ++i;
            continue;
        }
        if (c == '#' && lineStart) {
            if (text.compare(i, 5, "#line") != 0) return false;
            while (i < to && text[i] != '\n') ++i;
            continue;
        }
        lineStart = false;
        if (blank && !out.empty()) out += ' ';
        blank = false;
        if (c == '"') {
            const size_t start = i;
            for (++i; i < to && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            i = std::min(to, i + 1);
            out.append(text, start, i - start);
            continue;
        }
        out += c;
        ++i;
    }
    return true;
}

} // namespace

EffectText::EffectText(const std::string& text) : text_(text), whole_(true)
{
    bf2fx::src::Effect effect;
    bf2fx::src::Error error;
    if (!bf2fx::src::parse(text_, effect, error)) return;
    struct Part { size_t begin, end; std::vector<std::string> names; };
    std::vector<Part> parts;
    for (const bf2fx::src::Function& f : effect.functions)
        if (f.hasBody) parts.push_back({ f.begin, f.end, { f.name } });
    for (const bf2fx::src::Variable& v : effect.globals) {
        if (!parts.empty() && parts.back().begin == v.begin && parts.back().end == v.end) parts.back().names.push_back(v.name);  // float a, b;
        else parts.push_back({ v.begin, v.end, { v.name } });
    }
    std::stable_sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.begin < b.begin; });
    size_t at = 0;
    const auto rest = [&](size_t to) {
        Piece p;
        p.always = true;
        if (!plain(text_, at, to, p.text)) return false;
        if (p.text.empty()) return true;
        p.names = wordsIn(p.text);
        pieces_.push_back(std::move(p));
        return true;
    };
    for (const Part& part : parts) {
        if (part.begin < at || part.end > text_.size() || part.end <= part.begin) return;    // one inside the other: a struct with its variable
        Piece p;
        if (!rest(part.begin) || !plain(text_, part.begin, part.end, p.text)) return;
        p.names = wordsIn(p.text);
        p.always = std::binary_search(p.names.begin(), p.names.end(), std::string("register"));
        for (const std::string& name : part.names) owners_[name].push_back(pieces_.size());
        pieces_.push_back(std::move(p));
        at = part.end;
    }
    if (rest(text_.size())) whole_ = false;
}

bool EffectText::shader(const std::string& roots, std::string& out) const
{
    if (whole_) return false;
    std::vector<char> kept(pieces_.size(), 0);
    std::vector<size_t> work;
    const auto reach = [&](const std::vector<std::string>& names) {
        for (const std::string& name : names) {
            const auto owner = owners_.find(name);
            if (owner == owners_.end()) continue;
            for (const size_t i : owner->second)
                if (!kept[i]) {
                    kept[i] = 1;
                    work.push_back(i);
                }
        }
    };
    for (size_t i = 0; i < pieces_.size(); ++i)
        if (pieces_[i].always) {
            kept[i] = 1;
            work.push_back(i);
        }
    reach(wordsIn(roots));
    while (!work.empty()) {
        const size_t i = work.back();
        work.pop_back();
        reach(pieces_[i].names);
    }
    out.clear();
    for (size_t i = 0; i < pieces_.size(); ++i)
        if (kept[i]) {
            out += pieces_[i].text;
            out += '\n';
        }
    return true;
}

} // namespace bf2gfx11
