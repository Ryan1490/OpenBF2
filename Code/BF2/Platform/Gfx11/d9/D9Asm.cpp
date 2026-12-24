// [CHOSEN, not recovered] DX11 renderer: assembly shaders. See D9Asm.h.
#include "D9Device.h"
#include "D9Asm.h"
#include "../fx/Sm5Compiler.h"
#include <cctype>
#include <map>
#include <set>
#include <sstream>

namespace bf2d9 {
namespace {

struct Operand {
    std::string reg, swizzle;
    bool negate = false;
};

Operand parseOperand(std::string text)
{
    Operand out;
    if (!text.empty() && text[0] == '-') {
        out.negate = true;
        text.erase(0, 1);
    }
    const size_t dot = text.find('.');
    out.reg = text.substr(0, dot);
    if (dot != std::string::npos) out.swizzle = text.substr(dot + 1);
    return out;
}

// A source read as float4: D3D9 repeats the last letter of a short swizzle.
std::string read(const Operand& o)
{
    std::string name = o.reg;
    if (name.size() > 1 && name[0] == 'c' && std::isdigit(static_cast<unsigned char>(name[1])))
        name = "bf2_c[" + name.substr(1) + "]";
    std::string swizzle = o.swizzle.empty() ? "xyzw" : o.swizzle;
    while (swizzle.size() < 4) swizzle += swizzle.back();
    return (o.negate ? "(-" + name + "." + swizzle + ")" : name + "." + swizzle);
}

std::string semanticOf(const std::string& usage)
{
    static const char* const kNames[] = { "positiont", "position", "blendweight", "blendindices", "normal", "psize",
                                          "texcoord", "tangent", "binormal", "color", "fog", "depth" };
    for (const char* name : kNames) {
        const size_t n = std::string(name).size();
        if (usage.compare(0, n, name) != 0) continue;
        std::string out = name;
        for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return out + (usage.size() > n ? usage.substr(n) : "0");
    }
    return std::string();
}

} // namespace

bool asmToHlsl(const std::string& source, bool& vertex, std::string& hlsl, std::string& error)
{
    std::istringstream lines(source);
    std::string body, constants, version;
    std::map<std::string, std::string> inputs; // register -> semantic
    std::set<std::string> temporaries, outputs, cubes, samplers;
    for (std::string line; std::getline(lines, line);) {
        const size_t comment = std::min(line.find(';'), line.find("//"));
        if (comment != std::string::npos) line.erase(comment);
        for (char& c : line) c = c == ',' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::istringstream words(line);
        std::vector<std::string> w;
        for (std::string word; words >> word;) w.push_back(word);
        if (w.empty()) continue;
        if (version.empty()) {
            version = w[0];
            if (version.compare(0, 2, "vs") != 0 && version.compare(0, 2, "ps") != 0) {
                error = "assembly without a version: " + version;
                return false;
            }
            vertex = version[0] == 'v';
            continue;
        }
        std::string op = w[0];
        if (op == "def" && w.size() == 6) {
            constants += "static const float4 bf2_" + w[1] + " = float4(" + w[2] + ", " + w[3] + ", " + w[4] + ", " +
                         w[5] + ");\n";
            continue;
        }
        if (op.compare(0, 3, "dcl") == 0 && w.size() == 2) {
            const Operand o = parseOperand(w[1]);
            if (o.reg[0] == 's') {
                if (op == "dcl_cube") cubes.insert(o.reg);
            } else if (vertex) {
                const std::string semantic = semanticOf(op.size() > 4 ? op.substr(4) : std::string());
                if (semantic.empty()) {
                    error = "unsupported declaration " + op;
                    return false;
                }
                inputs[o.reg] = semantic;
            } else {
                inputs[o.reg] = (o.reg[0] == 't' ? "TEXCOORD" : "COLOR") + o.reg.substr(1);
            }
            continue;
        }
        bool saturate = false;
        const size_t modifier = op.find('_');
        if (modifier != std::string::npos) {
            saturate = op.find("_sat") != std::string::npos;
            op.erase(modifier);
        }
        if (w.size() < 3) {
            error = "unsupported instruction " + w[0];
            return false;
        }
        const Operand to = parseOperand(w[1]);
        std::vector<std::string> a;
        for (size_t i = 2; i < w.size(); ++i) a.push_back(read(parseOperand(w[i])));
        a.resize(3, "float4(0, 0, 0, 0)");
        std::string value;
        if (op == "mov") value = a[0];
        else if (op == "add") value = a[0] + " + " + a[1];
        else if (op == "sub") value = a[0] + " - " + a[1];
        else if (op == "mul") value = a[0] + " * " + a[1];
        else if (op == "mad") value = a[0] + " * " + a[1] + " + " + a[2];
        else if (op == "lrp") value = "lerp(" + a[2] + ", " + a[1] + ", " + a[0] + ")";
        else if (op == "min" || op == "max") value = op + "(" + a[0] + ", " + a[1] + ")";
        else if (op == "frc") value = "frac(" + a[0] + ")";
        else if (op == "abs") value = "abs(" + a[0] + ")";
        else if (op == "rcp") value = "(float4)(1.0 / (" + a[0] + ").x)";
        else if (op == "rsq") value = "(float4)rsqrt(abs((" + a[0] + ").x))";
        else if (op == "dp3") value = "(float4)dot((" + a[0] + ").xyz, (" + a[1] + ").xyz)";
        else if (op == "dp4") value = "(float4)dot(" + a[0] + ", " + a[1] + ")";
        else if (op == "dp2add") value = "(float4)(dot((" + a[0] + ").xy, (" + a[1] + ").xy) + (" + a[2] + ").x)";
        else if (op == "slt") value = "(float4)(" + a[0] + " < " + a[1] + ")";
        else if (op == "sge") value = "(float4)(" + a[0] + " >= " + a[1] + ")";
        else if (op == "texld" && w.size() == 4) {
            const std::string sampler = parseOperand(w[3]).reg;
            samplers.insert(sampler);
            value = cubes.count(sampler) ? "texCUBE(" + sampler + ", (" + a[0] + ").xyz)"
                                         : "tex2D(" + sampler + ", (" + a[0] + ").xy)";
        } else {
            error = "unsupported instruction " + w[0];
            return false;
        }
        if (saturate) value = "saturate(" + value + ")";
        if (to.reg[0] == 'o') outputs.insert(to.reg);
        else temporaries.insert(to.reg);
        const std::string mask = to.swizzle.empty() ? "xyzw" : to.swizzle;
        body += "    " + to.reg + "." + mask + " = (" + value + ")." + mask + ";\n";
    }
    if (version.empty()) {
        error = "empty assembly";
        return false;
    }
    // def constants have their own names; the other constant registers are the device's
    for (size_t at = 0; (at = constants.find("static const float4 bf2_", at)) != std::string::npos; ++at) {
        const size_t begin = at + 24, end = constants.find(' ', begin);
        const std::string reg = constants.substr(begin, end - begin);
        const std::string from = "bf2_c[" + reg.substr(1) + "]";
        for (size_t use = 0; (use = body.find(from, use)) != std::string::npos;) body.replace(use, from.size(), "bf2_" + reg);
    }
    hlsl = constants;
    hlsl += vertex ? "float4 bf2_c[256] : register(c0);\n" : "float4 bf2_c[224] : register(c0);\n";
    for (const std::string& s : samplers) hlsl += "sampler " + s + " : register(" + s + ");\n";
    std::string parameters;
    for (const auto& in : inputs)
        parameters += std::string(parameters.empty() ? "" : ", ") + "float4 " + in.first + " : " + in.second;
    std::string declarations;
    for (const std::string& r : temporaries) declarations += "    float4 " + r + " = 0;\n";
    if (vertex) {
        if (!outputs.count("opos")) {
            error = "vertex shader without oPos";
            return false;
        }
        std::string members, copies;
        for (const std::string& o : outputs) {
            const std::string semantic = o == "opos"   ? "POSITION"
                                         : o == "ofog" ? "FOG"
                                         : o[1] == 'd' ? "COLOR" + o.substr(2)
                                                       : "TEXCOORD" + o.substr(2);
            members += std::string("    float") + (o == "ofog" ? "1" : "4") + " " + o + " : " + semantic + ";\n";
            declarations += "    float4 " + o + " = 0;\n";
            copies += "    bf2_o." + o + " = " + o + (o == "ofog" ? ".x" : "") + ";\n";
        }
        hlsl += "struct bf2_Out {\n" + members + "};\n";
        hlsl += "bf2_Out main(" + parameters + ")\n{\n" + declarations + body + "    bf2_Out bf2_o;\n" + copies +
                "    return bf2_o;\n}\n";
    } else {
        const std::string result = outputs.count("oc0") ? "oc0" : "r0";
        if (outputs.count("oc0")) declarations += "    float4 oc0 = 0;\n";
        hlsl += "float4 main(" + parameters + ") : COLOR\n{\n" + declarations + body + "    return " + result + ";\n}\n";
    }
    return true;
}

namespace {

// Compiles HLSL with the entry point "main" and keeps its text, from which the layer links it to a vertex shader.
bool registerPixelText(const std::string& hlsl, const std::string& profile, bf2fx::Bytes& code, std::string& error)
{
    if (!bf2gfx11::compileSm5(hlsl, "main", bf2fx::PixelShader, code, error)) return false;
    const auto source = std::make_shared<bf2gfx11::PixelSource>();
    source->text = std::make_shared<std::string>(hlsl);
    source->job.stage = bf2fx::PixelShader;
    source->job.profile = profile;
    source->job.function = source->job.entry = "main";
    registerCompiled(code, source);
    return true;
}

} // namespace

bool assembleShader(const std::string& source, bf2fx::Bytes& code, std::string& error)
{
    std::istringstream words(source);
    std::string version;
    words >> version;
    for (char& c : version) c = c == '.' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (version.compare(0, 5, "ps_1_") == 0) {
        bf2gfx11::Sm5Backend backend;
        bf2fx::ShaderJob job;
        job.stage = bf2fx::PixelShader;
        job.profile = version;
        job.asmText = source;
        if (!backend.compile(job, std::string(), code, error)) return false;
        registerCompiled(code, backend.source(code));
        return true;
    }
    bool vertex = false;
    std::string hlsl;
    if (!asmToHlsl(source, vertex, hlsl, error)) return false;
    if (!vertex) return registerPixelText(hlsl, version, code, error);
    if (!bf2gfx11::compileSm5(hlsl, "main", bf2fx::VertexShader, code, error)) return false;
    registerCompiled(code, nullptr);
    return true;
}

} // namespace bf2d9

namespace bf2gfx11 {

bool createPixelShader(IDirect3DDevice9* device, const char* text, const char* profile, IDirect3DPixelShader9** out)
{
    bf2fx::Bytes code;
    std::string error;
    if (!bf2d9::registerPixelText(text, profile, code, error)) {
        bf2d9::log("createPixelShader: %s", error.c_str());
        return false;
    }
    std::vector<DWORD> words((code.size() + 3) / 4);         // aligned, as the device reads it
    std::memcpy(words.data(), code.data(), code.size());
    return SUCCEEDED(device->CreatePixelShader(words.data(), out));
}

} // namespace bf2gfx11
