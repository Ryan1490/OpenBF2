// [CHOSEN, not recovered] DX11 renderer: stage linking. See Sm5Link.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Sm5Link.h"
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <set>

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

namespace {

struct Operand { std::string name, components; };       // "cb0[23]" and "xyzw", without a sign

// Takes a line of a disassembly apart. Its operands end at a comma outside of brackets.
std::string instruction(std::string line, std::vector<Operand>& operands)
{
    operands.clear();
    const size_t precise = line.find(" [precise");
    if (precise != std::string::npos) line.erase(precise, line.find(']', precise) + 1 - precise);
    const size_t space = line.find(' ');
    int depth = 0;
    std::string word;
    for (size_t i = space; i < line.size() + 1 && space != std::string::npos; ++i) {
        const char c = i < line.size() ? line[i] : ',';
        if (c == ',' && !depth) {
            Operand o;
            const size_t bracket = word.rfind(']');
            const size_t dot = word.compare(0, 2, "l(") == 0 ? std::string::npos : word.find('.', bracket == std::string::npos ? 0 : bracket);
            o.name = word.substr(0, dot);
            if (dot != std::string::npos) o.components = word.substr(dot + 1);
            operands.push_back(o);
            word.clear();
            continue;
        }
        depth += (c == '(' || c == '[') - (c == ')' || c == ']');
        if (c != ' ' && !((c == '-' || c == '|') && !depth)) word += c;
    }
    return line.substr(0, space);
}

// The row of "cb0[23]"; -1 for anything else, or for a row that is only known at run time.
int constantRow(const Operand& o)
{
    if (o.name.compare(0, 4, "cb0[") != 0 || o.name.find_first_not_of("0123456789", 4) != o.name.size() - 1) return -1;
    return std::atoi(o.name.c_str() + 4);
}

} // namespace

DepthUse depthUse(const bf2fx::Bytes& vertex)
{
    DepthUse use;
    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    if (FAILED(D3DDisassemble(vertex.data(), vertex.size(), 0, nullptr, blob.GetAddressOf())) || !blob ||
        FAILED(D3DReflect(vertex.data(), vertex.size(), IID_ID3D11ShaderReflection, reinterpret_cast<void**>(reflection.GetAddressOf()))))
        return use;
    // The constants a projection may be among: matrices by their first row, and the rows of everything that could be one written otherwise.
    std::map<int, std::string> matrices;
    std::set<int> rows;
    ID3D11ShaderReflectionConstantBuffer* globals = reflection->GetConstantBufferByName("$Globals");
    D3D11_SHADER_BUFFER_DESC buffer = {};
    for (UINT i = 0; SUCCEEDED(globals->GetDesc(&buffer)) && i < buffer.Variables; ++i) {
        ID3D11ShaderReflectionVariable* variable = globals->GetVariableByIndex(i);
        D3D11_SHADER_VARIABLE_DESC v = {};
        D3D11_SHADER_TYPE_DESC t = {};
        if (FAILED(variable->GetDesc(&v)) || FAILED(variable->GetType()->GetDesc(&t))) continue;
        const int first = static_cast<int>(v.StartOffset / 16);
        if (t.Class == D3D_SVC_MATRIX_COLUMNS && t.Rows == 4 && t.Columns == 4 && !t.Elements) matrices[first] = v.Name;
        if (t.Class == D3D_SVC_MATRIX_COLUMNS || t.Class == D3D_SVC_MATRIX_ROWS || t.Class == D3D_SVC_STRUCT || (t.Class == D3D_SVC_VECTOR && t.Elements >= 4))
            for (int row = first; row < static_cast<int>((v.StartOffset + v.Size + 15) / 16); ++row) rows.insert(row);
    }

    const std::string text(static_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize());
    struct Product { std::string vector; int row; };    // a vector times a row of the constants
    std::map<std::string, Product> products;            // that a component holds: "r1.x"
    std::set<std::string> projected;                    // the components with something of a matrix in them
    std::map<std::string, unsigned> written;            // how often a register was, for one name has several values in turn
    std::map<int, unsigned> read;                       // how often a row is
    std::string position;
    Product straight = { std::string(), -1 };           // what goes to the z of the position and nowhere else
    unsigned depths = 0;
    std::vector<Operand> o;
    for (size_t at = 0, end; at < text.size(); at = end + 1) {
        end = std::min(text.find('\n', at), text.size());
        const size_t from = std::min(text.find_first_not_of(" \t", at), end);
        if (from == end || text[from] == '/' || !text[from]) continue;
        const std::string op = instruction(text.substr(from, end - from), o);
        if (op == "dcl_output_siv" && o.size() > 1 && o[1].name == "position") position = o[0].name;
        if (o.empty() || op.compare(0, 4, "dcl_") == 0) continue;
        if (o.size() == 1) continue;        // a condition or a case: these only read, and what has a result reads something for it
        // sincos, udiv and their like have two results
        const size_t results = o.size() > 2 && (op == "sincos" || op == "udiv" || op == "umul" || op == "imul") ? 2 : 1;
        const size_t all = op.compare(0, 2, "dp") == 0 && op.size() > 2 ? static_cast<size_t>(op[2] - '0') : 0;      // dp3: three of each, whatever it goes to
        for (size_t i = results; i < o.size(); ++i)
            if (constantRow(o[i]) >= 0) ++read[constantRow(o[i])];
        std::map<char, Product> made;
        std::set<char> mixed;
        for (const char c : o[0].components + (results == 2 ? o[1].components : std::string())) {
            const size_t place = std::string("xyzw").find(c);
            for (size_t i = results; i < o.size(); ++i) {
                const std::string& from1 = o[i].components;
                bool has = constantRow(o[i]) >= 0 ? rows.count(constantRow(o[i])) != 0 : o[i].name.compare(0, 4, "cb0[") == 0;
                for (size_t k = 0; k < from1.size() && !has; ++k)
                    if (from1.size() != 4 || (all ? k < all : k == place)) has = projected.count(o[i].name + '.' + from1[k]) != 0;
                if (has) mixed.insert(c);
            }
            if (op != "mov" || o.size() < 2) continue;
            const size_t k = o[1].components.size() == 4 ? place : 0;
            const auto same = k < o[1].components.size() ? products.find(o[1].name + '.' + o[1].components[k]) : products.end();
            if (same != products.end()) made[c] = same->second;
        }
        if (op == "dp4" && o.size() == 3 && o[0].components.size() == 1) {
            const Operand& row = constantRow(o[1]) >= 0 ? o[1] : o[2];
            const Operand& vector = constantRow(o[1]) >= 0 ? o[2] : o[1];
            if (constantRow(row) >= 0 && row.components == "xyzw")
                made[o[0].components[0]] = { vector.name + '.' + vector.components + ' ' + std::to_string(written[vector.name]), constantRow(row) };
        }
        if (o[0].name == position && o[0].components.find('z') != std::string::npos) {
            ++depths;
            if (op == "dp4" && made.count('z')) straight = made['z'];
        }
        for (size_t i = 0; i < results; ++i) {
            ++written[o[i].name];
            for (const char c : o[i].components) {
                const std::string name = o[i].name + '.' + c;
                products.erase(name);
                if (mixed.count(c)) projected.insert(name);
                else projected.erase(name);
            }
        }
        for (const auto& m : made) products[o[0].name + '.' + m.first] = m.second;
    }
    const auto w = products.find(position + ".w");
    if (w == products.end()) {
        if (!position.empty() && !projected.count(position + ".w")) use.kind = DepthUse::Screen;
        return use;
    }
    const int z = w->second.row - 1;
    if (straight.row == z && straight.vector == w->second.vector && read[z] == 1 && depths == 1) return use;
    const auto matrix = matrices.find(z - 2);
    if (matrix == matrices.end()) return use;
    use.kind = DepthUse::Otherwise;
    use.matrix = matrix->second;
    return use;
}

bool mendDepth(std::string& text, bf2fx::ShaderJob& job, const DepthUse& use, std::string& error)
{
    Effect effect;
    bf2fx::src::Error parseError;
    if (!bf2fx::src::parse(text, effect, parseError)) {
        error = parseError.message;
        return false;
    }
    const std::string& matrix = use.matrix;
    const Function* function = effect.findFunction(job.function);
    const auto global = std::find_if(effect.globals.begin(), effect.globals.end(), [&](const bf2fx::src::Variable& v) { return v.name == matrix; });
    if (!function || (use.kind == DepthUse::Otherwise && global == effect.globals.end())) {
        error = "no " + (function ? matrix : job.function) + " in the text";
        return false;
    }
    const auto positionIn = [&](const TypeSpec& type, const std::string& semantic, const std::string& name) {
        std::string word;
        uint32_t index;
        splitSemantic(semantic, word, index);
        if (type.base != Base::Struct) return word == "POSITION" && !index ? name : std::string();
        const StructDef* def = effect.findStruct(type.structName);
        for (const auto& m : def ? def->members : std::vector<bf2fx::src::StructMember>()) {
            splitSemantic(m.semantic, word, index);
            if (word == "POSITION" && !index) return name + '.' + m.name;
        }
        return std::string();
    };
    std::string parameters, call, position = positionIn(function->returns, function->semantic, "bf2_o");
    for (const Param& p : function->params) {
        if (p.uniform()) continue;                      // job.entry supplies these itself
        if (std::find(p.modifiers.begin(), p.modifiers.end(), std::string("inout")) != p.modifiers.end()) {
            error = "parameter " + p.name + " goes both ways";      // it would be changed more than once
            return false;
        }
        parameters += (parameters.empty() ? "" : ", ") + text.substr(p.begin, p.end - p.begin);
        call += (call.empty() ? "" : ", ") + p.name;
        if (p.output() && position.empty()) position = positionIn(p.type, p.semantic, p.name);
    }
    if (position.empty()) {
        error = "no position";
        return false;
    }
    const std::string returns = function->returns.base == Base::Void ? "void" : typeText(function->returns);
    const std::string run = (returns == "void" ? "" : "bf2_o = ") + job.entry + "(" + call + ");\n";
    const std::string head = returns + " bf2_mended(" + parameters + ")" + (function->semantic.empty() ? "" : " : " + function->semantic) + "\n{\n" +
                             (returns == "void" ? "" : "    " + returns + " bf2_o;\n");
    const std::string tail = returns == "void" ? "}\n" : "    return bf2_o;\n}\n";
    job.entry = "bf2_mended";
    job.wrapper += "\ncbuffer BF2Target : register(b1) { float bf2_turned; };\n";
    if (use.kind == DepthUse::Screen) {
        job.wrapper += head + "    " + run + "    " + position + ".z += saturate(bf2_turned) * (" + position + ".w - 2 * " + position + ".z);\n" + tail;
        return true;
    }
    const std::string seen = "bf2_seen_" + matrix;
    const auto with = [&](const char* z) { return "    bf2_m._13_23_33_43 = bf2_r ? " + std::string(z) + " : bf2_z; " + seen + " = bf2_m; " + run; };
    // The z that comes out is a * z + b, whatever the shader does. It is asked for b, for a * w + b and for the reversed one, which gives w - (a * z + b)
    // without ever taking a large number from another. The last run is the one that counts for everything else.
    job.wrapper += "\n#undef " + matrix + "\n" + head + "    float4x4 bf2_m = " + matrix + ";\n"
                   "    float4 bf2_z = bf2_m._13_23_33_43, bf2_w = bf2_m._14_24_34_44;\n"
                   "    bool bf2_r = bf2_turned > 0 || (bf2_turned < 0 && dot(bf2_z.xyz, bf2_w.xyz) < 0);\n" +
                   with("(float4)0") + "    float bf2_b = " + position + ".z;\n" + with("bf2_w") + "    float bf2_aw = " + position + ".z;\n" +
               with("bf2_z") + "    float bf2_az = " + position + ".z;\n" + with("bf2_w - bf2_z") +
               "    " + position + ".z = bf2_r ? (bf2_az - bf2_b) + (" + position + ".w - bf2_aw) : " + position + ".z;\n" + tail;
    text.insert(global->end, "\nstatic float4x4 " + seen + ";\n#define " + matrix + " " + seen + "\n");
    return true;
}

} // namespace bf2gfx11
