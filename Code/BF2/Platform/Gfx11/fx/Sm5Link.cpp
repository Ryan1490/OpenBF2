// [CHOSEN, not recovered] DX11 renderer: stage linking. See Sm5Link.h.
#include "Sm5Link.h"
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cctype>
#include <cstring>

namespace bf2gfx11 {
namespace {

using bf2fx::src::Base;
using bf2fx::src::Effect;
using bf2fx::src::Function;
using bf2fx::src::Param;
using bf2fx::src::StructDef;
using bf2fx::src::TypeSpec;

void splitSemantic(const std::string& text, std::string& name, uint32_t& index)
{
    size_t end = text.size();
    while (end && std::isdigit(static_cast<unsigned char>(text[end - 1]))) --end;
    index = end < text.size() ? static_cast<uint32_t>(std::stoul(text.substr(end))) : 0;
    name = text.substr(0, end);
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (name == "SV_POSITION" || name == "POSITIONT" || name == "VPOS") name = "POSITION";
    if (name == "SV_TARGET") name = "COLOR";
}

// The expression that fills a pixel shader input of `components` components from the varyings.
std::string read(const std::vector<Varying>& varyings, const std::string& semantic, uint32_t components)
{
    std::string name;
    uint32_t index;
    splitSemantic(semantic, name, index);
    for (size_t i = 0; i < varyings.size(); ++i) {
        const Varying& v = varyings[i];
        if (v.semantic != name || v.index != index) continue;
        std::string value = "bf2_v" + std::to_string(i);
        if (v.alone) value += "[0]";
        if (v.semantic == "COLOR") value = "saturate(" + value + ")"; // vs_1_1/2_0 colour outputs are clamped
        if (components <= v.components) {
            if (components == v.components) return value;
            return value + std::string(".") + std::string("xyzw", components);
        }
        // Direct3D 9 completes a short value with 0, and w with 1.
        std::string out = "float" + std::to_string(components) + "(" + value;
        for (uint32_t c = v.components; c < components; ++c) out += c == 3 ? ", 1" : ", 0";
        return out + ")";
    }
    return "(float" + std::to_string(components) + ")0";
}

// The value of an array size written with literals and operators (the effects write MAX_INTERPS as sums of macros).
bool constantInt(const bf2fx::src::Expr& e, long long& out)
{
    using bf2fx::src::Expr;
    switch (e.kind) {
    case Expr::Number: out = static_cast<long long>(e.number); return true;
    case Expr::Bool: out = e.number != 0 ? 1 : 0; return true;
    case Expr::Unary: {
        long long a;
        if (e.args.size() != 1 || !constantInt(*e.args[0], a)) return false;
        if (e.text == "-") out = -a; else if (e.text == "+") out = a; else if (e.text == "!") out = !a;
        else if (e.text == "~") out = ~a; else return false;
        return true;
    }
    case Expr::Ternary: {
        long long c, a, b;
        if (e.args.size() != 3 || !constantInt(*e.args[0], c) || !constantInt(*e.args[1], a) ||
            !constantInt(*e.args[2], b)) return false;
        out = c ? a : b;
        return true;
    }
    case Expr::Binary: {
        long long a, b;
        if (e.args.size() != 2 || !constantInt(*e.args[0], a) || !constantInt(*e.args[1], b)) return false;
        const std::string& o = e.text;
        if (o == "+") out = a + b; else if (o == "-") out = a - b; else if (o == "*") out = a * b;
        else if (o == "/" && b) out = a / b; else if (o == "%" && b) out = a % b;
        else if (o == "&&") out = a && b; else if (o == "||") out = a || b;
        else if (o == "&") out = a & b; else if (o == "|") out = a | b; else if (o == "^") out = a ^ b;
        else if (o == "<<") out = a << b; else if (o == ">>") out = a >> b;
        else if (o == "==") out = a == b; else if (o == "!=") out = a != b;
        else if (o == "<") out = a < b; else if (o == ">") out = a > b;
        else if (o == "<=") out = a <= b; else if (o == ">=") out = a >= b;
        else return false;
        return true;
    }
    default: return false;
    }
}

bool fill(const Effect& effect, const TypeSpec& type, const std::string& semantic, const std::string& target,
          const std::vector<Varying>& varyings, std::string& body, std::string& error, int depth)
{
    if (type.base == Base::Struct) {
        const StructDef* def = effect.findStruct(type.structName);
        if (!def || depth > 4) {
            error = "link: unknown input struct " + type.structName;
            return false;
        }
        for (const auto& m : def->members) {
            if (m.arraySize) {
                // element k takes the semantic index + k
                long long count = 0;
                if (!constantInt(*m.arraySize, count) || count < 0 || count > 64 || m.type.base == Base::Struct) {
                    error = "link: array input " + target + "." + m.name;
                    return false;
                }
                std::string name;
                uint32_t index;
                splitSemantic(m.semantic, name, index);
                for (int k = 0; k < static_cast<int>(count); ++k) {
                    if (!fill(effect, m.type, name + std::to_string(index + k),
                              target + "." + m.name + "[" + std::to_string(k) + "]", varyings, body, error, depth + 1))
                        return false;
                }
                continue;
            }
            if (!fill(effect, m.type, m.semantic, target + "." + m.name, varyings, body, error, depth + 1))
                return false;
        }
        return true;
    }
    if (!type.numeric() || type.matrix) {
        error = "link: unsupported input " + target;
        return false;
    }
    if (!semantic.empty()) body += "    " + target + " = " + read(varyings, semantic, type.cols) + ";\n";
    return true;
}

std::string typeText(const TypeSpec& type)
{
    if (type.base == Base::Struct) return type.structName;
    const char* base = type.base == Base::Int ? "int" : type.base == Base::Bool ? "bool" : "float";
    return type.cols > 1 || type.vector ? base + std::to_string(type.cols) : std::string(base);
}

} // namespace

bool vertexOutputs(const bf2fx::Bytes& code, std::vector<Varying>& out, std::string& error)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(code.data(), code.size(), IID_ID3D11ShaderReflection,
                          reinterpret_cast<void**>(reflection.GetAddressOf()))) ||
        FAILED(reflection->GetDesc(&desc))) {
        error = "link: vertex shader reflection failed";
        return false;
    }
    out.clear();
    for (UINT i = 0; i < desc.OutputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC p;
        if (FAILED(reflection->GetOutputParameterDesc(i, &p))) {
            error = "link: vertex shader signature";
            return false;
        }
        Varying v;
        splitSemantic(p.SemanticName + std::to_string(p.SemanticIndex), v.semantic, v.index);
        v.reg = p.Register;
        while (v.firstComponent < 3 && !(p.Mask & (1u << v.firstComponent))) ++v.firstComponent;
        v.components = 0;
        for (int c = 0; c < 4; ++c) v.components += (p.Mask >> c) & 1;
        out.push_back(v);
    }
    std::sort(out.begin(), out.end(), [](const Varying& a, const Varying& b) {
        return a.reg != b.reg ? a.reg < b.reg : a.firstComponent < b.firstComponent;
    });
    for (Varying& v : out) {
        v.alone = v.components < 4 && v.semantic != "POSITION" &&
                  std::count_if(out.begin(), out.end(), [&](const Varying& o) { return o.reg == v.reg; }) == 1;
    }
    return true;
}

std::string linkParameters(const std::vector<Varying>& varyings)
{
    std::string out;
    for (size_t i = 0; i < varyings.size(); ++i) {
        const Varying& v = varyings[i];
        if (i) out += ", ";
        out += "float" + std::to_string(v.components) + " bf2_v" + std::to_string(i);
        if (v.alone) out += "[1]"; // an array is not packed together with its neighbours
        out += " : ";
        out += v.semantic == "POSITION" ? std::string("SV_Position") : v.semantic + std::to_string(v.index);
    }
    return out;
}

bool linkWrapper(const Effect& effect, const bf2fx::ShaderJob& job, const std::vector<Varying>& varyings,
                 std::string& wrapper, std::string& error)
{
    const Function* function = effect.findFunction(job.function);
    if (!function) {
        error = "link: unknown function " + job.function;
        return false;
    }
    std::string body, call;
    int n = 0;
    for (const Param& p : function->params) {
        if (p.uniform()) continue; // job.entry supplies these itself
        if (p.output() || p.arraySize) {
            error = "link: out or array parameter " + p.name;
            return false;
        }
        const std::string name = "bf2_a" + std::to_string(n++);
        body += "    " + typeText(p.type) + " " + name + " = (" + typeText(p.type) + ")0;\n";
        if (!fill(effect, p.type, p.semantic, name, varyings, body, error, 0)) return false;
        if (!call.empty()) call += ", ";
        call += name;
    }
    const TypeSpec& returns = function->returns;
    wrapper = "\n" + typeText(returns) + " bf2_link(" + linkParameters(varyings) + ")";
    if (returns.base != Base::Struct) wrapper += " : " + (function->semantic.empty() ? "COLOR" : function->semantic);
    wrapper += "\n{\n" + body + "    return " + job.entry + "(" + call + ");\n}\n";
    return true;
}

bool colorOutput(const Effect& effect, const bf2fx::ShaderJob& job, std::string& returns, std::string& member)
{
    const Function* function = effect.findFunction(job.function);
    if (!function) return false;
    returns = typeText(function->returns);
    member.clear();
    if (function->returns.base != Base::Struct) return true;
    const StructDef* def = effect.findStruct(function->returns.structName);
    for (const auto& m : def ? def->members : std::vector<bf2fx::src::StructMember>()) {
        std::string name;
        uint32_t index;
        splitSemantic(m.semantic, name, index);
        if (name == "COLOR" && !index) member = m.name;
    }
    return !member.empty();
}

bool writesDepth(const bf2fx::Bytes& pixel)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> r;
    D3D11_SHADER_DESC desc = {};
    if (FAILED(D3DReflect(pixel.data(), pixel.size(), IID_ID3D11ShaderReflection, reinterpret_cast<void**>(r.GetAddressOf()))) || FAILED(r->GetDesc(&desc)))
        return false;
    for (UINT i = 0; i < desc.OutputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC p = {};
        if (SUCCEEDED(r->GetOutputParameterDesc(i, &p)) && p.SystemValueType == D3D_NAME_DEPTH) return true;
    }
    return false;
}

std::string depthOutput(const Effect& effect, const bf2fx::ShaderJob& job)
{
    const Function* function = effect.findFunction(job.function);
    const StructDef* def = function && function->returns.base == Base::Struct ? effect.findStruct(function->returns.structName) : nullptr;
    for (const auto& m : def ? def->members : std::vector<bf2fx::src::StructMember>()) {
        std::string name;
        uint32_t index;
        splitSemantic(m.semantic, name, index);
        if (name == "DEPTH" || name == "SV_DEPTH") return m.name;
    }
    return std::string();
}

std::string postWrapper(const PostProcess& post, const std::vector<Varying>& varyings, const std::string& entry,
                        const std::string& returns, const std::string& colorMember, const std::string& depthMember)
{
    std::string args, fogInput, depth;
    for (size_t i = 0; i < varyings.size(); ++i) {
        const Varying& v = varyings[i];
        const std::string name = "bf2_v" + std::to_string(i);
        args += (i ? ", " : "") + name;
        if (v.semantic == "FOG") fogInput = name + (v.alone ? "[0]" : "") + ".x"; // scalar, never float1
        if (v.semantic == "POSITION") depth = name + ".w";
    }
    const std::string color = colorMember.empty() ? "r" : "r." + colorMember;
    std::string out = "\ncbuffer BF2Draw : register(b1) { float4 bf2_fogColor; float bf2_alphaRef, bf2_fogStart, "
                      "bf2_fogEnd, bf2_fogDensity; };\n";
    out += returns + " bf2_post(" + linkParameters(varyings) + ")" + (colorMember.empty() ? " : COLOR" : "") + "\n{\n";
    out += "    " + returns + " r = " + entry + "(" + args + ");\n";
    if (post.alphaFunc) {
        // D3D9 compares the alpha of the 8 bit output
        static const char* kTests[] = { "false", "a < bf2_alphaRef", "a == bf2_alphaRef", "a <= bf2_alphaRef",
                                        "a > bf2_alphaRef", "a != bf2_alphaRef", "a >= bf2_alphaRef", "true" };
        out += "    float a = floor(saturate(" + color + ".w) * 255.0f + 0.5f);\n";
        out += std::string("    if (!(") + kTests[(post.alphaFunc - 1) & 7] + ")) discard;\n";
    }
    if (post.fog) {
        std::string factor = "1.0f";
        if (post.fog == 1 && !fogInput.empty()) factor = "saturate(" + fogInput + ")";
        if (post.fog > 1 && !depth.empty()) {
            if (post.fog == 2) factor = "saturate((bf2_fogEnd - " + depth + ") / (bf2_fogEnd - bf2_fogStart))";
            if (post.fog == 3) factor = "saturate(exp(-" + depth + " * bf2_fogDensity))";
            if (post.fog == 4) factor = "saturate(exp(-pow(" + depth + " * bf2_fogDensity, 2)))";
        }
        out += "    " + color + ".xyz = lerp(bf2_fogColor.xyz, " + color + ".xyz, " + factor + ");\n";
    }
    if (post.turnDepth && !depthMember.empty()) out += "    r." + depthMember + " = 1.0f - r." + depthMember + ";\n";
    return out + "    return r;\n}\n";
}

bool usedConstantRows(const bf2fx::Bytes& code, std::vector<uint32_t>& rows, bool& dynamic, std::string& error)
{
    rows.clear();
    dynamic = false;
    Microsoft::WRL::ComPtr<ID3DBlob> text;
    if (FAILED(D3DDisassemble(code.data(), code.size(), 0, nullptr, text.GetAddressOf())) || !text) {
        error = "rows: disassembly failed";
        return false;
    }
    const char* p = static_cast<const char*>(text->GetBufferPointer());
    const char* const end = p + text->GetBufferSize();
    while (p < end && *p) {
        const char* line = p;
        while (p < end && *p && *p != '\n') ++p;
        const char* lineEnd = p;
        if (p < end && *p == '\n') ++p;
        while (line < lineEnd && (*line == ' ' || *line == '	')) ++line;
        if (lineEnd - line >= 4 && std::strncmp(line, "dcl_", 4) == 0) continue;   // dcl_constantbuffer cb0[12]: the size, not a read
        for (const char* q = line; q + 4 <= lineEnd; ++q) {
            if (std::strncmp(q, "cb0[", 4) != 0 || (q > line && (std::isalnum(static_cast<unsigned char>(q[-1])) || q[-1] == '_'))) continue;
            const char* d = q + 4;
            uint32_t row = 0;
            bool digits = false;
            while (d < lineEnd && *d >= '0' && *d <= '9') { row = row * 10 + static_cast<uint32_t>(*d - '0'); ++d; digits = true; }
            if (!digits || d >= lineEnd || *d != ']') { dynamic = true; continue; }
            if (row / 32 >= rows.size()) rows.resize(row / 32 + 1, 0);
            rows[row / 32] |= 1u << (row % 32);
        }
    }
    return true;
}

} // namespace bf2gfx11
