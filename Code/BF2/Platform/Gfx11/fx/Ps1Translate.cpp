// [CHOSEN, not recovered] DX11 renderer: ps_1_x bytecode to HLSL. See Ps1Translate.h.
// Token layout follows the public Direct3D 9 shader bytecode format.
#include "Ps1Translate.h"
#include <cstring>
#include <set>
#include <sstream>
#include <vector>

namespace bf2gfx11 {
namespace {

enum : uint32_t {
    OpNop = 0, OpMov = 1, OpAdd = 2, OpSub = 3, OpMad = 4, OpMul = 5, OpDp3 = 8, OpDp4 = 9, OpLrp = 18,
    OpTexcoord = 64, OpTex = 66, OpTexM3x2Pad = 71, OpTexM3x2Tex = 72, OpCnd = 80, OpDef = 81, OpCmp = 88,
    OpPhase = 0xFFFD, OpComment = 0xFFFE, OpEnd = 0xFFFF
};
enum : uint32_t { RegTemp = 0, RegInput = 1, RegConst = 2, RegTexture = 3 };

uint32_t regType(uint32_t token) { return ((token >> 28) & 7) | ((token >> 8) & 0x18); }
uint32_t regNumber(uint32_t token) { return token & 0x7FF; }

std::string regName(uint32_t token)
{
    const char* prefix = "r";
    switch (regType(token)) {
    case RegInput: prefix = "v"; break;
    case RegConst: prefix = "c"; break;
    case RegTexture: prefix = "t"; break;
    default: break;
    }
    return prefix + std::to_string(regNumber(token));
}

std::string source(uint32_t token)
{
    static const char kComponent[] = "xyzw";
    std::string swizzle = ".";
    for (int i = 0; i < 4; ++i) swizzle += kComponent[(token >> (16 + i * 2)) & 3];
    const std::string v = regName(token) + swizzle;
    switch ((token >> 24) & 0xF) {
    case 1: return "(-" + v + ")";
    case 2: return "(" + v + " - 0.5)";
    case 3: return "(0.5 - " + v + ")";
    case 4: return "((" + v + " - 0.5) * 2.0)";
    case 5: return "((0.5 - " + v + ") * 2.0)";
    case 6: return "(1.0 - " + v + ")";
    case 7: return "(" + v + " * 2.0)";
    case 8: return "(" + v + " * -2.0)";
    default: return v;
    }
}

// Applies result modifier, shift and write mask of the destination token.
std::string store(uint32_t token, const std::string& value)
{
    const uint32_t shift = (token >> 24) & 0xF;
    std::string v = "(" + value + ")";
    if (shift == 1) v += " * 2.0";
    else if (shift == 2) v += " * 4.0";
    else if (shift == 3) v += " * 8.0";
    else if (shift == 15) v += " * 0.5";
    else if (shift == 14) v += " * 0.25";
    else if (shift == 13) v += " * 0.125";
    if ((token >> 20) & 1) v = "saturate(" + v + ")";
    uint32_t mask = (token >> 16) & 0xF;
    std::string m;
    for (int i = 0; i < 4; ++i)
        if (mask & (1u << i)) m += "xyzw"[i];
    if (m.size() == 4) return "    " + regName(token) + " = " + v + ";\n";
    return "    " + regName(token) + "." + m + " = (" + v + ")." + m + ";\n";
}

} // namespace

bool translatePs1(const bf2fx::Bytes& bytecode, unsigned cubeStages, std::string& hlsl, std::string& error,
                  const std::vector<Varying>* varyings, unsigned depthStages)
{
    std::vector<uint32_t> t(bytecode.size() / 4);
    if (t.empty()) { error = "empty bytecode"; return false; }
    std::memcpy(t.data(), bytecode.data(), t.size() * 4);
    if ((t[0] >> 16) != 0xFFFF || ((t[0] >> 8) & 0xFF) != 1) { error = "not a ps_1_x shader"; return false; }
    const bool ps14 = (t[0] & 0xFF) == 4;

    std::ostringstream body, defines;
    std::string pending;              // co-issued pair: both halves read the registers before either writes
    std::set<uint32_t> defined, stages;
    std::string matrixU;
    int temporary = 0;

    auto coordinate = [](uint32_t stage) { return "i" + std::to_string(stage); };
    auto sample = [&](uint32_t stage, const std::string& uv) {
        stages.insert(stage);
        const std::string n = std::to_string(stage);
        if (depthStages & (1u << stage)) {
            const std::string i = coordinate(stage); // both the place and the depth it is compared with
            return "bf2_t" + n + ".SampleCmpLevelZero(bf2_s" + n + ", " + i + ".xy / " + i + ".w, saturate(" + i +
                   ".z / " + i + ".w)).xxxx";
        }
        const char* swizzle = (cubeStages & (1u << stage)) ? ".xyz" : ".xy";
        return "bf2_t" + n + ".Sample(bf2_s" + n + ", (" + uv + ")" + swizzle + ")";
    };

    for (size_t i = 1; i < t.size();) {
        const uint32_t token = t[i];
        const uint32_t op = token & 0xFFFF;
        if (op == OpEnd) break;
        if (op == OpComment) { i += 1 + ((token >> 16) & 0x7FFF); continue; }
        if (op == OpPhase || op == OpNop) { ++i; continue; }
        if (op == OpDef) {
            float f[4];
            std::memcpy(f, &t[i + 2], sizeof f);
            const uint32_t n = regNumber(t[i + 1]);
            defined.insert(n);
            defines << "    float4 c" << n << " = clamp(float4(";
            for (int k = 0; k < 4; ++k) defines << (k ? ", " : "") << std::fixed << f[k];
            defines << "), -1.0, 1.0);\n";
            i += 6;
            continue;
        }
        std::vector<uint32_t> p;
        size_t j = i + 1;
        while (j < t.size() && (t[j] & 0x80000000u)) p.push_back(t[j++]);
        const bool coissue = (token & 0x40000000u) != 0;
        i = j;

        std::string line;
        auto a = [&](size_t n) { return source(p.at(n)); };
        switch (op) {
        case OpMov: line = store(p[0], a(1)); break;
        case OpAdd: line = store(p[0], a(1) + " + " + a(2)); break;
        case OpSub: line = store(p[0], a(1) + " - " + a(2)); break;
        case OpMul: line = store(p[0], a(1) + " * " + a(2)); break;
        case OpMad: line = store(p[0], a(1) + " * " + a(2) + " + " + a(3)); break;
        case OpDp3: line = store(p[0], "dot(" + a(1) + ".xyz, " + a(2) + ".xyz).xxxx"); break;
        case OpDp4: line = store(p[0], "dot(" + a(1) + ", " + a(2) + ").xxxx"); break;
        case OpLrp: line = store(p[0], "lerp(" + a(3) + ", " + a(2) + ", " + a(1) + ")"); break;
        case OpCnd: line = store(p[0], "(" + a(1) + " > 0.5) ? " + a(2) + " : " + a(3)); break;
        case OpCmp: line = store(p[0], "(" + a(1) + " >= 0.0) ? " + a(2) + " : " + a(3)); break;
        case OpTex: {
            const uint32_t stage = regNumber(p[0]);
            if (!ps14) {   // tex tN
                line = store(p[0], sample(stage, coordinate(stage)));
            } else {       // texld rN, tM | rM, optionally divided by z or w
                const uint32_t src = p[1];
                const uint32_t modifier = (src >> 24) & 0xF;
                std::string uv = regType(src) == RegTexture ? coordinate(regNumber(src)) : regName(src);
                static const char kComponent[] = "xyzw";
                std::string swizzle = ".";
                for (int k = 0; k < 4; ++k) swizzle += kComponent[(src >> (16 + k * 2)) & 3];
                uv += swizzle;
                if (modifier == 9) uv = "(" + uv + " / " + uv + ".z)";
                if (modifier == 10) uv = "(" + uv + " / " + uv + ".w)";
                line = store(p[0], sample(stage, uv));
            }
            break;
        }
        case OpTexcoord: {
            if (!ps14) {   // texcoord tN: the coordinate as a colour, clamped
                line = store(p[0], "float4(saturate(" + coordinate(regNumber(p[0])) + ".xyz), 1.0)");
            } else {       // texcrd rN, tM
                std::string uv = coordinate(regNumber(p[1]));
                const uint32_t modifier = (p[1] >> 24) & 0xF;
                if (modifier == 9) uv = "(" + uv + " / " + uv + ".z)";
                if (modifier == 10) uv = "(" + uv + " / " + uv + ".w)";
                line = store(p[0], uv);
            }
            break;
        }
        case OpTexM3x2Pad:
            matrixU = "dot(" + coordinate(regNumber(p[0])) + ".xyz, " + a(1) + ".xyz)";
            break;
        case OpTexM3x2Tex: {
            const uint32_t stage = regNumber(p[0]);
            const std::string v = "dot(" + coordinate(stage) + ".xyz, " + a(1) + ".xyz)";
            line = store(p[0], sample(stage, "float3(" + matrixU + ", " + v + ", 0)"));
            break;
        }
        default:
            error = "ps_1_x opcode " + std::to_string(op) + " is not translated";
            return false;
        }

        if (coissue && !line.empty()) {
            // Evaluate the second half before the first one is stored: keep the first half's old target value.
            const std::string previous = "bf2_prev" + std::to_string(temporary++);
            const size_t at = pending.find_first_not_of(' ');
            const std::string target = pending.substr(at, pending.find_first_of(". ", at) - at);
            body << "    float4 " << previous << " = " << target << ";\n" << pending;
            std::string second = line;
            const size_t equals = second.find('=');
            for (size_t k = second.find(target, equals); k != std::string::npos;
                 k = second.find(target, k + previous.size()))
                second.replace(k, target.size(), previous);
            body << second;
            pending.clear();
        } else {
            body << pending;
            pending = line;
        }
    }
    body << pending;

    std::ostringstream out;
    out << "cbuffer BF2Ps1 : register(b0) { float4 bf2_c[8]; };\n";
    for (uint32_t s : stages) {
        out << ((cubeStages & (1u << s)) ? "TextureCube" : "Texture2D") << " bf2_t" << s << " : register(t" << s
            << ");\n" << ((depthStages & (1u << s)) ? "SamplerComparisonState" : "SamplerState") << " bf2_s" << s
            << " : register(s" << s << ");\n";
    }
    if (!varyings) {
        out << "float4 main(float4 v0 : COLOR0, float4 v1 : COLOR1";
        for (int k = 0; k < 6; ++k) out << ", float4 i" << k << " : TEXCOORD" << k;
        out << ") : COLOR\n{\n";
    } else {
        out << "float4 main(" << linkParameters(*varyings) << ") : COLOR\n{\n";
        auto input = [&](const char* semantic, uint32_t index) -> std::string {
            static const char kPad[] = "001";
            for (size_t n = 0; n < varyings->size(); ++n) {
                const Varying& v = (*varyings)[n];
                if (v.semantic != semantic || v.index != index) continue;
                std::string value = "bf2_v" + std::to_string(n);
                if (v.alone) value += "[0]";
                if (v.components < 4) {
                    value = "float4(" + value;
                    for (uint32_t c = v.components; c < 4; ++c) value += std::string(", ") + kPad[c - 1];
                    value += ")";
                }
                return value;
            }
            return "float4(0, 0, 0, 1)";
        };
        for (uint32_t k = 0; k < 2; ++k)
            out << "    float4 v" << k << " = saturate(" << input("COLOR", k) << ");\n";
        for (uint32_t k = 0; k < 6; ++k) out << "    float4 i" << k << " = " << input("TEXCOORD", k) << ";\n";
    }
    for (int k = 0; k < 8; ++k)
        if (!defined.count(k)) out << "    float4 c" << k << " = clamp(bf2_c[" << k << "], -1.0, 1.0);\n";
    out << defines.str();
    for (int k = 0; k < 6; ++k) out << "    float4 r" << k << " = 0;\n    float4 t" << k << " = i" << k << ";\n";
    out << body.str() << "    return saturate(r0);\n}\n";
    hlsl = out.str();
    return true;
}

} // namespace bf2gfx11
