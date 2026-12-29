// [CHOSEN, not recovered] DX11 renderer: SM5 shader backend. See Sm5Compiler.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Sm5Compiler.h"
#include "Ps1Translate.h"
#include "VersionOne.h"
#include "../../Gfx/Effect/D3DAsm.h"
#include "../../../Core/DepthMode.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cctype>
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>

namespace bf2gfx11 {

const char* sm5Profile(uint32_t stage) { return stage == ComputeStage ? "cs_5_0" : stage == bf2fx::VertexShader ? "vs_5_0" : "ps_5_0"; }

namespace {

// Part of the name under which mendDepth keeps a shader. Raise it when Sm5Link.cpp finds or mends one differently.
const char* const kMending = "depth 2 ";

std::string g_cache;

// [CHOSEN, not recovered] Vertex shaders do their sums to the letter: the passes over one object have a shader each, and all of them have to come to the
// same depth. A pixel shader has nothing of the kind to keep to. Without that rule it has 13 % fewer instructions, and the driver may join a multiplication
// and an addition, as it does with the shaders of Direct3D 9.
UINT compileFlags(uint32_t stage)
{
    // [TEMP] BF2_DX_FLAGS=<n>: other flags of D3DCompile, for both, to compare.
    static const char* const asked = std::getenv("BF2_DX_FLAGS");
    if (asked) return static_cast<UINT>(std::atoi(asked));
    if (stage == ComputeStage) return 0;
    return D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY | (stage == bf2fx::VertexShader ? D3DCOMPILE_IEEE_STRICTNESS : 0);
}

// Two FNV-1a runs with different offsets: the file name of one compile.
std::string cacheName(const std::string& source, const std::string& entry, uint32_t stage, UINT flags)
{
    const std::string key = std::string(sm5Profile(stage)) + ' ' + entry + ' ' + std::to_string(flags) + ' ' +
                            std::to_string(D3D_COMPILER_VERSION) + '\n' + source;
    uint64_t a = 14695981039346656037ull, b = 0x9E3779B97F4A7C15ull;
    for (unsigned char c : key) {
        a = (a ^ c) * 1099511628211ull;
        b = (b ^ c) * 1099511628211ull;
    }
    char name[40];
    std::snprintf(name, sizeof name, "%016llx%016llx.dxbc", static_cast<unsigned long long>(a),
                  static_cast<unsigned long long>(b));
    return g_cache + "\\" + name;
}

bool readCached(const std::string& path, bf2fx::Bytes& bytecode)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    bf2fx::Bytes data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // a DXBC container carries its size at byte 24
    uint32_t size = 0;
    if (data.size() < 32 || std::memcmp(data.data(), "DXBC", 4) != 0) return false;
    std::memcpy(&size, data.data() + 24, 4);
    if (size != data.size()) return false;
    bytecode = std::move(data);
    return true;
}

void writeCached(const std::string& path, const bf2fx::Bytes& bytecode)
{
    // written under another name first: a killed game leaves no half file behind
    const std::string temporary = path + "." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(GetCurrentThreadId());
    {
        std::ofstream file(temporary, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytecode.data()), static_cast<std::streamsize>(bytecode.size()));
        if (!file) return;
    }
    if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileA(temporary.c_str());
}

} // namespace

void setShaderCache(const std::string& folder)
{
    g_cache = folder;
    if (!g_cache.empty()) CreateDirectoryA(g_cache.c_str(), nullptr);
}

namespace {
std::mutex g_sharedLock;
std::string g_sharedName, g_sharedText;

// The effect says what the functions look like, and those lines are in the text of every shader of it. There the name comes after a type, and in a call it does not.
std::string sharedBefore(const std::string& text)
{
    std::lock_guard<std::mutex> lock(g_sharedLock);
    if (g_sharedText.empty()) return std::string();
    for (size_t at = text.find(g_sharedName); at != std::string::npos; at = text.find(g_sharedName, at + 1)) {
        size_t end = at;
        while (end > 0 && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\n' || text[end - 1] == '\r')) --end;
        size_t word = end;
        while (word > 0 && (std::isalnum(static_cast<unsigned char>(text[word - 1])) || text[word - 1] == '_')) --word;
        if (text.compare(word, 5, "float") != 0) return g_sharedText;
    }
    return std::string();
}
} // namespace

void setSharedText(const std::string& name, const std::string& text)
{
    std::lock_guard<std::mutex> lock(g_sharedLock);
    g_sharedName = name;
    g_sharedText = name.empty() ? std::string() : text;
}

bool compileSm5(const std::string& source, const std::string& entry, uint32_t stage,
                bf2fx::Bytes& bytecode, std::string& error, bool toRead, bool strict)
{
    const UINT flags = compileFlags(stage) | (toRead ? D3DCOMPILE_SKIP_OPTIMIZATION : 0) | (strict ? D3DCOMPILE_IEEE_STRICTNESS : 0);
    const std::string cached = g_cache.empty() ? std::string() : cacheName(source, entry, stage, flags);
    if (!cached.empty() && readCached(cached, bytecode)) return true;
    // Effects are compiled ahead by a dozen threads, and variants of one effect ask for the same shader at the same time: one makes it, the others wait.
    static std::mutex door;
    static std::condition_variable left;
    static std::set<std::string> inside;
    struct Making {
        const std::string& name;
        explicit Making(const std::string& n) : name(n)
        {
            if (name.empty()) return;
            std::unique_lock<std::mutex> lock(door);
            left.wait(lock, [&] { return inside.insert(name).second; });
        }
        ~Making()
        {
            if (name.empty()) return;
            { std::lock_guard<std::mutex> lock(door); inside.erase(name); }
            left.notify_all();
        }
    } making(cached);
    if (!cached.empty() && readCached(cached, bytecode)) return true;
    ID3DBlob* code = nullptr;
    ID3DBlob* log = nullptr;
    // [TEMP] BF2_DX_COMPILELOG=<folder>: one line for each compile, and with BF2_DX_COMPILETEXT=1 its text, to see where the time goes
    static const char* const timed = std::getenv("BF2_DX_COMPILELOG");
    LARGE_INTEGER started = {};
    if (timed) QueryPerformanceCounter(&started);
    // Backwards compatibility lets the SM1-SM3 source (tex2D, COLOR/POSITION semantics) compile as SM5.
    HRESULT hr = D3DCompile(source.data(), source.size(), "effect", nullptr, nullptr, entry.c_str(),
                            sm5Profile(stage), flags, 0, &code, &log);
    if (FAILED(hr) && toRead) {         // some loops and array reads are only possible once they are worked out
        if (log) { log->Release(); log = nullptr; }
        hr = D3DCompile(source.data(), source.size(), "effect", nullptr, nullptr, entry.c_str(),
                        sm5Profile(stage), flags & ~D3DCOMPILE_SKIP_OPTIMIZATION, 0, &code, &log);
    }
    if (timed) {
        LARGE_INTEGER ended, hz;
        QueryPerformanceCounter(&ended);
        QueryPerformanceFrequency(&hz);
        static std::mutex one;
        static unsigned number = 0;
        std::lock_guard<std::mutex> guard(one);
        static std::FILE* const list = std::fopen((std::string(timed) + "/compiles.txt").c_str(), "w");
        static const bool texts = std::getenv("BF2_DX_COMPILETEXT") != nullptr;
        if (list) {
            std::fprintf(list, "%u;%.2f;%s;%s;%u;%u;%s\n", ++number, (ended.QuadPart - started.QuadPart) * 1000.0 / static_cast<double>(hz.QuadPart), sm5Profile(stage),
                         entry.c_str(), static_cast<unsigned>(source.size()), code ? static_cast<unsigned>(code->GetBufferSize()) : 0u, cached.c_str() + cached.find_last_of("/\\") + 1);
            std::fflush(list);
        }
        if (texts && number <= 9999) {
            std::ofstream copy(std::string(timed) + "/" + std::to_string(number) + ".hlsl", std::ios::binary);
            copy << source;
        }
    }
    if (log) {
        error.assign(static_cast<const char*>(log->GetBufferPointer()), log->GetBufferSize());
        log->Release();
    }
    if (FAILED(hr) || !code) {
        if (error.empty()) error = "D3DCompile failed";
        return false;
    }
    const uint8_t* begin = static_cast<const uint8_t*>(code->GetBufferPointer());
    bytecode.assign(begin, begin + code->GetBufferSize());
    code->Release();
    if (!cached.empty()) writeCached(cached, bytecode);
    return true;
}


namespace {
// D3D9 shader models evaluate pow(x, y) on |x|; SM5 returns NaN for a negative x, and d3dcompiler in compatibility
// mode does not add the abs() itself. Its preprocessor does not expand a macro that names itself, hence bf2_pow.
const std::string kD3d9Math =
    // D3D9 expands a literal exponent of 3 or 5 into multiplications, which keeps the sign of a negative base.
    "float bf2_pow(float a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float)sign(a) : (float)1); }\n"
    "float2 bf2_pow(float2 a, float2 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float2)sign(a) : (float2)1); }\n"
    "float2 bf2_pow(float2 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float2)sign(a) : (float2)1); }\n"
    "float3 bf2_pow(float3 a, float3 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float3)sign(a) : (float3)1); }\n"
    "float3 bf2_pow(float3 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float3)sign(a) : (float3)1); }\n"
    "float4 bf2_pow(float4 a, float4 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float4)sign(a) : (float4)1); }\n"
    "float4 bf2_pow(float4 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float4)sign(a) : (float4)1); }\n"
    "#define pow(a, b) bf2_pow(a, b)\n"
    // D3D9 makes nothing of a vector without length, SM5 makes no number of it, and what is lit with that is black: some models of the game have corners
    // without a tangent. The smallest number that has a finite inverse square root stands in for zero.
    "float bf2_normalize(float a) { return a * rsqrt(max(a * a, 1e-37f)); }\n"
    "float2 bf2_normalize(float2 a) { return a * rsqrt(max(dot(a, a), 1e-37f)); }\n"
    "float3 bf2_normalize(float3 a) { return a * rsqrt(max(dot(a, a), 1e-37f)); }\n"
    "float4 bf2_normalize(float4 a) { return a * rsqrt(max(dot(a, a), 1e-37f)); }\n"
    "#define normalize bf2_normalize\n"
    // SM5 would want a Texture1D; D3D9 samples the bound 2D texture with the coordinate in both axes.
    "float4 bf2_tex1D(sampler s, float x) { return tex2D(s, float2(x, x)); }\n"
    "#define tex1D(s, x) bf2_tex1D(s, x)\n";
} // namespace

namespace {

// The preprocessor leaves #line directives inside an asm block, which the assembler does not take.
bool assembleBlock(const std::string& source, bf2fx::Bytes& out, std::string& error)
{
    std::string text;
    for (size_t at = 0; at < source.size();) {
        size_t end = source.find('\n', at);
        if (end == std::string::npos) end = source.size();
        const size_t first = source.find_first_not_of(" \t\r", at);
        if (first == std::string::npos || first >= end || source[first] != '#') text.append(source, at, end - at);
        text += '\n';
        at = end + 1;
    }
    return bf2fx::assemble(text, out, error);
}

} // namespace

bool Sm5Backend::compile(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                         std::string& error)
{
    // BF2_DX_WHOLETEXT=1: every shader from the whole text of its effect.
    static const bool apart = std::getenv("BF2_DX_WHOLETEXT") == nullptr;
    auto text = std::make_shared<std::string>();
    bool reduced = false;
    if (apart && job.asmText.empty()) {
        std::unique_ptr<EffectText>& whole = whole_[job.stage == bf2fx::PixelShader];
        if (!whole || whole->text() != shaderText) whole.reset(new EffectText(shaderText));
        reduced = whole->shader(job.wrapper.empty() ? job.entry : job.wrapper, *text) && compileJob(job, *text, bytecode, error);
    }
    if (!reduced) {
        *text = shaderText;
        if (!compileJob(job, shaderText, bytecode, error)) return false;
    }
    if (job.stage != bf2fx::PixelShader) {
        if (bf2depth::reversed() && job.asmText.empty()) mendDepth(job, *text, bytecode);
        return true;
    }
    auto source = std::make_shared<PixelSource>();
    source->job = job;
    if (job.asmText.empty()) source->text = text;
    pixels_[bytecode] = source;
    return true;
}

void Sm5Backend::mendDepth(const bf2fx::ShaderJob& job, std::string& text, bf2fx::Bytes& bytecode)
{
    // What comes of it is kept beside the compiled shaders, for to look into one takes longer than to read it, and it would be done for all of them at
    // every loading of a level.
    std::string kept = g_cache.empty() ? std::string() : cacheName(kMending + text + job.wrapper, job.entry, job.stage, compileFlags(job.stage));
    if (!kept.empty()) kept.insert(kept.size() - 5, "-depth");
    if (!kept.empty() && readCached(kept, bytecode)) return;
    const DepthUse use = depthUse(bytecode);
    if (use.kind != DepthUse::Straight) {
        bf2fx::ShaderJob mended = job;
        bf2fx::Bytes code;
        std::string why;
        if (!bf2gfx11::mendDepth(text, mended, use, why) || !compileJob(mended, text, code, why)) {
            std::fprintf(stderr, "bf2dx11: %s: what it makes of the depth is not that of Direct3D 9: %s\n", job.function.c_str(), why.c_str());
            return;
        }
        bytecode = std::move(code);
    }
    if (!kept.empty()) writeCached(kept, bytecode);
}

std::shared_ptr<const PixelSource> Sm5Backend::source(const bf2fx::Bytes& pixel) const
{
    const auto found = pixels_.find(pixel);
    return found == pixels_.end() ? nullptr : found->second;
}

bool Sm5Backend::compileJob(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                            std::string& error)
{
    if (!job.asmText.empty()) {
        bf2fx::Bytes d3d9;
        std::string hlsl;
        if (!assembleBlock(job.asmText, d3d9, error)) return false;
        if (job.stage != bf2fx::PixelShader) {
            error = "asm vertex shader: no SM5 translation yet";
            return false;
        }
        if (!translatePs1(d3d9, 0, hlsl, error)) return false;
        return compileSm5(hlsl, "main", job.stage, bytecode, error, true);
    }
    // It is drawn as linked. source() finds it again by its code, and only a pixel shader of version 1 has its constants limited then: the same function compiled
    // for a later version too is not the same code, for this one is strict.
    const bool pixel = job.stage == bf2fx::PixelShader;
    return compileSm5(kD3d9Math + sharedBefore(shaderText) + shaderText + job.wrapper, job.entry, job.stage, bytecode, error, pixel, pixel && job.profile.compare(0, 5, "ps_1_") == 0);
}

bool linkPixelShader(const PixelSource& source, const std::vector<Varying>& varyings, const PostProcess& post,
                     bf2fx::Bytes& linked, std::string& error, const std::vector<StageSampler>& depth)
{
    const bf2fx::ShaderJob& job = source.job;
    if (!job.asmText.empty()) {
        bf2fx::Bytes d3d9;
        std::string hlsl;
        unsigned depthStages = 0;
        for (const StageSampler& s : depth) depthStages |= 1u << s.stage;
        if (!assembleBlock(job.asmText, d3d9, error) || !translatePs1(d3d9, 0, hlsl, error, &varyings, depthStages)) return false;
        if (post.none()) return compileSm5(hlsl, "main", job.stage, linked, error);
        return compileSm5(hlsl + postWrapper(post, varyings, "main", "float4", ""), "bf2_post", job.stage, linked,
                          error);
    }
    if (!source.parsed) {
        source.parsed = std::make_shared<bf2fx::src::Effect>();
        bf2fx::src::Error parseError;
        if (!bf2fx::src::parse(*source.text, *source.parsed, parseError)) {
            error = "link: " + parseError.message;
            source.parsed.reset();
            return false;
        }
    }
    std::string wrapper;
    if (!linkWrapper(*source.parsed, job, varyings, wrapper, error)) return false;
    std::string entry = "bf2_link";
    if (!post.none() || post.turnDepth) {
        std::string returns, member;
        if (!colorOutput(*source.parsed, job, returns, member)) {
            error = "link: no colour output in " + job.function;
            return false;
        }
        wrapper += postWrapper(post, varyings, "bf2_link", returns, member, depthOutput(*source.parsed, job));
        entry = "bf2_post";
    }
    const auto compileText = [&](const std::string& text) {
        static const bool limits = [] { const char* v = std::getenv("BF2_DX_LIMITS"); return !v || v[0] != '0'; }();
        if (limits && job.profile.compare(0, 5, "ps_1_") == 0) {
            if (compileSm5(kD3d9Math + limitConstants(text, *source.parsed), entry, job.stage, linked, error)) return true;
            std::fprintf(stderr, "bf2dx11: %s: its constants are not held between -1 and 1: %s\n", job.function.c_str(), error.c_str());
        }
        return compileSm5(kD3d9Math + sharedBefore(text) + text, entry, job.stage, linked, error);
    };
    if (!depth.empty()) {
        std::string text, jobWrapper = job.wrapper;
        const bool projected = job.profile == "ps_1_1" || job.profile == "ps_1_2" || job.profile == "ps_1_3";
        if (!compareDepth(*source.text, *source.parsed, depth, projected, text, jobWrapper, error)) return false;
        return compileText(text + jobWrapper + wrapper);
    }
    return compileText(*source.text + job.wrapper + wrapper);
}

bool Sm5Backend::link(const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, bf2fx::Bytes& linked, std::string& error)
{
    const auto found = source(pixel);
    if (!found) {
        error = "link: unknown pixel shader";
        return false;
    }
    std::vector<Varying> varyings;
    return vertexOutputs(vertex, varyings, error) && linkPixelShader(*found, varyings, PostProcess(), linked, error);
}

namespace {

// D3D_SHADER_VARIABLE_CLASS and _TYPE use the same numbers as the effect's Type::cls and Type::type.
bool describe(ID3D11ShaderReflectionType* from, const char* name, bf2fx::Type& to, int depth)
{
    D3D11_SHADER_TYPE_DESC d;
    if (depth > 4 || FAILED(from->GetDesc(&d))) return false;
    to.name = name;
    to.type = d.Type;
    to.cls = d.Class;
    to.rows = d.Rows;
    to.columns = d.Columns;
    to.elements = d.Elements;
    for (UINT i = 0; d.Class == D3D_SVC_STRUCT && i < d.Members; ++i) {
        to.members.emplace_back();
        if (!describe(from->GetMemberTypeByIndex(i), from->GetMemberTypeName(i), to.members.back(), depth + 1))
            return false;
    }
    return true;
}

// The effect runtime gives every struct member vector its own register, as Direct3D 9 did; SM5 packs members of a
// constant buffer. One uniform per vector moves the values to where the shader reads them.
bool structUniforms(ID3D11ShaderReflectionType* type, const bf2fx::Type& t, uint32_t offset, uint32_t& reg,
                    const char* name, std::vector<bf2fx::Uniform>& out)
{
    for (size_t m = 0; m < t.members.size(); ++m) {
        ID3D11ShaderReflectionType* memberType = type->GetMemberTypeByIndex(static_cast<UINT>(m));
        D3D11_SHADER_TYPE_DESC d;
        if (FAILED(memberType->GetDesc(&d)) || d.Class == D3D_SVC_STRUCT) return false; // no nested structs
        const bf2fx::Type& member = t.members[m];
        const bool columns = member.cls == D3D_SVC_MATRIX_COLUMNS;
        const uint32_t vectors = columns ? member.columns : member.rows;
        const uint32_t width = columns ? member.rows : member.columns;
        const uint32_t elements = std::max(1u, member.elements);
        for (uint32_t i = 0; i < elements * vectors; ++i, ++reg) {
            bf2fx::Uniform u;
            u.kind = member.type;
            u.index = offset + d.Offset + i * 16;
            u.count = width * 4;
            u.constant = reg;
            u.name = name;
            out.push_back(u);
        }
    }
    return true;
}

} // namespace

bool Sm5Backend::reflect(bf2fx::Shader& shader, const std::vector<bf2fx::SamplerSlot>&, std::string& error)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(shader.bytecode.data(), shader.bytecode.size(), IID_ID3D11ShaderReflection,
                          reinterpret_cast<void**>(reflection.GetAddressOf()))) ||
        FAILED(reflection->GetDesc(&desc))) {
        error = "reflection failed";
        return false;
    }
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(reflection->GetResourceBindingDesc(i, &bind)) || bind.Type != D3D_SIT_SAMPLER) continue;
        const std::string name = bind.Name;
        if (name.compare(0, 5, "bf2_s") == 0 || name.compare(0, 5, "bf2_t") == 0) continue; // asm blocks: by stage
        // the sampler register is the D3D9 stage; the texture register may differ and is read from the blob at bind
        bf2fx::Binding b;
        b.type.name = name;
        b.set = 3;
        b.index = bind.BindPoint;
        b.count = 1;
        shader.bindings.push_back(b);
    }
    uint32_t next = 0;
    for (UINT i = 0; i < desc.ConstantBuffers; ++i) {
        ID3D11ShaderReflectionConstantBuffer* buffer = reflection->GetConstantBufferByIndex(i);
        D3D11_SHADER_BUFFER_DESC bd;
        if (FAILED(buffer->GetDesc(&bd)) || std::strcmp(bd.Name, "$Globals") != 0) continue;
        for (UINT v = 0; v < bd.Variables; ++v) {
            ID3D11ShaderReflectionVariable* variable = buffer->GetVariableByIndex(v);
            D3D11_SHADER_VARIABLE_DESC vd;
            if (FAILED(variable->GetDesc(&vd)) || !(vd.uFlags & D3D_SVF_USED)) continue;
            bf2fx::Binding b;
            if (!describe(variable->GetType(), vd.Name, b.type, 0)) {
                error = std::string("unsupported constant ") + vd.Name;
                return false;
            }
            b.set = 2;
            b.index = next;
            if (b.type.cls == D3D_SVC_STRUCT) {
                uint32_t reg = next;
                const uint32_t elements = std::max(1u, b.type.elements);
                // elements of a struct array are 16 byte aligned
                const uint32_t stride = elements > 1 ? (vd.Size + 15) / elements / 16 * 16 : 0;
                for (uint32_t e = 0; e < elements; ++e) {
                    if (!structUniforms(variable->GetType(), b.type, vd.StartOffset + e * stride, reg, vd.Name,
                                        shader.uniforms)) {
                        error = std::string("unsupported struct constant ") + vd.Name;
                        return false;
                    }
                }
                b.count = reg - next;
                next = reg;
                shader.bindings.push_back(b);
                continue;
            }
            b.count = (vd.Size + 15) / 16;
            next += b.count;
            shader.bindings.push_back(b);
            bf2fx::Uniform u;
            u.kind = b.type.type;
            u.index = vd.StartOffset;
            u.count = vd.Size;
            u.constant = b.index;
            u.name = vd.Name;
            shader.uniforms.push_back(u);
        }
    }
    return true;
}

std::vector<uint8_t> packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers)
{
    std::vector<uint8_t> out;
    packConstantBuffer(shader, registers, out);
    return out;
}

uint32_t constantBufferSize(const bf2fx::Shader& shader)
{
    uint32_t size = 0;
    for (const bf2fx::Uniform& u : shader.uniforms) size = std::max(size, u.index + u.count);
    return (size + 15) & ~15u;
}

void packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers, std::vector<uint8_t>& out)
{
    out.assign(constantBufferSize(shader), 0);
    packConstantBufferInto(shader, registers, out.data());
}

// Writes constantBufferSize(shader) bytes at `out` (zero-filled first). BF2_DX_FRAMEMEM: `out` is memory of the draw thread's job arena.
void packConstantBufferInto(const bf2fx::Shader& shader, const std::vector<float>& registers, uint8_t* out)
{
    std::memset(out, 0, constantBufferSize(shader));
    for (const bf2fx::Uniform& u : shader.uniforms) {
        for (uint32_t at = 0; at + 4 <= u.count; at += 4) {
            const size_t source = static_cast<size_t>(u.constant) * 4 + at / 4;
            if (source >= registers.size()) break;
            uint32_t bits;
            if (u.kind == bf2fx::Float) {
                std::memcpy(&bits, &registers[source], 4);
            } else if (u.kind == bf2fx::Bool) {
                bits = registers[source] != 0.0f;
            } else {
                bits = static_cast<uint32_t>(static_cast<int32_t>(registers[source]));
            }
            std::memcpy(out + u.index + at, &bits, 4);
        }
    }
}

} // namespace bf2gfx11
