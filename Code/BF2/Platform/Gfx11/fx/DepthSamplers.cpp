// [CHOSEN, not recovered] DX11 renderer: hardware shadow maps. See DepthSamplers.h.
#include "DepthSamplers.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

namespace bf2gfx11 {
namespace {

using bf2fx::src::Base;
using bf2fx::src::Effect;
using bf2fx::src::Function;
using bf2fx::src::Param;
using bf2fx::src::Variable;

using Names = std::set<std::string>;

// The z of the coordinate against the stored depth, 1 where it is not behind. A coordinate without a z is completed
// with 0, as Direct3D 9 completes a texture coordinate.
const char kReads[] =
    "float4 bf2_dref(Texture2D t, SamplerComparisonState s, float3 c)\n"
    "{ return (float4)t.SampleCmpLevelZero(s, c.xy, saturate(c.z)); }\n"
    "float4 bf2_dtex2D(Texture2D t, SamplerComparisonState s, float2 c) { return bf2_dref(t, s, float3(c, 0)); }\n"
    "float4 bf2_dtex2D(Texture2D t, SamplerComparisonState s, float3 c) { return bf2_dref(t, s, c); }\n"
    "float4 bf2_dtex2Dproj(Texture2D t, SamplerComparisonState s, float4 c) { return bf2_dref(t, s, c.xyz / c.w); }\n"
    "float4 bf2_dtex2Dlod(Texture2D t, SamplerComparisonState s, float4 c) { return bf2_dref(t, s, c.xyz); }\n"
    "float4 bf2_dtex2Dbias(Texture2D t, SamplerComparisonState s, float4 c) { return bf2_dref(t, s, c.xyz); }\n";

const char kRead4[] = "float4 bf2_dtex2D(Texture2D t, SamplerComparisonState s, float4 c) { return bf2_dref(t, s, c.xyz); }\n";
const char kRead4Projected[] =
    "float4 bf2_dtex2D(Texture2D t, SamplerComparisonState s, float4 c) { return bf2_dref(t, s, c.xyz / c.w); }\n";

bool isRead(const std::string& name)
{
    return name == "tex2D" || name == "tex2Dproj" || name == "tex2Dlod" || name == "tex2Dbias";
}

bool isSampler(const bf2fx::src::TypeSpec& type) { return type.base == Base::Sampler || type.base == Base::Sampler2D; }

struct Token {
    size_t begin = 0, end = 0;
    bool ident = false;
    char punct = 0;
};

bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// The tokens of text[from, to) without comments and preprocessor lines.
std::vector<Token> tokens(const std::string& text, size_t from, size_t to)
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

class Rewriter {
public:
    Rewriter(const std::string& text, const Effect& effect, Names globals)
        : text_(text), effect_(effect), globals_(std::move(globals)) {}

    std::string error;

    // text[from, to) with every call that takes one of `depth` changed.
    std::string range(const std::string& text, size_t from, size_t to, const Names& depth)
    {
        const std::vector<Token> t = tokens(text, from, to);
        std::string out;
        size_t at = from;
        walk(text, t, 0, t.size(), depth, out, at);
        out.append(text, at, to - at);
        return out;
    }

    Names namesIn(const Function& f) const
    {
        Names out = globals_;
        for (const Param& p : f.params) out.erase(p.name);
        return out;
    }

    // The versions of functions asked for so far; making one can ask for more.
    struct Copy { const Function* function; uint32_t mask; };
    std::vector<Copy> copies;

    std::string copyText(const Copy& copy)
    {
        const Function& f = *copy.function;
        Names depth = namesIn(f);
        std::string out = "\n";
        out.append(text_, f.begin, f.nameBegin - f.begin);
        out += copyName(f.name, copy.mask);
        size_t at = f.nameBegin + f.name.size();
        for (size_t i = 0; i < f.params.size(); ++i) {
            if (!(copy.mask >> i & 1)) continue;
            const Param& p = f.params[i];
            out.append(text_, at, p.begin - at);
            out += "Texture2D bf2_t_" + p.name + ", SamplerComparisonState bf2_s_" + p.name;
            at = p.end;
            depth.insert(p.name);
        }
        out.append(text_, at, f.bodyBegin - at);
        return out + range(text_, f.bodyBegin, f.bodyEnd, depth) + "\n";
    }

private:
    const std::string& text_;
    const Effect& effect_;
    Names globals_;

    static std::string copyName(const std::string& name, uint32_t mask)
    {
        return "bf2_d" + std::to_string(mask) + "_" + name;
    }

    std::string callee(const std::string& name, uint32_t mask, size_t arguments)
    {
        if (isRead(name)) {
            if (mask != 1 || arguments != 2) error = name + " with " + std::to_string(arguments) + " arguments";
            return "bf2_d" + name;
        }
        bool found = false;
        for (const Function& f : effect_.functions) {
            if (!f.hasBody || f.name != name || f.params.size() < arguments) continue;
            bool fits = true;
            for (size_t i = 0; i < f.params.size(); ++i)
                if (mask >> i & 1) fits = fits && isSampler(f.params[i].type) && !f.params[i].arraySize;
            if (!fits) continue;
            found = true;
            const bool known = std::any_of(copies.begin(), copies.end(), [&](const Copy& c) {
                return c.function == &f && c.mask == mask;
            });
            if (!known) copies.push_back({ &f, mask });
        }
        if (!found) error = "a depth texture is handed to " + name;
        return copyName(name, mask);
    }

    void walk(const std::string& text, const std::vector<Token>& t, size_t i, size_t n, const Names& depth,
              std::string& out, size_t& at)
    {
        for (; i < n && error.empty(); ++i) {
            if (!t[i].ident) continue;
            const std::string name = text.substr(t[i].begin, t[i].end - t[i].begin);
            if (i + 1 >= n || t[i + 1].punct != '(') {
                if (depth.count(name) && !(i && t[i - 1].punct == '.')) error = name + " is used outside a call";
                continue;
            }
            // the arguments, as ranges of tokens
            std::vector<std::pair<size_t, size_t>> arguments;
            size_t close = n, first = i + 2;
            int level = 0;
            for (size_t k = i + 1; k < n; ++k) {
                const char c = t[k].punct;
                if (c == '(' || c == '[' || c == '{') ++level;
                if (c == ')' || c == ']' || c == '}') --level;
                if ((c == ',' && level == 1) || !level) {
                    if (k > first) arguments.emplace_back(first, k);
                    first = k + 1;
                }
                if (!level) { close = k; break; }
            }
            if (close == n) { error = "unbalanced call of " + name; return; }
            uint32_t mask = 0;
            for (size_t a = 0; a < arguments.size() && a < 32; ++a) {
                const Token& only = t[arguments[a].first];
                if (arguments[a].second - arguments[a].first == 1 && only.ident &&
                    depth.count(text.substr(only.begin, only.end - only.begin))) mask |= 1u << a;
            }
            if (!mask) continue; // its arguments are looked at as the walk goes on
            out.append(text, at, t[i].begin - at);
            out += callee(name, mask, arguments.size()) + "(";
            for (size_t a = 0; a < arguments.size(); ++a) {
                const size_t from = arguments[a].first, to = arguments[a].second;
                if (a) out += ", ";
                if (a < 32 && (mask >> a & 1)) {
                    const std::string sampler = text.substr(t[from].begin, t[from].end - t[from].begin);
                    out += "bf2_t_" + sampler + ", bf2_s_" + sampler;
                    continue;
                }
                size_t from2 = t[from].begin;
                walk(text, t, from, to, depth, out, from2);
                out.append(text, from2, t[to - 1].end - from2);
            }
            out += ")";
            at = t[close].end;
            i = close;
        }
    }
};

struct Edit {
    size_t begin, end;
    std::string text;
};

} // namespace

bool compareDepth(const std::string& text, const Effect& effect, const std::vector<StageSampler>& depth,
                  bool projected, std::string& outText, std::string& wrapper, std::string& error)
{
    std::vector<Edit> edits;
    Names globals;
    for (const StageSampler& s : depth) {
        const Variable* found = nullptr;
        for (const Variable& v : effect.globals) if (v.name == s.name) found = &v;
        if (!found || !isSampler(found->type) || found->arraySize || found->unsizedArray) {
            error = "no plain sampler " + s.name;
            return false;
        }
        for (const Variable& v : effect.globals) {
            if (&v != found && v.begin == found->begin) {
                error = s.name + " shares its declaration";
                return false;
            }
        }
        edits.push_back({ found->begin, found->end,
                          "Texture2D bf2_t_" + s.name + "; SamplerComparisonState bf2_s_" + s.name +
                              " : register(s" + std::to_string(s.stage) + ");" });
        globals.insert(s.name);
    }
    Rewriter rewriter(text, effect, globals);
    for (const Function& f : effect.functions) {
        if (!f.hasBody) continue;
        std::string body = rewriter.range(text, f.bodyBegin, f.bodyEnd, rewriter.namesIn(f));
        if (text.compare(f.bodyBegin, f.bodyEnd - f.bodyBegin, body) != 0)
            edits.push_back({ f.bodyBegin, f.bodyEnd, std::move(body) });
    }
    wrapper = rewriter.range(wrapper, 0, wrapper.size(), globals);
    for (size_t i = 0; i < rewriter.copies.size() && rewriter.error.empty(); ++i) {
        const Rewriter::Copy copy = rewriter.copies[i];
        std::string made = rewriter.copyText(copy);
        edits.push_back({ copy.function->end, copy.function->end, std::move(made) });
    }
    if (!rewriter.error.empty()) {
        error = rewriter.error;
        return false;
    }
    std::stable_sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin < b.begin; });
    outText = std::string(kReads) + (projected ? kRead4Projected : kRead4);
    size_t at = 0;
    for (const Edit& e : edits) {
        outText.append(text, at, e.begin - at);
        outText += e.text;
        at = e.end;
    }
    outText.append(text, at, text.size() - at);
    return true;
}

} // namespace bf2gfx11
