// [CHOSEN, not recovered] DX11 renderer: shaders, vertex input, pipeline state and draws of the D3D9 shaped layer.
#include "D9Device.h"
#include "VertexConvert.h"
#include <intrin.h>   // __rdtsc, __cpuid, _umul128 (perfNow)
#include "../fx/Sm5Link.h"
#include "../../../Core/DepthMode.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <unordered_set>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <set>
#include <string>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>

namespace bf2d9 {
bool Device::scopes_ = false;
thread_local Device::TranslateScope* Device::scope_ = nullptr;   // BF2_DX_PARALLELX: set only while a worker translates a range

using Microsoft::WRL::ComPtr;

namespace {

// The switches that every draw asks for, read when the library is loaded: a static of a function costs a test of its guard each time.
bool isSet(const char* name) { return std::getenv(name) != nullptr; }
const bool g_keptOff = isSet("BF2_DX_NOKEPT");
// BF2_DX_KEPTCHECK=1: after a draw that kept the work of the one before, all of it is done again. Nothing may be left to put into the list.
const bool g_keptCheck = isSet("BF2_DX_KEPTCHECK");
void keptChecked(size_t before, size_t after, const char* what)
{
    static unsigned long long checks = 0, wrong = 0;
    if (before != after && ++wrong <= 40) log("[KEPT] DIFFERENCE %llu: %s puts %zu more bytes into the list", wrong, what, after - before);
    if (++checks % 200000 == 0) log("[KEPT] %llu checks, %llu differences", checks, wrong);
}
const bool g_threadLog = isSet("BF2_DX_THREADLOG");          // [TEMP dx thread] which threads draw on this device, RETIRE-WHEN the overlapped draw is safe
const bool g_targetLog = isSet("BF2_DX_TARGETLOG");          // [TEMP] draws per frame by render target (size, D3DFORMAT), printed with the technique counts
const bool g_traceStates = isSet("BF2_DX_TRACE");            // the [TEMP dx alpha] logs cost a set lookup and a string per draw
const bool g_noReadable = isSet("BF2_DX_B_NOREADABLE");      // [TEMP bisect] bind the texture even if it is a pass target
const bool g_mipLog = isSet("BF2_DX_MIPLOG");                // [TEMP]
const bool g_noSamplerFast = isSet("BF2_DX_NOSAMPLERFAST");
const bool g_noPipeCache = isSet("BF2_DX_B_NOPIPECACHE");    // [TEMP bisect] pipeline cache off: a new pipeline per draw
const bool g_noPlan = isSet("BF2_DX_NOPLAN");
const bool g_noRanged = isSet("BF2_DX_B_NORANGED");          // [TEMP bisect] ranged dynamic stream path off
const bool g_rangedAll = isSet("BF2_DX_RANGEDALL");
const bool g_noConvCache = isSet("BF2_DX_B_NOCONVCACHE");    // [TEMP bisect] converted VB cache off
const bool g_flushEach = isSet("BF2_DX_FLUSHEACH");          // [TEMP dx sync] RETIRE-WHEN RW-undergrowth-dx11
const bool g_drawStats = isSet("BF2_DX_DRAWSTATS");
const bool g_blackWatch = isSet("BF2_DX_BLACKWATCH");
unsigned g_skipFrom = 0, g_skipTo = 0;                       // [TEMP bisect] BF2_DX_B_SKIP=a-b: draws a..b of every frame are not drawn (count flashes per range to find the draw)
const bool g_skipDraws = [] {
    const char* t = std::getenv("BF2_DX_B_SKIP");
    return t && std::sscanf(t, "%u-%u", &g_skipFrom, &g_skipTo) == 2;
}();

float asFloat(DWORD v) { float f; std::memcpy(&f, &v, 4); return f; }

ComPtr<ID3D11ShaderReflection> reflectShader(const bf2fx::Bytes& code)
{
    ComPtr<ID3D11ShaderReflection> r;
    D3DReflect(code.data(), code.size(), IID_ID3D11ShaderReflection, reinterpret_cast<void**>(r.GetAddressOf()));
    return r;
}

// Constant buffer size and the (D3D9 stage, texture register) pairs of a linked pixel shader. The sampler register
// is the D3D9 stage; textures pair with samplers by the FX or translator naming.
void describePixel(const bf2fx::Bytes& code, PixelShader::Linked& out)
{
    const ComPtr<ID3D11ShaderReflection> r = reflectShader(code);
    if (!r) return;
    D3D11_SHADER_DESC desc = {};
    r->GetDesc(&desc);
    std::vector<std::pair<std::string, UINT>> samplers, textures;
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC b = {};
        r->GetResourceBindingDesc(i, &b);
        if (b.Type == D3D_SIT_SAMPLER) samplers.emplace_back(b.Name, b.BindPoint);
        if (b.Type == D3D_SIT_SAMPLER) {
            if (b.uFlags & D3D_SIF_COMPARISON_SAMPLER) out.compareStages |= 1u << b.BindPoint;
            else out.samplers.push_back({ b.Name, b.BindPoint });
        }
        if (b.Type == D3D_SIT_TEXTURE) textures.emplace_back(b.Name, b.BindPoint);
        if (b.Type == D3D_SIT_CBUFFER && b.BindPoint == 0) {
            D3D11_SHADER_BUFFER_DESC buffer = {};
            r->GetConstantBufferByName(b.Name)->GetDesc(&buffer);
            out.constantSize = buffer.Size;
            out.usesDeviceRegisters = !std::strcmp(b.Name, "BF2Ps1");
        }
    }
    for (UINT i = 0; i < desc.OutputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC p = {};
        if (SUCCEEDED(r->GetOutputParameterDesc(i, &p)) && p.SystemValueType == D3D_NAME_DEPTH) out.writesDepth = true;
    }
    for (const auto& t : textures) {
        uint32_t stage = t.second;
        for (const auto& s : samplers) {
            // D3DCompile names the two halves of a legacy sampler alike; the translator uses bf2_s<n> and bf2_t<n>
            std::string name = s.first;
            if (name.compare(0, 5, "bf2_s") == 0) name[4] = 't';
            if (name == t.first) stage = s.second;
        }
        out.slots.emplace_back(stage, t.second);
    }
}

const char* declUsage(BYTE usage)
{
    static const char* kNames[] = { "POSITION", "BLENDWEIGHT", "BLENDINDICES", "NORMAL", "PSIZE", "TEXCOORD",
                                    "TANGENT", "BINORMAL", "TESSFACTOR", "POSITIONT", "COLOR", "FOG", "DEPTH", "SAMPLE" };
    return usage < sizeof kNames / sizeof kNames[0] ? kNames[usage] : "TEXCOORD";
}

bool declFormat(BYTE type, bf2rhi::Format& out, uint32_t& bytes)
{
    using bf2rhi::Format;
    switch (type) {
    case D3DDECLTYPE_FLOAT1: out = Format::Float1; bytes = 4; return true;
    case D3DDECLTYPE_FLOAT2: out = Format::Float2; bytes = 8; return true;
    case D3DDECLTYPE_FLOAT3: out = Format::Float3; bytes = 12; return true;
    case D3DDECLTYPE_FLOAT4: out = Format::Float4; bytes = 16; return true;
    case D3DDECLTYPE_D3DCOLOR: out = Format::BGRA8Vertex; bytes = 4; return true;
    case D3DDECLTYPE_UBYTE4: out = Format::UByte4; bytes = 4; return true;
    case D3DDECLTYPE_UBYTE4N: out = Format::UByte4N; bytes = 4; return true;
    // [CHOSEN, not recovered] D3D11 has no signed normalised 10:10:10:2 vertex format, so DEC3N/UDEC3 are read as a placeholder
    // here and converted to four floats on the CPU together with the integer types (convertStream).
    case D3DDECLTYPE_DEC3N:
    case D3DDECLTYPE_UDEC3: out = Format::Float4; bytes = 4; return true;
    case D3DDECLTYPE_SHORT2: out = Format::Short2; bytes = 4; return true;
    case D3DDECLTYPE_SHORT4: out = Format::Short4; bytes = 8; return true;
    case D3DDECLTYPE_SHORT2N: out = Format::Short2N; bytes = 4; return true;
    case D3DDECLTYPE_SHORT4N: out = Format::Short4N; bytes = 8; return true;
    case D3DDECLTYPE_USHORT2N: out = Format::UShort2N; bytes = 4; return true;
    case D3DDECLTYPE_USHORT4N: out = Format::UShort4N; bytes = 8; return true;
    case D3DDECLTYPE_FLOAT16_2: out = Format::Half2; bytes = 4; return true;
    case D3DDECLTYPE_FLOAT16_4: out = Format::Half4; bytes = 8; return true;
    default: return false;
    }
}

std::vector<D3DVERTEXELEMENT9> fvfElements(DWORD fvf)
{
    std::vector<D3DVERTEXELEMENT9> out;
    WORD offset = 0;
    auto add = [&](BYTE type, BYTE usage, BYTE index, WORD size) {
        out.push_back({ 0, offset, type, D3DDECLMETHOD_DEFAULT, usage, index });
        offset = static_cast<WORD>(offset + size);
    };
    const DWORD position = fvf & D3DFVF_POSITION_MASK;
    if (position == D3DFVF_XYZRHW) add(D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITIONT, 0, 16);
    else if (position == D3DFVF_XYZW) add(D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITION, 0, 16);
    else if (position) {
        add(D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0, 12);
        if (position >= D3DFVF_XYZB1) { // blend weights
            const int betas = static_cast<int>((position - D3DFVF_XYZB1) / 2) + 1;
            offset = static_cast<WORD>(offset + betas * 4);
        }
    }
    if (fvf & D3DFVF_NORMAL) add(D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL, 0, 12);
    if (fvf & D3DFVF_PSIZE) add(D3DDECLTYPE_FLOAT1, D3DDECLUSAGE_PSIZE, 0, 4);
    if (fvf & D3DFVF_DIFFUSE) add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0, 4);
    if (fvf & D3DFVF_SPECULAR) add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1, 4);
    const DWORD count = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    for (DWORD i = 0; i < count; ++i) {
        static const BYTE kTypes[] = { D3DDECLTYPE_FLOAT2, D3DDECLTYPE_FLOAT3, D3DDECLTYPE_FLOAT4, D3DDECLTYPE_FLOAT1 };
        static const WORD kSizes[] = { 8, 12, 16, 4 };
        const DWORD kind = (fvf >> (16 + i * 2)) & 3;
        add(kTypes[kind], D3DDECLUSAGE_TEXCOORD, static_cast<BYTE>(i), kSizes[kind]);
    }
    return out;
}

uint32_t vertexCount(D3DPRIMITIVETYPE type, UINT primitives)
{
    switch (type) {
    case D3DPT_POINTLIST: return primitives;
    case D3DPT_LINELIST: return primitives * 2;
    case D3DPT_LINESTRIP: return primitives + 1;
    case D3DPT_TRIANGLELIST: return primitives * 3;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN: return primitives + 2;
    default: return 0;
    }
}

// The layout of the two constant buffers the layer itself fills for vertex shaders (slot b1).
struct VertexDraw { float halfPixel[2]; float pad[2]; float clip[6][4]; };

} // namespace

// ------------------------------------------------------------------------------------------------ shaders

VertexShader* Device::createVertex(const bf2fx::Bytes& code)
{
    D9_DEVICE_LOCK();
    VertexShader* v = new VertexShader;
    v->code = code;
    v->shader = gpuRef_->createShader(bf2rhi::Stage::Vertex, code.data(), code.size());
    std::string error;
    if (!v->shader || !bf2gfx11::vertexOutputs(code, v->outputs, error)) {
        log("vertex shader: %s %s", gpuRef_->lastError().c_str(), error.c_str());
        v->Release();
        return nullptr;
    }
    for (const bf2gfx11::Varying& o : v->outputs) {
        v->layout += o.semantic + std::to_string(o.index) + ":" + std::to_string(o.components) + ":" +
                     std::to_string(o.reg) + "." + std::to_string(o.firstComponent) + (o.alone ? "a;" : ";");
    }
    if (const ComPtr<ID3D11ShaderReflection> r = reflectShader(code)) {
        D3D11_SHADER_DESC desc = {};
        r->GetDesc(&desc);
        for (UINT i = 0; i < desc.InputParameters; ++i) {
            D3D11_SIGNATURE_PARAMETER_DESC p = {};
            r->GetInputParameterDesc(i, &p);
            if (p.SystemValueType == D3D_NAME_UNDEFINED)
                v->inputs.push_back({ p.SemanticName, p.SemanticIndex,
                                      p.ComponentType == D3D_REGISTER_COMPONENT_UINT32 || p.ComponentType == D3D_REGISTER_COMPONENT_SINT32 });
        }
    }
    v->constantSize = v->shader->bindings.constantSize[0];
    return v;
}

PixelShader* Device::createPixel(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source)
{
    D9_DEVICE_LOCK();
    PixelShader* p = new PixelShader;
    p->code = code;
    p->source = std::move(source);
    return p;
}

// The engine passes what its compile call returned. The layer's D3DXCompileShader returns DXBC with the source
// kept for pixel shaders, registered in compiledSources().
HRESULT Device::CreateVertexShader(const DWORD* function, IDirect3DVertexShader9** out)
{
    D9_DEVICE_LOCK();
    if (!function || !out) return D3DERR_INVALIDCALL;
    bf2fx::Bytes code;
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    if (!findCompiled(function, code, source)) {
        stub("IDirect3DDevice9::CreateVertexShader (D3D9 byte code)");
        return D3DERR_INVALIDCALL;
    }
    *out = createVertex(code);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreatePixelShader(const DWORD* function, IDirect3DPixelShader9** out)
{
    D9_DEVICE_LOCK();
    if (!function || !out) return D3DERR_INVALIDCALL;
    bf2fx::Bytes code;
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    if (!findCompiled(function, code, source) || !source) {
        stub("IDirect3DDevice9::CreatePixelShader (D3D9 byte code)");
        return D3DERR_INVALIDCALL;
    }
    *out = createPixel(code, source);
    return D3D_OK;
}

HRESULT Device::SetVertexShader(IDirect3DVertexShader9* shader)
{
    D9_DEVICE_LOCK();
    touch(state.vertexShader);
    if (state.vertexShader == static_cast<VertexShader*>(shader)) return D3D_OK;
    changed_ |= ChangedShaders;
    bindHeld(state.vertexShader, static_cast<VertexShader*>(shader));
    return D3D_OK;
}

HRESULT Device::GetVertexShader(IDirect3DVertexShader9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.vertexShader;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

HRESULT Device::SetPixelShader(IDirect3DPixelShader9* shader)
{
    D9_DEVICE_LOCK();
    touch(state.pixelShader);
    if (state.pixelShader == static_cast<PixelShader*>(shader)) return D3D_OK;
    changed_ |= ChangedShaders;
    bindHeld(state.pixelShader, static_cast<PixelShader*>(shader));
    return D3D_OK;
}

HRESULT Device::GetPixelShader(IDirect3DPixelShader9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.pixelShader;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ vertex input

HRESULT VertexDeclaration::GetDeclaration(D3DVERTEXELEMENT9* out, UINT* count)
{
    if (!count) return D3DERR_INVALIDCALL;
    *count = static_cast<UINT>(elements.size() + 1);
    if (out) {
        std::copy(elements.begin(), elements.end(), out);
        out[elements.size()] = D3DDECL_END();
    }
    return D3D_OK;
}

HRESULT VertexDeclaration::GetDevice(IDirect3DDevice9** out)
{
    device->AddRef();
    *out = device;
    return D3D_OK;
}

HRESULT Device::CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** out)
{
    D9_DEVICE_LOCK();
    if (!elements || !out) return D3DERR_INVALIDCALL;
    VertexDeclaration* d = new VertexDeclaration;
    d->device = home();
    for (; elements->Stream != 0xFF; ++elements) d->elements.push_back(*elements);
    if (std::getenv("BF2_DX_DECLLOG")) { // [TEMP]
        std::string text;
        char b[64];
        for (const D3DVERTEXELEMENT9& e : d->elements) { std::snprintf(b, sizeof b, " s%u+%u t%u u%u.%u", e.Stream, e.Offset, e.Type, e.Usage, e.UsageIndex); text += b; }
        std::fprintf(stderr, "[TEMP decl]%s\n", text.c_str());
    }
    *out = d;
    return D3D_OK;
}

HRESULT Device::SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration)
{
    D9_DEVICE_LOCK();
    touch(state.declaration);
    touch(state.fvf);
    if (state.declaration != static_cast<VertexDeclaration*>(declaration) || state.fvf) changed_ |= ChangedInput;
    bindHeld(state.declaration, static_cast<VertexDeclaration*>(declaration));
    state.fvf = 0;
    return D3D_OK;
}

HRESULT Device::GetVertexDeclaration(IDirect3DVertexDeclaration9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.declaration;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

// From here on, what is not a method of IDirect3DDevice9 runs under the lock that the method took.
VertexDeclaration* Device::declarationForFvf(DWORD fvf)
{
    auto& d = fvfDeclarations_[std::to_string(fvf)];
    if (!d) {
        d.reset(new VertexDeclaration);
        d->device = home();
        d->elements = fvfElements(fvf);
    }
    return d.get();
}

HRESULT Device::SetFVF(DWORD fvf)
{
    D9_DEVICE_LOCK();
    if (!fvf) return D3D_OK;
    touch(state.declaration);
    touch(state.fvf);
    changed_ |= ChangedInput;
    state.fvf = fvf;
    bindHeld(state.declaration, declarationForFvf(fvf));
    return D3D_OK;
}

bf2rhi::BufferRef Device::scratch(bf2rhi::BufferKind kind, const void* data, uint32_t size, uint32_t& offset)
{
    uint8_t* to = nullptr;
    const bf2rhi::BufferRef buffer = scratch(kind, size, offset, to);
    std::memcpy(to, data, size);
    return buffer;
}

bf2rhi::BufferRef Device::scratch(bf2rhi::BufferKind kind, uint32_t size, uint32_t& offset, uint8_t*& to)
{
    const int i = kind == bf2rhi::BufferKind::Vertex ? 0 : 1;
    uint32_t at = (scratchUsed_[i] + 15) & ~15u;
    bool discard = false;
    if (!scratch_[i] || at + size > scratchSize_[i]) {
        if (!scratch_[i] || size > scratchSize_[i]) {
            uint32_t want = i ? 1u << 20 : 4u << 20;
            while (want < size) want *= 2;
            scratch_[i] = gpuRef_->createBuffer(kind, want, true, nullptr);
            scratchSize_[i] = want;
        }
        at = 0;
        discard = true;
    }
    to = list_.updateBuffer(scratch_[i], at, size, discard || at == 0);
    scratchUsed_[i] = at + size;
    offset = at;
    return scratch_[i];
}

// ------------------------------------------------------------------------------------------------ pipeline state

const bf2rhi::SamplerRef& Device::samplerFor(const DWORD (&s)[14])
{
    SamplerSlot* slotCache = nullptr;
    if (!g_noSamplerFast) {
        const DWORD* const base = &state.sampler[0][0];
        const DWORD* const at = &s[0];
        if (at >= base && at < base + kStages * 14 && static_cast<size_t>(at - base) % 14 == 0) {
            slotCache = &samplerSlot_[static_cast<size_t>(at - base) / 14];
            if (slotCache->valid && std::memcmp(slotCache->key, s, sizeof s) == 0) return slotCache->ref;
        }
        uint64_t words[7], hash = 0;
        static_assert(sizeof words == sizeof s, "fourteen states");
        std::memcpy(words, s, sizeof words);
        for (const uint64_t w : words) hash = (hash ^ w) * 0x9E3779B97F4A7C15ull, hash ^= hash >> 29;
        SamplerSlot& known = samplerKnown_[hash >> 58];
        if (!known.valid || std::memcmp(known.key, s, sizeof s) != 0) {
            const bf2rhi::SamplerRef& made = samplerBuild(s, slotCache);
            if (!made) return made;
            std::memcpy(known.key, s, sizeof s);
            known.ref = made;
            known.valid = true;
        } else if (slotCache) {
            std::memcpy(slotCache->key, s, sizeof s);
            slotCache->ref = known.ref;
            slotCache->valid = true;
        }
        return known.ref;
    }
    return samplerBuild(s, slotCache);
}

const DWORD (&Device::samplerOf(uint32_t compareStages, uint32_t stage, const DWORD (&s)[14], DWORD (&plain)[14]))[14]
{
    if (!s[0] || (stage < 32 && (compareStages >> stage & 1))) return s;
    std::memcpy(plain, s, sizeof plain);
    plain[0] = 0;
    return plain;
}

// The part of samplerFor that needs no device lock: the string key, the map and the sampler creation. The translation of deferred draws calls it
// from the submit thread with the sampler state of its packet.
const bf2rhi::SamplerRef& Device::samplerBuild(const DWORD (&s)[14], SamplerSlot* slotCache)
{
    std::string key(reinterpret_cast<const char*>(s), sizeof s);
    static const bool noSamplerCache = std::getenv("BF2_DX_B_NOSAMPLERCACHE") != nullptr; // [TEMP bisect] sampler cache off
    if (noSamplerCache) samplers_.erase(key);
    auto& out = samplers_[key];
    if (out) {
        if (slotCache) { std::memcpy(slotCache->key, s, sizeof s); slotCache->ref = out; slotCache->valid = true; }
        return out;
    }
    bf2rhi::SamplerState d;
    auto filter = [](DWORD v) {
        if (v == D3DTEXF_ANISOTROPIC) return bf2rhi::Filter::Anisotropic;
        return v == D3DTEXF_LINEAR || v > D3DTEXF_ANISOTROPIC ? bf2rhi::Filter::Linear : bf2rhi::Filter::Point;
    };
    auto address = [](DWORD v) {
        switch (v) {
        case D3DTADDRESS_MIRROR: return bf2rhi::Address::Mirror;
        case D3DTADDRESS_CLAMP: return bf2rhi::Address::Clamp;
        case D3DTADDRESS_BORDER: return bf2rhi::Address::Border;
        case D3DTADDRESS_MIRRORONCE: return bf2rhi::Address::MirrorOnce;
        default: return bf2rhi::Address::Wrap;
        }
    };
    d.u = address(s[D3DSAMP_ADDRESSU]);
    d.v = address(s[D3DSAMP_ADDRESSV]);
    d.w = address(s[D3DSAMP_ADDRESSW]);
    d.min = filter(s[D3DSAMP_MINFILTER]);
    d.mag = filter(s[D3DSAMP_MAGFILTER]);
    d.mip = filter(s[D3DSAMP_MIPFILTER]);
    d.anisotropy = static_cast<uint8_t>(std::max<DWORD>(1, std::min<DWORD>(16, s[D3DSAMP_MAXANISOTROPY])));
    d.lodBias = asFloat(s[D3DSAMP_MIPMAPLODBIAS]);
    d.minLod = static_cast<float>(s[D3DSAMP_MAXMIPLEVEL]);
    d.noMips = s[D3DSAMP_MIPFILTER] == D3DTEXF_NONE;
    d.compare = s[0] != 0;
    static const bool forceMip0 = std::getenv("BF2_DX_FORCEMIP0") != nullptr;   // [TEMP] every sampler reads level 0 only (trunk test); RETIRE-WHEN: trunk mip fault closed
    if (forceMip0) d.noMips = true;
    const DWORD c = s[D3DSAMP_BORDERCOLOR];
    d.border[0] = ((c >> 16) & 255) / 255.0f;
    d.border[1] = ((c >> 8) & 255) / 255.0f;
    d.border[2] = (c & 255) / 255.0f;
    d.border[3] = (c >> 24) / 255.0f;
    out = gpuRef_->createSampler(d);
    if (slotCache && out) { std::memcpy(slotCache->key, s, sizeof s); slotCache->ref = out; slotCache->valid = true; }
    return out;
}

// samplerFor for the translation: the per-stage cache is keyed by the stage index, not by the address inside `state`.
bf2rhi::SamplerRef Device::samplerCached(uint32_t stage, const DWORD (&s)[14])
{
    SamplerSlot* slotCache = g_noSamplerFast || stage >= kStages ? nullptr : &samplerSlot_[stage];
    if (slotCache && slotCache->valid && std::memcmp(slotCache->key, s, sizeof s) == 0) return slotCache->ref;
    return samplerBuild(s, slotCache);
}

std::vector<std::string>& diagDraws(int slot)
{
    static std::vector<std::string> v[2];
    return v[slot];
}

static bool& dumpedFlag() { static bool f = false; return f; }
std::string& diagTechnique()
{
    static std::string name;
    return name;
}

unsigned& diagDrawIndex()
{
    static unsigned n = 0;
    return n;
}

bool diagEnabled() { return g_blackWatch; }

PerfStats g_perfStats;
const bool g_perfOn = std::getenv("BF2_DX_PERF") != nullptr && std::getenv("BF2_DX_NOPERF") == nullptr;

unsigned long long perfClock()
{
    // [CHOSEN, not recovered] 2026-12-23: the counters are OFF by default (about 11 000 clock reads per frame cost 0.4 ms on the draw thread, 20 % of it). BF2_DX_PERF=1 turns the
    // perf lines on; every perf time reads 0 otherwise, the counts stay. BF2_DX_NOPERF=1 still forces them off. Every DX11/DX12 FPS number before this change carries that cost, D3D9 does not.
#if defined(_M_X64)
    // [CHOSEN, not recovered] The sampler of 2026-12-23 put 70 % of the draw thread's ntdll time (about 20 % of the thread) into RtlQueryPerformanceCounter: this
    // function is called 20-30 times per draw. With an invariant TSC the time stamp counter is read instead (a few ns) and scaled to the units of
    // QueryPerformanceFrequency, so every caller keeps its numbers. BF2_DX_QPC=1 = the old clock (also used when the CPU has no invariant TSC).
    struct TscClock {
        bool usable = false;
        unsigned long long scale = 0;   // QPC ticks per TSC tick, 32.32 fixed point
        TscClock()
        {
            int info[4] = {};
            __cpuid(info, 0x80000000);
            if (static_cast<unsigned>(info[0]) < 0x80000007u) return;
            __cpuid(info, 0x80000007);
            if (!(info[3] & (1 << 8))) return;                    // invariant TSC
            if (std::getenv("BF2_DX_QPC") != nullptr) return;
            LARGE_INTEGER hz, q0, q1;
            QueryPerformanceFrequency(&hz);
            QueryPerformanceCounter(&q0);
            const unsigned long long t0 = __rdtsc();
            do { QueryPerformanceCounter(&q1); } while (q1.QuadPart - q0.QuadPart < hz.QuadPart / 100);   // 10 ms, once
            const unsigned long long t1 = __rdtsc();
            const unsigned long long dq = static_cast<unsigned long long>(q1.QuadPart - q0.QuadPart), dt = t1 - t0;
            if (!dt) return;
            unsigned long long hi, lo = _umul128(dq, 1ull << 32, &hi);   // dq << 32 (hi = 0 for a 10 ms span)
            (void)hi;
            scale = lo / dt;
            usable = scale != 0;
        }
    };
    static const TscClock clock;
    if (clock.usable) {
        unsigned long long high;
        const unsigned long long low = _umul128(__rdtsc(), clock.scale, &high);
        return (high << 32) | (low >> 32);
    }
#endif
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<unsigned long long>(t.QuadPart);
}

PixelShader::Linked* Device::linkPixel(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post)
{
    return linkPixelUnlocked(pixel, vertex, post);
}

PixelShader::Linked* Device::linkPixelUnlocked(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post)
{
    const unsigned alphaBits = post.alphaFunc & 15, fogBits = post.fog & 15;
    if (!pixel.samplersRead) {
        pixel.samplersRead = true;
        if (pixel.source) {
            PixelShader::Linked plain;
            describePixel(pixel.code, plain);
            pixel.samplers = plain.samplers;
            pixel.writesDepth = plain.writesDepth;
            for (const auto& s : pixel.samplers) pixel.samplerStages |= 1u << s.stage;
        }
    }
    const unsigned depthBits = post.depthStages & pixel.samplerStages;
    const bool turned = post.turnDepth && pixel.writesDepth;
    if (pixel.lastLinked && pixel.lastAlpha == alphaBits && pixel.lastFog == fogBits && pixel.lastDepth == depthBits && pixel.lastTurned == turned &&
        (pixel.lastVertex == vertex.serial || pixel.lastLayout == vertex.layout)) {
        pixel.lastVertex = vertex.serial;
        return pixel.lastLinked;
    }
    // one key per draw: build it in a reused buffer, not in fresh strings
    static thread_local std::string key;
    key.assign(vertex.layout);
    key += '|';
    key += static_cast<char>('0' + (post.alphaFunc & 15));
    key += ',';
    key += static_cast<char>('0' + (post.fog & 15));
    if (depthBits) { key += ','; key += std::to_string(depthBits); }
    if (turned) key += ",d";
    auto found = pixel.linked.find(key);
    if (found != pixel.linked.end()) {
        if (!found->second.shader) return nullptr;
        pixel.lastLinked = &found->second; pixel.lastLayout = vertex.layout; pixel.lastVertex = vertex.serial; pixel.lastAlpha = alphaBits; pixel.lastFog = fogBits; pixel.lastDepth = depthBits; pixel.lastTurned = turned;
        return &found->second;
    }
    PixelShader::Linked& out = pixel.linked[key];
    static const bool linkLog = std::getenv("BF2_DX_LINKLOG") != nullptr;   // one line per link: what the draw asked for and how long it took
    LARGE_INTEGER linkStarted = {};
    if (linkLog) QueryPerformanceCounter(&linkStarted);
    bf2fx::Bytes code;
    std::string error;
    bool made = false;
    bf2gfx11::PostProcess after = post;
    after.turnDepth = turned;
    if (depthBits) {
        // [CHOSEN, not recovered] A depth texture is bound where this shader reads: Direct3D 9 would compare (DepthSamplers.h).
        std::vector<bf2gfx11::StageSampler> depth;
        for (const auto& s : pixel.samplers) if (depthBits >> s.stage & 1) depth.push_back(s);
        made = bf2gfx11::linkPixelShader(*pixel.source, vertex.outputs, after, code, error, depth);
        if (made) {
            describePixel(code, out);
            // the other samplers must have kept their stages: the effect sets their textures by them
            for (const auto& s : out.samplers)
                for (const auto& before : pixel.samplers)
                    if (s.name == before.name && s.stage != before.stage) made = false;
            if (!made) { error = "a sampler moved"; out = PixelShader::Linked(); }
        }
        if (!made) log("shader link %s: its depth texture is read as it is, without the comparison: %s",
                       pixel.source->job.function.c_str(), error.c_str());
        error.clear();
    }
    if (!made && !bf2gfx11::linkPixelShader(*pixel.source, vertex.outputs, after, code, error)) {
        log("shader link %s: %s", pixel.source->job.function.c_str(), error.c_str());
        return nullptr;
    }
    out.shader = gpuRef_->createShader(bf2rhi::Stage::Pixel, code.data(), code.size());
    if (!made) describePixel(code, out);
    {   // [TEMP] BF2_DX_ROWMASK=1: which cb0 rows each linked pixel shader reads (input of the draw merge key); one line per link, RETIRE-WHEN the merge code uses it
        static const bool rowMask = std::getenv("BF2_DX_ROWMASK") != nullptr;
        if (rowMask) {
            std::string rowError;
            if (bf2gfx11::usedConstantRows(code, out.usedRows, out.rowsDynamic, rowError)) {
                uint32_t used = 0;
                for (const uint32_t w : out.usedRows) for (uint32_t b = 0; b < 32; ++b) used += (w >> b) & 1u;
                log("[TEMP rows] %s: cb0 %u rows (%u bytes), read %u%s", pixel.source->job.function.c_str(), out.constantSize / 16, out.constantSize, used, out.rowsDynamic ? ", dynamic index: all" : "");
            } else log("[TEMP rows] %s: %s", pixel.source->job.function.c_str(), rowError.c_str());
        }
    }
    if (out.constantSize > pixel.linkedConstantMax.load(std::memory_order_relaxed)) pixel.linkedConstantMax.store(out.constantSize, std::memory_order_relaxed);
    if (linkLog) {
        LARGE_INTEGER hz, ended;
        QueryPerformanceFrequency(&hz);
        QueryPerformanceCounter(&ended);
        log("link %s %s: alpha %u fog %u depth 0x%x of 0x%x, %.1f ms", pixel.source->job.function.c_str(), pixel.source->job.profile.c_str(), post.alphaFunc, post.fog,
            depthBits, pixel.samplerStages, (ended.QuadPart - linkStarted.QuadPart) * 1000.0 / static_cast<double>(hz.QuadPart));
    }
    if (!out.shader) return nullptr;
    pixel.lastLinked = &out; pixel.lastLayout = vertex.layout; pixel.lastVertex = vertex.serial; pixel.lastAlpha = alphaBits; pixel.lastFog = fogBits; pixel.lastDepth = depthBits; pixel.lastTurned = turned;
    return &out;
}

namespace {

bf2rhi::Compare compareOf(DWORD v) { return static_cast<bf2rhi::Compare>(v >= 1 && v <= 8 ? v - 1 : 7); }

bf2rhi::Blend blendOf(DWORD v)
{
    using B = bf2rhi::Blend;
    switch (v) {
    case D3DBLEND_ZERO: return B::Zero;
    case D3DBLEND_ONE: return B::One;
    case D3DBLEND_SRCCOLOR: return B::SrcColor;
    case D3DBLEND_INVSRCCOLOR: return B::InvSrcColor;
    case D3DBLEND_SRCALPHA: return B::SrcAlpha;
    case D3DBLEND_INVSRCALPHA: return B::InvSrcAlpha;
    case D3DBLEND_DESTALPHA: return B::DestAlpha;
    case D3DBLEND_INVDESTALPHA: return B::InvDestAlpha;
    case D3DBLEND_DESTCOLOR: return B::DestColor;
    case D3DBLEND_INVDESTCOLOR: return B::InvDestColor;
    case D3DBLEND_SRCALPHASAT: return B::SrcAlphaSat;
    case D3DBLEND_BLENDFACTOR: return B::Factor;
    case D3DBLEND_INVBLENDFACTOR: return B::InvFactor;
    default: return B::One;
    }
}

bf2rhi::StencilOp stencilOf(DWORD v)
{
    return static_cast<bf2rhi::StencilOp>(v >= 1 && v <= 8 ? v - 1 : 0);
}

// The pipeline of a draw. BF2_DX_LINKLOG=1 writes a line for each new one, with the time that this thread spent on it; "pipeline made in" is the driver's.
bf2rhi::PipelineRef pipelineFor(bf2rhi::PipelineCache& cache, bf2rhi::Device& gpu, const bf2rhi::PipelineDesc& d)
{
    static const bool timed = std::getenv("BF2_DX_LINKLOG") != nullptr;
    if (!timed) return cache.get(gpu, d);
    const size_t before = cache.size();
    LARGE_INTEGER hz, start, end;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&start);
    const bf2rhi::PipelineRef out = cache.get(gpu, d);
    QueryPerformanceCounter(&end);
    if (cache.size() != before) log("pipeline %.1f ms", (end.QuadPart - start.QuadPart) * 1000.0 / static_cast<double>(hz.QuadPart));
    return out;
}

template<class T> void append(std::string& key, const T& v)
{
    key.append(reinterpret_cast<const char*>(&v), sizeof v);
}

} // namespace

void Device::resetEmitted()
{
    if (!deferred_) noteAll();      // else the thread that translates is here, and draws are captured whole
    em().pipeline = em().stencil = em().blendFactor = em().viewport = em().scissor = false;
    em().pipelineRef.reset();
    for (auto& stage : em().constantsSet) for (bool& b : stage) b = false;
    em().constantsWritten[0] = em().constantsWritten[1] = 0;
    for (auto& b : em().streams) b.set = false;
    em().indices.set = false;
    resetEmittedTextures();
    for (int s = 0; s < 2; ++s)
        for (uint32_t i = 0; i < bf2rhi::MaxTextures; ++i) { em().samplersSet[s][i] = false; em().samplers[s][i].reset(); }
}

void Device::resetEmittedTextures()
{
    if (!deferred_) changedTextures_ = ~0u;
    for (int s = 0; s < 2; ++s)
        for (uint32_t i = 0; i < bf2rhi::MaxTextures; ++i) { em().texturesSet[s][i] = false; em().textures[s][i].reset(); }
}

void Device::emitPipeline(const bf2rhi::PipelineRef& pipeline)
{
    if (elide_ && em().pipeline && em().pipelineRef == pipeline) return;
    el().setPipeline(pipeline);
    em().pipeline = true;
    em().pipelineRef = pipeline;
}

void Device::emitStencilReference(uint8_t value)
{
    if (elide_ && em().stencil && em().stencilRef == value) return;
    el().setStencilReference(value);
    em().stencil = true;
    em().stencilRef = value;
}

void Device::emitBlendFactor(const float rgba[4])
{
    if (elide_ && em().blendFactor && !std::memcmp(em().factor, rgba, sizeof em().factor)) return;
    el().setBlendFactor(rgba);
    em().blendFactor = true;
    std::memcpy(em().factor, rgba, sizeof em().factor);
}

void Device::emitViewport(const bf2rhi::Viewport& viewport)
{
    if (elide_ && em().viewport && !std::memcmp(&em().viewportValue, &viewport, sizeof viewport)) return;
    el().setViewport(viewport);
    em().viewport = true;
    em().viewportValue = viewport;
}

void Device::emitScissor(const bf2rhi::Rect& rect)
{
    if (elide_ && em().scissor && !std::memcmp(&em().scissorValue, &rect, sizeof rect)) return;
    el().setScissor(rect);
    em().scissor = true;
    em().scissorValue = rect;
}

void Device::emitConstants(bf2rhi::Stage stage, uint32_t slot, const void* data, uint32_t size)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (slot >= bf2rhi::MaxConstantSlots) { el().setConstants(stage, slot, data, size); return; }
    std::vector<uint8_t>& last = em().constants[s][slot];
    if (elide_ && em().constantsSet[s][slot] && last.size() == size && !std::memcmp(last.data(), data, size)) return;
    el().setConstants(stage, slot, data, size);
    last.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    em().constantsSet[s][slot] = true;
    if (!slot) em().constantsWritten[s] = 0;
}

// The constants an effect wrote for its shader. They are known by the number of that write, without comparing and keeping them.
void Device::emitEffectBlock(bf2rhi::Stage stage, const std::vector<uint8_t>& block, uint64_t written)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (!written) { emitConstants(stage, 0, block.data(), static_cast<uint32_t>(block.size())); return; }
    if (elide_ && em().constantsWritten[s] == written) return;
    el().setConstants(stage, 0, block.data(), static_cast<uint32_t>(block.size()));
    em().constantsWritten[s] = written;
    em().constantsSet[s][0] = false;
}

void Device::emitTexture(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::TextureRef& texture)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (slot >= bf2rhi::MaxTextures) { el().setTexture(stage, slot, texture); return; }
    if (elide_ && em().texturesSet[s][slot] && em().textures[s][slot] == texture) return;
    el().setTexture(stage, slot, texture);
    em().texturesSet[s][slot] = true;
    em().textures[s][slot] = texture;
}

void Device::emitSampler(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::SamplerRef& sampler)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (slot >= bf2rhi::MaxTextures) { el().setSampler(stage, slot, sampler); return; }
    if (elide_ && em().samplersSet[s][slot] && em().samplers[s][slot] == sampler) return;
    el().setSampler(stage, slot, sampler);
    em().samplersSet[s][slot] = true;
    em().samplers[s][slot] = sampler;
}

uint32_t Device::targetsWithoutAlpha() const
{
    uint32_t mask = 0;
    for (uint32_t i = 0; i < 4; ++i)
        if (targets_[i].image && targets_[i].image->d3dFormat == D3DFMT_X8R8G8B8) mask |= 1u << i;
    return mask;
}

// [CHOSEN, not recovered] Leaves and fences with soft edges. Where a program has written 'ATOC' to D3DRS_ADAPTIVETESS_Y, a Direct3D 9 driver of NVIDIA
// makes the alpha test into coverage: the alpha says how many samples of a pixel the leaf takes, and none is thrown away for being below the reference.
// Without the alpha test that state does nothing. AMD's word is 'A2M1' in D3DRS_POINTSIZE. The HUD and the last passes know one sample only.
// BF2_DX_A2C=0 leaves the test, and Direct3D::CheckDeviceFormat says that there is no such thing.
bool Device::alphaCovers(const DWORD (&rs)[256], const bf2rhi::PassDesc& pass)
{
    if (!knowsAlphaCoverage()) return false;
    const bool asked = (rs[D3DRS_ADAPTIVETESS_Y] == kAtoc && rs[D3DRS_ALPHATESTENABLE]) || rs[D3DRS_POINTSIZE] == MAKEFOURCC('A', '2', 'M', '1');
    return asked && pass.colorCount && pass.color[0].texture && pass.color[0].texture->samples > 1 && (pass.depth || rs[D3DRS_MULTISAMPLEANTIALIAS]);
}

// The pipeline of a draw, for prepareDraw and translateDraw. Empty when the graphics card refuses it.
const bf2rhi::PipelineRef& Device::drawPipeline(const DWORD (&rs)[256], const bf2rhi::PassDesc& pass, D3DPRIMITIVETYPE type, const VertexShader& vs,
                                                const PixelShader::Linked& linked, uint64_t layout, const std::vector<bf2rhi::VertexElement>& elements,
                                                const UINT (&frequency)[kStreams], uint32_t x8Mask)
{
    static const D3DRENDERSTATETYPE kPipelineStates[] = {       // every state the description below reads
        D3DRS_FILLMODE, D3DRS_CULLMODE, D3DRS_SCISSORTESTENABLE, D3DRS_DEPTHBIAS, D3DRS_SLOPESCALEDEPTHBIAS,
        D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_STENCILENABLE, D3DRS_STENCILMASK, D3DRS_STENCILWRITEMASK,
        D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS, D3DRS_STENCILFUNC, D3DRS_TWOSIDEDSTENCILMODE,
        D3DRS_CCW_STENCILFAIL, D3DRS_CCW_STENCILZFAIL, D3DRS_CCW_STENCILPASS, D3DRS_CCW_STENCILFUNC,
        D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_SEPARATEALPHABLENDENABLE,
        D3DRS_SRCBLENDALPHA, D3DRS_DESTBLENDALPHA, D3DRS_BLENDOPALPHA,
        D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3,
        D3DRS_MULTISAMPLEMASK, D3DRS_MULTISAMPLEANTIALIAS };
    PipelineInputs in;
    std::memset(&in, 0, sizeof in);
    static_assert(sizeof kPipelineStates / sizeof kPipelineStates[0] < sizeof in.render / sizeof in.render[0], "room for every state and the coverage");
    const bf2rhi::TextureRef& depth = pass.depth;
    in.vertex = vs.shader->id;
    in.pixel = linked.shader ? linked.shader->id : 0;
    in.layout = layout;
    std::memcpy(in.frequency, frequency, sizeof in.frequency);
    for (size_t i = 0; i < sizeof kPipelineStates / sizeof kPipelineStates[0]; ++i) in.render[i] = rs[kPipelineStates[i]];
    const bool covers = alphaCovers(rs, pass);
    in.render[sizeof kPipelineStates / sizeof kPipelineStates[0]] = covers;
    for (uint32_t i = 0; i < pass.colorCount; ++i)
        if (pass.color[i].texture) in.color[i] = 1 + static_cast<uint32_t>(pass.color[i].texture->format);
    if (depth) in.depth = 1 + static_cast<uint32_t>(depth->format);
    in.samples = pass.colorCount && pass.color[0].texture ? pass.color[0].texture->samples : depth ? depth->samples : 1;
    in.type = static_cast<uint32_t>(type);
    in.x8Mask = x8Mask;

    if (lastSlot_ && lastSlot_->pipeline && !std::memcmp(&lastSlot_->in, &in, sizeof in)) return lastSlot_->pipeline;   // draws come sorted by shader
    uint64_t words[sizeof in / 8], hash = 0;
    std::memcpy(words, &in, sizeof in);
    for (const uint64_t word : words) {
        hash = (hash ^ word) * 0x9E3779B97F4A7C15ull;
        hash ^= hash >> 32;
    }
    if (pipelineSlots_.empty()) pipelineSlots_.resize(1024);
    PipelineSlot& slot = pipelineSlots_[hash & (pipelineSlots_.size() - 1)];
    if (g_noPipeCache) { pipelines_.clear(); slot.pipeline.reset(); }
    lastSlot_ = g_noPipeCache ? nullptr : &slot;
    if (slot.pipeline && !std::memcmp(&slot.in, &in, sizeof in)) return slot.pipeline;

    bf2rhi::PipelineDesc d;
    d.vertex = vs.shader;
    d.pixel = linked.shader;
    d.topology = type == D3DPT_POINTLIST ? bf2rhi::Topology::PointList
               : type == D3DPT_LINELIST ? bf2rhi::Topology::LineList
               : type == D3DPT_LINESTRIP ? bf2rhi::Topology::LineStrip
               : type == D3DPT_TRIANGLESTRIP ? bf2rhi::Topology::TriangleStrip : bf2rhi::Topology::TriangleList;
    d.elements = elements;
    if (frequency[0] & D3DSTREAMSOURCE_INDEXEDDATA)
        for (bf2rhi::VertexElement& e : d.elements)
            if (e.stream < kStreams && (frequency[e.stream] & D3DSTREAMSOURCE_INSTANCEDATA))
                e.instanceStep = std::max(1u, frequency[e.stream] & 0x3FFFFFFFu);
    d.raster.fill = rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? bf2rhi::Fill::Wireframe : bf2rhi::Fill::Solid;
    // D3D9 names the winding to discard; here clockwise is front.
    d.raster.cull = rs[D3DRS_CULLMODE] == D3DCULL_CCW ? bf2rhi::Cull::Back
                  : rs[D3DRS_CULLMODE] == D3DCULL_CW ? bf2rhi::Cull::Front : bf2rhi::Cull::None;
    d.raster.scissor = rs[D3DRS_SCISSORTESTENABLE] != 0;
    if (!(depth && bf2rhi::formatIsReversedDepth(depth->format) && bf2depth::biasMeansNothing())) {
        d.raster.depthBias = asFloat(rs[D3DRS_DEPTHBIAS]);
        d.raster.slopeBias = asFloat(rs[D3DRS_SLOPESCALEDEPTHBIAS]);
    }

    d.depth.test = depth && rs[D3DRS_ZENABLE] != 0;
    d.depth.write = d.depth.test && rs[D3DRS_ZWRITEENABLE] != 0;
    d.depth.compare = compareOf(rs[D3DRS_ZFUNC]);
    d.depth.stencil = depth && rs[D3DRS_STENCILENABLE] != 0 && bf2rhi::formatHasStencil(depth->format);
    d.depth.readMask = static_cast<uint8_t>(rs[D3DRS_STENCILMASK]);
    d.depth.writeMask = static_cast<uint8_t>(rs[D3DRS_STENCILWRITEMASK]);
    d.depth.front = { stencilOf(rs[D3DRS_STENCILFAIL]), stencilOf(rs[D3DRS_STENCILZFAIL]),
                      stencilOf(rs[D3DRS_STENCILPASS]), compareOf(rs[D3DRS_STENCILFUNC]) };
    d.depth.back = d.depth.front;
    if (rs[D3DRS_TWOSIDEDSTENCILMODE])
        d.depth.back = { stencilOf(rs[D3DRS_CCW_STENCILFAIL]), stencilOf(rs[D3DRS_CCW_STENCILZFAIL]),
                         stencilOf(rs[D3DRS_CCW_STENCILPASS]), compareOf(rs[D3DRS_CCW_STENCILFUNC]) };

    d.blend.enable = rs[D3DRS_ALPHABLENDENABLE] != 0;
    if (d.blend.enable) {
        d.blend.src = blendOf(rs[D3DRS_SRCBLEND]);
        d.blend.dst = blendOf(rs[D3DRS_DESTBLEND]);
        d.blend.op = static_cast<bf2rhi::BlendOp>(rs[D3DRS_BLENDOP] >= 1 && rs[D3DRS_BLENDOP] <= 5
                                                      ? rs[D3DRS_BLENDOP] - 1 : 0);
        const bool separate = rs[D3DRS_SEPARATEALPHABLENDENABLE] != 0;
        d.blend.srcAlpha = separate ? blendOf(rs[D3DRS_SRCBLENDALPHA]) : d.blend.src;
        d.blend.dstAlpha = separate ? blendOf(rs[D3DRS_DESTBLENDALPHA]) : d.blend.dst;
        d.blend.opAlpha = separate && rs[D3DRS_BLENDOPALPHA] >= 1 && rs[D3DRS_BLENDOPALPHA] <= 5
                              ? static_cast<bf2rhi::BlendOp>(rs[D3DRS_BLENDOPALPHA] - 1) : d.blend.op;
    }
    const DWORD writes[4] = { rs[D3DRS_COLORWRITEENABLE], rs[D3DRS_COLORWRITEENABLE1], rs[D3DRS_COLORWRITEENABLE2],
                              rs[D3DRS_COLORWRITEENABLE3] };
    for (int i = 0; i < 4; ++i) {
        d.blend.writeMask[i] = static_cast<uint8_t>(writes[i] & 15);
        // an X8 target keeps alpha 1, so blending with destination alpha behaves as on D3D9
        if ((x8Mask >> i) & 1) d.blend.writeMask[i] &= 7;
    }

    for (uint32_t i = 0; i < pass.colorCount; ++i)
        if (pass.color[i].texture) d.colorFormats[i] = pass.color[i].texture->format;
    d.blend.alphaToCoverage = covers;
    if (depth) d.depthFormat = depth->format;
    d.samples = in.samples;
    if (d.samples > 1) d.sampleMask = rs[D3DRS_MULTISAMPLEMASK];
    // The HUD, the menus and the last full-screen passes are drawn so (BF2Render.cpp): their edges run through pixel centres, and with the usual
    // samples the first row and column of the screen would be covered by half.
    if (d.samples > 1 && !depth && !rs[D3DRS_MULTISAMPLEANTIALIAS]) {
        d.raster.pixelCentre = true;
    }
    slot.pipeline = pipelineFor(pipelines_, *gpuRef_, d);
    slot.in = in;
    return slot.pipeline;
}

// Records everything a draw needs except the vertex data: pipeline, constants, textures and targets.
// The constants of a draw: the block an effect made for the shader, else the registers of the device.
void Device::emitDrawConstants(VertexShader* vs, PixelShader* ps, const PixelShader::Linked* linked)
{
    if (vs->constantSize) {
        if (const std::vector<uint8_t>* block = effectBlock(vs, vs->effectConstants, vs->constants)) {
            emitEffectBlock(bf2rhi::Stage::Vertex, *block, block == &vs->constants ? vs->constantsWritten : 0);
        } else {
            emitConstants(bf2rhi::Stage::Vertex, 0, state.vertexF,
                               std::min<uint32_t>(vs->constantSize, sizeof state.vertexF));
        }
    }
    if (linked->constantSize) {
        if (linked->usesDeviceRegisters) {
            emitConstants(bf2rhi::Stage::Pixel, 0, state.pixelF, 8 * 16);
        } else if (const std::vector<uint8_t>* block = effectBlock(ps, ps->effectConstants, ps->constants)) {
            emitEffectBlock(bf2rhi::Stage::Pixel, *block, block == &ps->constants ? ps->constantsWritten : 0);
        } else {
            emitConstants(bf2rhi::Stage::Pixel, 0, state.pixelF,
                               std::min<uint32_t>(linked->constantSize, sizeof state.pixelF));
        }
    }
}

// What a vertex shader that gives its corners on the screen has to know of the pass (Sm5Link.h, DepthUse::Screen).
void Device::emitVertexTarget(const VertexShader& vs, const bf2rhi::PassDesc& pass)
{
    if (!(vs.shader->bindings.constants & 2)) return;
    const bf2gfx11::VertexTarget target = { pass.depth && bf2rhi::formatIsReversedDepth(pass.depth->format) ? 1.0f : 0.0f, {} };
    emitConstants(bf2rhi::Stage::Vertex, 1, &target, sizeof target);
}

// The textures and samplers of the stages in the mask, among those the shaders read. One that is a target of the pass cannot be read at the same time and
// reads as zero.
void Device::emitDrawTextures(const PixelShader::Linked* linked, uint32_t stages, const bf2rhi::PassDesc& pass)
{
    static const bf2rhi::TextureRef none;     // references: a copy of one counts it up and down, for every texture of every draw
    auto readable = [&pass](const bf2rhi::TextureRef& t) -> const bf2rhi::TextureRef& {
        if (g_noReadable) return t;
        for (uint32_t i = 0; i < pass.colorCount; ++i)
            if (t && pass.color[i].texture == t) return none;
        return t == pass.depth && !pass.depthReadOnly ? none : t;
    };
    auto bind = [this, &readable](bf2rhi::Stage stage, uint32_t slot, uint32_t d3dStage) {
        BaseTexture* t = fromInterface(state.textures[d3dStage]);
        if (g_mipLog && t && t->image->texture && !t->image->mipLogged) {   // [TEMP] BF2_DX_MIPLOG
            t->image->mipLogged = true;
            const Image& im = *t->image;
            const uint32_t total = im.faces * im.levels;
            const uint64_t full = total >= 64 ? ~0ull : (1ull << total) - 1;
            std::fprintf(stderr, "[TEMP mip] image %p fmt %u %ux%u levels %u faces %u usage 0x%lx uploaded mask 0x%llx of 0x%llx%s\n",
                         static_cast<const void*>(&im), unsigned(im.d3dFormat), unsigned(im.data.empty() ? 0 : im.data[0].width),
                         unsigned(im.data.empty() ? 0 : im.data[0].height), unsigned(im.levels), unsigned(im.faces),
                         static_cast<unsigned long>(im.usage), static_cast<unsigned long long>(im.uploadedMask),
                         static_cast<unsigned long long>(full), im.uploadedMask == full ? "" : "  MISSING LEVELS");
        }
        emitTexture(stage, slot, t && t->image->texture ? readable(t->image->texture) : none);
        DWORD plain[14];
        emitSampler(stage, slot, samplerFor(samplerOf(0, d3dStage, state.sampler[d3dStage], plain)));
    };
    for (const auto& s : linked->slots) {
        if (s.first >= 16 || !(stages >> s.first & 1)) continue;
        BaseTexture* t = fromInterface(state.textures[s.first]);
        emitTexture(bf2rhi::Stage::Pixel, s.second,
                         readable(t && t->image->texture ? t->image->texture : black_));
        DWORD plain[14];
        emitSampler(bf2rhi::Stage::Pixel, s.first, samplerFor(samplerOf(linked->compareStages, s.first, state.sampler[s.first], plain)));
    }
    if (stages >> kVertexStage0 & 15)
        for (uint32_t i = 0; i < 4; ++i)
            if (state.textures[kVertexStage0 + i] && (stages >> (kVertexStage0 + i) & 1)) bind(bf2rhi::Stage::Vertex, i, kVertexStage0 + i);
}

bool Device::prepareDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, DWORD fvf)
{
    if (g_threadLog) {
        static std::set<unsigned long> threads;
        const unsigned long id = GetCurrentThreadId();
        if (threads.insert(id).second) std::fprintf(stderr, "[TEMP dx thread] draw from thread %lu (frame %u)\n", id, perfStats().frames);
    }
    if (g_skipDraws) {
        const unsigned index = diagDrawIndex()++;
        if (index >= g_skipFrom && index <= g_skipTo) return false;
    }
    PerfStats& perf = perfStats();
    const unsigned long long started = perfNow();
    ++perf.draws;

    if (g_targetLog && targets_[0].image && !targets_[0].image->data.empty()) {
        const Level& l = targets_[0].image->data[targets_[0].level];
        char key[64];
        std::snprintf(key, sizeof key, "RT_fmt%u_%ux%u", unsigned(targets_[0].image->d3dFormat), unsigned(l.width), unsigned(l.height));
        ++perf.techniques[key];
    }
    struct Done {
        PerfStats& p; unsigned long long t;
        ~Done() { p.prepare += perfNow() - t; }
    } done{ perf, started };
    size_t keptAt = 0;
    if (!deferred_) {       // a new list starts from nothing, and the draw after it is worked out whole
        if (chunkDraws_ && ++chunkCount_ >= chunkDraws_ && !list_.empty() && !activeChildren()) enqueue(false, 0);   // see chunkDraws_
        sendAhead(aheadDraws_);
        ++drawsSinceSent_;
        if (!changed_ && kept_.linked && kept_.type == type && kept_.declaration == declaration && list_.inPass() && !(changedTextures_ && kept_.passReadsTextures)) {
            ++perf.kept;
            emitDrawConstants(kept_.vs, kept_.ps, kept_.linked);
            if (changedTextures_) {
                emitDrawTextures(kept_.linked, changedTextures_, pass_);
                changedTextures_ = 0;
            }
            if (!g_keptCheck) return true;
            keptAt = list_.data().size();
        }
    }
    kept_.linked = nullptr;
    if (!declaration || !targets_[0].image) { ++perf.dropTarget; return false; }
    if (msaaMismatch("draw")) { ++perf.dropTarget; return false; }
    const DWORD (&rs)[256] = state.render;

    VertexShader* vs = state.vertexShader;
    if (!vs) vs = fixedVertex(*declaration);
    PixelShader* ps = state.pixelShader;
    if (!ps) ps = fixedPixel();
    if (!vs || !ps) { ++perf.dropShader; return false; }

    if (g_traceStates) {   // [TEMP dx alpha] one line per distinct alpha/blend/depth state combination, RETIRE-WHEN RW-undergrowth-dx11
        static std::set<unsigned long long> seen;
        const unsigned long long key = (rs[D3DRS_ALPHATESTENABLE] ? 1ull : 0) | (unsigned long long(rs[D3DRS_ALPHAFUNC] & 15) << 1) |
                                       (unsigned long long(rs[D3DRS_ALPHAREF] & 255) << 5) | (rs[D3DRS_ALPHABLENDENABLE] ? 1ull << 13 : 0) |
                                       (rs[D3DRS_ZENABLE] ? 1ull << 14 : 0) | (rs[D3DRS_ZWRITEENABLE] ? 1ull << 15 : 0) |
                                       (unsigned long long(rs[D3DRS_CULLMODE] & 3) << 16);
        if (seen.insert(key).second)
            std::fprintf(stderr, "[TEMP dx alpha] atest %lu func %lu ref %lu | blend %lu src %lu dst %lu | z %lu zw %lu | cull %lu\n",
                         rs[D3DRS_ALPHATESTENABLE], rs[D3DRS_ALPHAFUNC], rs[D3DRS_ALPHAREF], rs[D3DRS_ALPHABLENDENABLE],
                         rs[D3DRS_SRCBLEND], rs[D3DRS_DESTBLEND], rs[D3DRS_ZENABLE], rs[D3DRS_ZWRITEENABLE], rs[D3DRS_CULLMODE]);
    }
    const bf2rhi::PassDesc pass = drawPass();
    // The picture in which a stencil and the depth are asked for together for the first time (Image::other) goes without what is drawn by that stencil.
    if (rs[D3DRS_STENCILENABLE] && rs[D3DRS_STENCILFUNC] != D3DCMP_ALWAYS && pass.depth && pass.depth->format == bf2rhi::Format::ReversedDepth) return false;
    bf2gfx11::PostProcess post;
    if (rs[D3DRS_ALPHATESTENABLE] && rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS && !alphaCovers(rs, pass)) post.alphaFunc = rs[D3DRS_ALPHAFUNC];
    // D3D9 does not fog the output of a ps_3_0 shader
    const bool sm3 = ps->source && ps->source->job.profile.compare(0, 4, "ps_3") == 0;
    if (rs[D3DRS_FOGENABLE] && !sm3) {
        const DWORD table = rs[D3DRS_FOGTABLEMODE];
        post.fog = table == D3DFOG_LINEAR ? 2 : table == D3DFOG_EXP ? 3 : table == D3DFOG_EXP2 ? 4 : 1;
    }
    for (uint32_t i = 0; i < kVertexStage0; ++i) post.depthStages |= state.sampler[i][0] << i;
    post.turnDepth = pass.depth && bf2rhi::formatIsReversedDepth(pass.depth->format);
    if (deferred_) return captureDraw(type, declaration, vs, ps, post);
    const unsigned long long linkStart = perfNow();
    PixelShader::Linked* linked = linkPixel(*ps, *vs, post);
    perf.link += perfNow() - linkStart;
    if (!linked) { ++perf.dropLink; return false; }

    usePass(pass);

    // pipeline
    const ElementPlan& plan = planFor(*vs, *declaration);
    if (planSerial_ != plan.serial) changedStreams_ |= kept_.converted | plan.convertedStreams;     // the copy or the buffer itself, as this plan wants it
    converted_ = plan.converted;
    planSerial_ = plan.serial;
    for (uint32_t s = 0; s < kStreams; ++s) convertedStride_[s] = state.streamStride[s] + plan.extra[s];
    if (g_traceStates) {   // [TEMP dx alpha] distinct vertex input layouts: semantic/index:format@stream+offset (stride), RETIRE-WHEN RW-undergrowth-dx11
        std::string text;
        for (const bf2rhi::VertexElement& e : plan.elements) {
            char one[96];
            std::snprintf(one, sizeof one, " %s%u:%d@%u+%u", e.semantic, e.semanticIndex, static_cast<int>(e.format), e.stream, e.offset);
            text += one;
        }
        static std::set<std::string> layouts;
        if (layouts.insert(text).second) std::fprintf(stderr, "[TEMP dx alpha] layout (missing %u):%s | stride0 %u\n", plan.missing, text.c_str(), state.streamStride[0]);
    }

    const unsigned long long pipelineStart = perfNow();
    const bf2rhi::PipelineRef& pipeline = drawPipeline(rs, pass, type, *vs, *linked, plan.serial, plan.elements, state.streamFrequency, targetsWithoutAlpha());
    perf.pipeline += perfNow() - pipelineStart;
    if (!pipeline) {
        log("pipeline: %s", gpuRef_->lastError().c_str());
        ++perf.dropPipeline;
        return false;
    }
    emitPipeline(pipeline);
    emitStencilReference(static_cast<uint8_t>(rs[D3DRS_STENCILREF]));
    const DWORD bf = rs[D3DRS_BLENDFACTOR];
    const float factor[4] = { ((bf >> 16) & 255) / 255.0f, ((bf >> 8) & 255) / 255.0f, (bf & 255) / 255.0f,
                              (bf >> 24) / 255.0f };
    emitBlendFactor(factor);
    if (plan.missing) bindStreamBuffer(kStreams, zeros_, 0, 0);

    // viewport: D3D9 places pixel centres on whole coordinates, half a pixel up and left of D3D11
    const D3DVIEWPORT9& v = state.viewport;
    bf2rhi::Viewport viewport;
    viewport.x = v.X + 0.5f;
    viewport.y = v.Y + 0.5f;
    viewport.width = static_cast<float>(v.Width);
    viewport.height = static_cast<float>(v.Height);
    viewport.minDepth = v.MinZ;
    viewport.maxDepth = v.MaxZ;
    emitViewport(viewport);
    if (rs[D3DRS_SCISSORTESTENABLE])
        emitScissor({ state.scissor.left, state.scissor.top, state.scissor.right, state.scissor.bottom });

    emitDrawConstants(vs, ps, linked);
    emitVertexTarget(*vs, pass);
    if (!post.none()) {
        const DWORD c = rs[D3DRS_FOGCOLOR];
        bf2gfx11::PostConstants p = {};
        p.fogColor[0] = ((c >> 16) & 255) / 255.0f;
        p.fogColor[1] = ((c >> 8) & 255) / 255.0f;
        p.fogColor[2] = (c & 255) / 255.0f;
        p.alphaRef = static_cast<float>(rs[D3DRS_ALPHAREF] & 255);
        p.fogStart = asFloat(rs[D3DRS_FOGSTART]);
        p.fogEnd = asFloat(rs[D3DRS_FOGEND]);
        p.fogDensity = asFloat(rs[D3DRS_FOGDENSITY]);
        emitConstants(bf2rhi::Stage::Pixel, 1, &p, sizeof p);
    }

    emitDrawTextures(linked, ~0u, pass);

    // What the next draw may keep. A shader the layer makes for a missing one hangs on many more states than are noted.
    kept_.converted = plan.convertedStreams;
    if (!g_keptOff && !g_blackWatch && state.vertexShader && state.pixelShader) {
        kept_.vs = vs;
        kept_.ps = ps;
        kept_.linked = linked;
        kept_.declaration = declaration;
        kept_.type = type;
        // as drawPass(): only a pass that writes no depth, over a depth buffer that shaders can read, looks at the textures
        kept_.passReadsTextures = pass.depth && pass.depth->samples <= 1 && (pass.depth->usage & bf2rhi::UsageSampled) &&
                                  !rs[D3DRS_ZWRITEENABLE] && !(rs[D3DRS_STENCILENABLE] && rs[D3DRS_STENCILWRITEMASK]);
        changed_ = 0;
        changedTextures_ = 0;
    }
    if (keptAt) keptChecked(keptAt, list_.data().size(), "the draw");
    if (diagEnabled()) {   // [TEMP] what this draw binds: shaders, textures (null = black), constant blocks, vertex buffer cache state
        std::string line;
        char b[160];
        std::snprintf(b, sizeof b, "draw %u vs %p ps %p", unsigned(diagDraws(0).size()), static_cast<void*>(vs), static_cast<void*>(ps));
        line += b;
        for (const auto& s : linked->slots) {
            BaseTexture* t = fromInterface(state.textures[s.first]);
            const bool ok = t && t->image->texture;
            std::snprintf(b, sizeof b, " t%u=%s(%p)", unsigned(s.first), ok ? "ok" : (t ? "NOGPU" : "NULL"), t ? static_cast<const void*>(t->image.get()) : nullptr);   // image pointer = the [TEMP mip] line's "image"
            line += b;
        }
        auto zeros = [](const uint8_t* p, size_t n) { size_t z = 0; for (size_t i = 0; i + 3 < n; i += 4) { float f; std::memcpy(&f, p + i, 4); if (f == 0.0f) ++z; } return z; };
        const uint8_t* vc = vs->effectConstants ? vs->constants.data() : reinterpret_cast<const uint8_t*>(state.vertexF);
        const size_t vn = vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF);
        const uint8_t* pc = linked->usesDeviceRegisters ? reinterpret_cast<const uint8_t*>(state.pixelF) : (ps->effectConstants ? ps->constants.data() : reinterpret_cast<const uint8_t*>(state.pixelF));
        const size_t pn = linked->usesDeviceRegisters ? 8 * 16 : (ps->effectConstants ? ps->constants.size() : std::min<size_t>(linked->constantSize, sizeof state.pixelF));
        line += " tech=" + diagTechnique();
        { std::string d = " decl="; for (const auto& e : declaration->elements) d += std::to_string(e.Type) + "/" + std::to_string(e.Usage) + "/" + std::to_string(e.UsageIndex) + " "; line += d; }
        {   // [TEMP] BF2_DX_CONSTDUMP=<technique substring>: all constants of the first 4 draws of each matching technique
            static const char* const want = std::getenv("BF2_DX_CONSTDUMP");
            static std::map<std::string, int> shown;
            // '#N' = every distinct vertex shader whose constant block holds N float4 (first 3 draws each), else a technique substring
            const bool byCount = want && want[0] == '#';
            if (want && want[0] == '*') {   // one line per distinct vertex shader: technique and constant block size
                static std::set<const void*> listed;
                if (listed.insert(vs).second) {
                    std::string t = "[CONSTLIST] tech=" + diagTechnique() + " vsVec4=" + std::to_string((vs->effectConstants ? vs->constants.size() : vs->constantSize) / 16) +
                                    " psVec4=" + std::to_string((ps->effectConstants ? ps->constants.size() : 0) / 16) + " decl=";
                    for (const auto& e : declaration->elements) t += std::to_string(e.Type) + "/" + std::to_string(e.Usage) + "/" + std::to_string(e.UsageIndex) + " ";
                    std::fprintf(stderr, "%s\n", t.c_str());
                }
            }
            static std::map<const void*, int> shownVs;
            const size_t vecs = (vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF)) / 16;
            bool byValue = false;   // '@r,g,b': first 3 draws per vertex shader whose constants hold a vec4 close to (r,g,b)
            if (want && want[0] == '@') {
                float k[3] = {};
                std::sscanf(want + 1, "%f,%f,%f", &k[0], &k[1], &k[2]);
                const uint8_t* vc0 = vs->effectConstants ? vs->constants.data() : reinterpret_cast<const uint8_t*>(state.vertexF);
                const size_t vcn = vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF);
                for (size_t i = 0; i + 15 < vcn && !byValue; i += 16) {
                    float f[3]; std::memcpy(f, vc0 + i, 12);
                    byValue = std::fabs(f[0] - k[0]) < 0.003f && std::fabs(f[1] - k[1]) < 0.003f && std::fabs(f[2] - k[2]) < 0.003f;
                }
                byValue = byValue && shownVs[vs]++ < 3;
            }
            if (byValue) { /* falls through to the dump below via the condition */ }
            if (want && (byValue || (want[0] != '@' && (byCount ? (vecs == size_t(std::atoi(want + 1)) && declaration->elements.size() >= 2 && declaration->elements[0].Type == D3DDECLTYPE_SHORT4 && declaration->elements[1].Type == D3DDECLTYPE_D3DCOLOR && shownVs[vs]++ < 3)
                                 : (diagTechnique().find(want) != std::string::npos && shown[diagTechnique()]++ < 4))))) {
                const uint8_t* v0 = vs->effectConstants ? vs->constants.data() : reinterpret_cast<const uint8_t*>(state.vertexF);
                const size_t vn0 = vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF);
                const uint8_t* p0 = linked->usesDeviceRegisters ? reinterpret_cast<const uint8_t*>(state.pixelF) : (ps->effectConstants ? ps->constants.data() : reinterpret_cast<const uint8_t*>(state.pixelF));
                const size_t pn0 = linked->usesDeviceRegisters ? 8 * 16 : (ps->effectConstants ? ps->constants.size() : std::min<size_t>(linked->constantSize, sizeof state.pixelF));
                std::string text = "[CONSTDUMP " + diagTechnique() + "] vs:";
                for (size_t i = 0; i + 3 < vn0; i += 4) { float f; std::memcpy(&f, v0 + i, 4); char t[32]; std::snprintf(t, sizeof t, " %g", f); text += t; }
                text += " | ps:";
                for (size_t i = 0; i + 3 < pn0; i += 4) { float f; std::memcpy(&f, p0 + i, 4); char t[32]; std::snprintf(t, sizeof t, " %g", f); text += t; }
                std::fprintf(stderr, "%s\n", text.c_str());
                dumpedFlag() = true;
            }
        }
        std::snprintf(b, sizeof b, " vsConst %zu floats %zu zero, psConst %zu floats %zu zero%s", vn / 4, zeros(vc, vn), pn / 4, zeros(pc, pn), vs->effectConstants ? " (effect)" : "");
        line += b;
        {   // post-process state the shader link emulates: alpha test and fog (a NaN or end==start here darkens a whole draw)
            auto f = [](DWORD v) { float x; std::memcpy(&x, &v, 4); return x; };
            std::snprintf(b, sizeof b, " | fogTable=%lu fogVertex=%lu", rs[D3DRS_FOGTABLEMODE], rs[D3DRS_FOGVERTEXMODE]);
            line += b;
            std::snprintf(b, sizeof b, " | post none=%d alphaTest=%lu ref=%lu func=%lu fog=%lu start=%g end=%g dens=%g color=%08lx blend=%lu",
                          post.none() ? 1 : 0, rs[D3DRS_ALPHATESTENABLE], rs[D3DRS_ALPHAREF], rs[D3DRS_ALPHAFUNC], rs[D3DRS_FOGENABLE],
                          f(rs[D3DRS_FOGSTART]), f(rs[D3DRS_FOGEND]), f(rs[D3DRS_FOGDENSITY]), rs[D3DRS_FOGCOLOR], rs[D3DRS_ALPHABLENDENABLE]);
            line += b;
        }
        if (dumpedFlag()) { dumpedFlag() = false; std::fprintf(stderr, "[CONSTDUMP-LINE] %s\n", line.c_str()); }
        diagDraws(0).push_back(line);
    }
    return true;
}


// ------------------------------------------------------------------------------------------------ deferred draws

// The vertex input layout of a draw (see ElementPlan). Draw thread only.
const Device::ElementPlan& Device::planFor(VertexShader& vs, const VertexDeclaration& declaration)
{
    const bool noPlan = g_noPlan;
    PlanKey key;
    key.vertex = vs.serial;
    key.declaration = declaration.serial;
    std::memcpy(key.stride, state.streamStride, sizeof key.stride);
    static_assert(sizeof(PlanKey) == 2 * 8 + kStreams * 4, "compared as bytes");
    if (!noPlan && lastPlan_ && !std::memcmp(&lastPlanKey_, &key, sizeof key)) return *lastPlan_;   // consecutive draws mostly share all three
    static thread_local std::string planKey;
    planKey.assign(reinterpret_cast<const char*>(&key), sizeof key);
    if (!noPlan) {
        auto found = elementPlans_.find(planKey);
        if (found != elementPlans_.end()) { lastPlanKey_ = key; lastPlan_ = &found->second; return found->second; }
    }
    ElementPlan made;
    made.elements.reserve(vs.inputs.size());
    for (const InputElement& input : vs.inputs) {
        const D3DVERTEXELEMENT9* element = nullptr;
        for (const D3DVERTEXELEMENT9& e : declaration.elements) {
            const bool position = input.semantic == "POSITION" && e.Usage == D3DDECLUSAGE_POSITIONT;
            if ((position || !_stricmp(input.semantic.c_str(), declUsage(e.Usage))) && e.UsageIndex == input.index) {
                element = &e;
                break;
            }
        }
        bf2rhi::VertexElement out = { input.semantic.c_str(), input.index, kStreams, 0, bf2rhi::Format::Float4 };
        uint32_t bytes = 0;
        bf2rhi::Format format;
        if (element && declFormat(element->Type, format, bytes)) {
            out.stream = element->Stream;
            out.offset = element->Offset;
            out.format = format;
            { // [TEMP] BF2_DX_NORMSWAP=1: D3DCOLOR normals read with swapped red/blue (experiment)
                static const bool swap = std::getenv("BF2_DX_NORMSWAP") != nullptr;
                if (swap && element->Type == D3DDECLTYPE_D3DCOLOR && element->Usage == D3DDECLUSAGE_NORMAL) out.format = bf2rhi::Format::UByte4N;
            }
            // [CHOSEN, not recovered] UBYTE4 (the nametag BLENDINDICES) hangs the AMD GPU on D3D12 once it holds real
            // values (device hung in the nametag draw, 2026-12-21); there it stays as before (integer bits, read as 0).
            static const bool d3d12 = [] { const char* v = std::getenv("BF2_GFX_DX12"); return v && v[0] == '1'; }();
            bool integer = element->Type == D3DDECLTYPE_SHORT2 || element->Type == D3DDECLTYPE_SHORT4 ||
                                 element->Type == D3DDECLTYPE_UBYTE4 || element->Type == D3DDECLTYPE_DEC3N ||
                                 element->Type == D3DDECLTYPE_UDEC3;
            // [CHOSEN, not recovered] D3D12 only: BLENDINDICES/UBYTE4 with real values hang the AMD GPU in the nametag draw
            // (device hung, 2026-12-21, cause not found); there they keep the old reading (integer bits, read as 0). The
            // positions and texture coordinates of trees, grass and undergrowth are converted on D3D12 too.
            // BF2_DX12_CONVERT=all converts those as well (debugging).
            static const char* const convertMode = std::getenv("BF2_DX12_CONVERT");
            if (d3d12 && !(convertMode && convertMode[0] == 'a') &&
                (element->Type == D3DDECLTYPE_UBYTE4 || element->Usage == D3DDECLUSAGE_BLENDINDICES)) integer = false;
            // A vertex shader that declares the input as int/uint (nametag BLENDINDICES) gets the UBYTE4 bytes as integers (UINT
            // vertex format). Converting them to floats would make it read float bit patterns as huge indices (an out-of-range
            // constant read: zeros on D3D11, a GPU hang on D3D12). Elements it declares as float are still converted.
            if (input.integer && element->Type == D3DDECLTYPE_UBYTE4) integer = false;
            static const bool noConversion = std::getenv("BF2_DX_NOCONV") != nullptr; // [TEMP dx sync]
            if (integer && !noConversion && element->Stream < kStreams && state.streamStride[element->Stream]) {
                const uint32_t width = element->Type == D3DDECLTYPE_SHORT2 ? 8 : 16;
                out.offset = state.streamStride[element->Stream] + made.extra[element->Stream];
                out.format = element->Type == D3DDECLTYPE_SHORT2 ? bf2rhi::Format::Float2 : bf2rhi::Format::Float4;
                made.converted[element->Stream].push_back({ element->Offset, out.offset, static_cast<BYTE>(element->Type) });
                made.extra[element->Stream] += width;
            }
        } else {
            ++made.missing; // D3D9 feeds zeros for data the vertex format does not have
        }
        made.elements.push_back(out);
    }
    for (uint32_t i = 0; i < kStreams; ++i) if (!made.converted[i].empty()) made.convertedStreams |= 1u << i;
    if (noPlan) {
        scratchPlan_ = std::move(made);
        return scratchPlan_;
    }
    if (elementPlans_.size() > 4096) { elementPlans_.clear(); lastPlan_ = nullptr; }
    ElementPlan& stored = elementPlans_[planKey];
    stored = std::move(made);
    return stored;
}

// Draw thread: copies what the translation of this draw reads and records where in the list it goes. Returns false when nothing was recorded.
// BF2_DX_FRAMEMEM: points the packet at a facade block (this job's epoch), or copies a still readable older block into the job arena; false = stale, the caller falls back to the vector.
bool Device::frameTakeBlock(const FrameBlock& b, const uint8_t*& ptr, uint32_t& size)
{
    if (b.epoch == frameEpoch_) { ptr = b.data; size = b.size; return true; }
    if (b.epoch + 3 >= frameEpoch_) { uint8_t* const c = frameAlloc(b.size); std::memcpy(c, b.data, b.size); ptr = c; size = b.size; return true; }
    static uint64_t expired = 0;   // must stay 0 in a good run: any other number means a wrong picture
    if (++expired == 1 || expired % 1000 == 0) std::fprintf(stderr, "[DX frame memory] EXPIRED constant block #%llu (epoch %llu, now %llu): zero block used\n", (unsigned long long)expired, (unsigned long long)b.epoch, (unsigned long long)frameEpoch_);
    uint8_t* const z = frameAlloc(b.size); std::memset(z, 0, b.size); ptr = z; size = b.size; return true;
}

bool Device::captureDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, VertexShader* vs, PixelShader* ps, const bf2gfx11::PostProcess& post)
{
    const ElementPlan& plan = planFor(*vs, *declaration);
    converted_ = plan.converted;
    planSerial_ = plan.serial;
    kept_.converted = plan.convertedStreams;
    for (uint32_t s = 0; s < kStreams; ++s) convertedStride_[s] = state.streamStride[s] + plan.extra[s];
    if (chunkDraws_ && ++chunkCount_ >= chunkDraws_ && !list_.empty() && !activeChildren()) enqueue(false, 0);   // see chunkDraws_
    if (packetCount_ == packets_.size()) packets_.emplace_back();
    DrawPacket& k = packets_[packetCount_];
    for (DrawPacket::Stream& s : k.stream) { s.buffer.reset(); s.set = false; }
    k.indexBuffer.reset();
    k.indexSet = false;
    k.indexed = false;
    k.count = k.first = 0;
    k.base = 0;
    k.instances = 1;
    k.vs = vs;
    k.ps = ps;
    k.type = type;
    k.post = post;
    k.missing = plan.missing;
    k.elements.assign(plan.elements.begin(), plan.elements.end());
    k.layout = plan.serial;
    std::memcpy(k.frequency, state.streamFrequency, sizeof k.frequency);
    std::memcpy(k.render, state.render, sizeof k.render);
    std::memcpy(k.sampler, state.sampler, sizeof k.sampler);
    k.viewport = state.viewport;
    k.scissor = state.scissor;
    for (uint32_t s = 0; s < kStages; ++s) {
        BaseTexture* t = fromInterface(state.textures[s]);
        if (t && t->image->texture) k.texture[s] = t->image->texture;
        else k.texture[s].reset();
    }
    for (uint32_t i = 0; i < 4; ++i) k.vertexStageBound[i] = state.textures[kVertexStage0 + i] != nullptr;
    k.x8Mask = static_cast<uint8_t>(targetsWithoutAlpha());
    k.vertexData.clear();
    k.vertexBlock = nullptr; k.vertexBlockSize = 0; k.pixelBlock = nullptr; k.pixelBlockSize = 0;
    // [CHOSEN, not recovered] BF2_DX_FRAMEMEM: a block the facade packed into the job arena is referenced, not copied (older readable block: one copy into this job's arena).
    const bool vsFrame = frameMem_ && vs->effectConstants && vs->frameBlock.size && frameTakeBlock(vs->frameBlock, k.vertexBlock, k.vertexBlockSize);
    const bool psFrame = frameMem_ && ps->effectConstants && ps->frameBlock.size && frameTakeBlock(ps->frameBlock, k.pixelBlock, k.pixelBlockSize);
    const std::vector<uint8_t>* const vsBlock = vsFrame ? nullptr : effectBlock(vs, vs->effectConstants, vs->constants);
    const std::vector<uint8_t>* const psBlock = psFrame ? nullptr : effectBlock(ps, ps->effectConstants, ps->constants);
    if (vs->constantSize && !vsFrame) {
        if (vsBlock) {
            k.vertexData.assign(vsBlock->begin(), vsBlock->end());
        } else {
            const uint8_t* regs = reinterpret_cast<const uint8_t*>(state.vertexF);
            k.vertexData.assign(regs, regs + std::min<size_t>(vs->constantSize, sizeof state.vertexF));
        }
    }
    k.pixelEffectBlock = psBlock != nullptr || psFrame;
    k.pixelEffect.clear();
    if (psBlock) k.pixelEffect.assign(psBlock->begin(), psBlock->end());
    {
        const uint8_t* regs = reinterpret_cast<const uint8_t*>(state.pixelF);
        size_t bytes = psBlock ? size_t(8 * 16) : sizeof state.pixelF;
        static const bool fullRegisters = std::getenv("BF2_DX_FULLREGS") != nullptr;   // old path: always the whole register file
        if (!psBlock && !fullRegisters) {
            // [CHOSEN, not recovered] Only the registers the linked shader's constant buffer holds (0 until the first link: then the whole file).
            const size_t known = ps->linkedConstantMax.load(std::memory_order_relaxed);
            if (known) bytes = std::min(bytes, std::max<size_t>(8 * 16, (known + 15) & ~size_t(15)));
        }
        k.pixelRegisters.assign(regs, regs + bytes);
    }
    pending_ = &k;   // finishDraw queues it once the draw call has bound its buffers
    return true;
}

// The vertex/index bindings and the draw command of a draw: written into the list at once, or (deferred) into the packet that
// prepareDraw started, which finishDraw then queues. A binding that stands is not repeated: a dynamic buffer that gets new memory keeps its binding,
// both backends look its memory up again after a write.
void Device::bindStreamBuffer(uint32_t stream, const bf2rhi::BufferRef& buffer, uint32_t offset, uint32_t stride)
{
    if (!pending_) {
        Emitted::Bound& b = em().streams[stream];
        if (elide_ && b.set && b.buffer == buffer.get() && b.offset == offset && b.stride == stride) return;
        list_.setVertexBuffer(stream, buffer, offset, stride);
        b = { buffer.get(), offset, stride, true };
        return;
    }
    DrawPacket::Stream& s = pending_->stream[stream];
    s.buffer = buffer;
    s.offset = offset;
    s.stride = stride;
    s.set = true;
}

void Device::bindIndexBuffer(const bf2rhi::BufferRef& buffer, bool wide, uint32_t offset)
{
    if (!pending_) {
        Emitted::Bound& b = em().indices;
        if (elide_ && b.set && b.buffer == buffer.get() && b.offset == offset && b.stride == (wide ? 4u : 2u)) return;
        list_.setIndexBuffer(buffer, wide, offset);
        b = { buffer.get(), offset, wide ? 4u : 2u, true };
        return;
    }
    pending_->indexBuffer = buffer;
    pending_->indexWide = wide;
    pending_->indexOffset = offset;
    pending_->indexSet = true;
}

void Device::drawArrays(uint32_t vertices, uint32_t first)
{
    if (!pending_) {
        if (!list_.inPass()) ++perfStats().dropPass;
        list_.draw(vertices, first);
        return;
    }
    pending_->indexed = false;
    pending_->count = vertices;
    pending_->first = first;
    pending_->base = 0;
}

void Device::drawIndexedList(uint32_t indices, uint32_t first, int32_t base, uint32_t instances)
{
    if (!pending_) {
        if (!list_.inPass()) ++perfStats().dropPass;
        list_.drawIndexed(indices, first, base, instances);
        return;
    }
    pending_->instances = instances;
    pending_->indexed = true;
    pending_->count = indices;
    pending_->first = first;
    pending_->base = base;
}

// Deferred: the draw is complete; queue its packet at the end of the list so far (after the buffer updates it depends on). A raw command
// that ended the pass in between (a non-dynamic buffer update) is answered by opening the pass again before the draw.
void Device::finishDraw()
{
    if (g_pixelProbe) pixelProbe();   // [TEMP] BF2_DX_PIXEL
    if (!pending_) return;
    DrawPacket* const packet = pending_;
    pending_ = nullptr;
    usePass(drawPass());
    DeferredItem item;
    item.kind = DeferredItem::Draw;
    item.inQuery = queriesOpen_ != 0;
    item.passOpenBefore = list_.inPass();
    item.offset = static_cast<uint32_t>(list_.data().size());
    item.index = static_cast<uint32_t>(packetCount_);
    items_.push_back(item);
    ++packetCount_;
    packet->vs->hold();
    packet->ps->hold();
    held_.push_back(static_cast<Held*>(packet->vs));
    held_.push_back(static_cast<Held*>(packet->ps));
}

void Device::invalidateEmitted()
{
    if (!deferred_) { resetEmitted(); return; }
    DeferredItem item;
    item.kind = DeferredItem::Invalidate;
    item.passOpenBefore = list_.inPass();
    item.offset = static_cast<uint32_t>(list_.data().size());
    items_.push_back(item);
}

// Submit thread (or whoever translates): the second half of prepareDraw, from a packet. Mirrors prepareDraw; keep the two in step until the
// old path is retired.
bool Device::translateDraw(const DrawPacket& k, bf2rhi::CommandList& out)
{
    VertexShader* vs = k.vs;
    PixelShader* ps = k.ps;
    const DWORD (&rs)[256] = k.render;
    PixelShader::Linked* linked;
    {   // BF2_DX_PARALLELX: the link cache is shared by the workers of one run
        std::unique_lock<std::mutex> shared(translateMutex_, std::defer_lock);
        if (xActive_.load(std::memory_order_acquire)) shared.lock();
        linked = linkPixelUnlocked(*ps, *vs, k.post);
    }
    if (!linked) return false;
    const bf2rhi::PassDesc& pass = xp();
    bf2rhi::PipelineRef pipeline;
    {
        std::lock_guard<std::mutex> lock(pipelineMutex_);
        pipeline = drawPipeline(rs, pass, k.type, *vs, *linked, k.layout, k.elements, k.frequency, k.x8Mask);
    }
    if (!pipeline) {
        log("pipeline: %s", gpuRef_->lastError().c_str());
        return false;
    }
    emitPipeline(pipeline);
    emitStencilReference(static_cast<uint8_t>(rs[D3DRS_STENCILREF]));
    const DWORD bf = rs[D3DRS_BLENDFACTOR];
    const float factor[4] = { ((bf >> 16) & 255) / 255.0f, ((bf >> 8) & 255) / 255.0f, (bf & 255) / 255.0f, (bf >> 24) / 255.0f };
    emitBlendFactor(factor);
    if (k.missing) out.setVertexBuffer(kStreams, zeros_, 0, 0);

    const D3DVIEWPORT9& v = k.viewport;
    bf2rhi::Viewport viewport;
    viewport.x = v.X + 0.5f;
    viewport.y = v.Y + 0.5f;
    viewport.width = static_cast<float>(v.Width);
    viewport.height = static_cast<float>(v.Height);
    viewport.minDepth = v.MinZ;
    viewport.maxDepth = v.MaxZ;
    emitViewport(viewport);
    if (rs[D3DRS_SCISSORTESTENABLE]) emitScissor({ k.scissor.left, k.scissor.top, k.scissor.right, k.scissor.bottom });

    if (vs->constantSize) {
        if (k.vertexBlock) emitConstants(bf2rhi::Stage::Vertex, 0, k.vertexBlock, k.vertexBlockSize);
        else emitConstants(bf2rhi::Stage::Vertex, 0, k.vertexData.data(), static_cast<uint32_t>(k.vertexData.size()));
    }
    emitVertexTarget(*vs, pass);
    if (linked->constantSize) {
        if (linked->usesDeviceRegisters) {
            emitConstants(bf2rhi::Stage::Pixel, 0, k.pixelRegisters.data(), 8 * 16);
        } else if (k.pixelEffectBlock) {
            if (k.pixelBlock) emitConstants(bf2rhi::Stage::Pixel, 0, k.pixelBlock, k.pixelBlockSize);
            else emitConstants(bf2rhi::Stage::Pixel, 0, k.pixelEffect.data(), static_cast<uint32_t>(k.pixelEffect.size()));
        } else {
            emitConstants(bf2rhi::Stage::Pixel, 0, k.pixelRegisters.data(),
                          static_cast<uint32_t>(std::min<size_t>(linked->constantSize, k.pixelRegisters.size())));
        }
    }
    if (!k.post.none()) {
        const DWORD c = rs[D3DRS_FOGCOLOR];
        bf2gfx11::PostConstants p = {};
        p.fogColor[0] = ((c >> 16) & 255) / 255.0f;
        p.fogColor[1] = ((c >> 8) & 255) / 255.0f;
        p.fogColor[2] = (c & 255) / 255.0f;
        p.alphaRef = static_cast<float>(rs[D3DRS_ALPHAREF] & 255);
        p.fogStart = asFloat(rs[D3DRS_FOGSTART]);
        p.fogEnd = asFloat(rs[D3DRS_FOGEND]);
        p.fogDensity = asFloat(rs[D3DRS_FOGDENSITY]);
        emitConstants(bf2rhi::Stage::Pixel, 1, &p, sizeof p);
    }

    static const bool noReadable = std::getenv("BF2_DX_B_NOREADABLE") != nullptr;
    static const bf2rhi::TextureRef none;     // references: a copy of one counts it up and down, for every texture of every draw
    auto readable = [&pass](const bf2rhi::TextureRef& t) -> const bf2rhi::TextureRef& {
        if (noReadable) return t;
        for (uint32_t i = 0; i < pass.colorCount; ++i)
            if (t && pass.color[i].texture == t) return none;
        return t == pass.depth && !pass.depthReadOnly ? none : t;
    };
    for (const auto& s : linked->slots) {
        if (s.first >= 16) continue;
        const bf2rhi::TextureRef& t = k.texture[s.first];
        emitTexture(bf2rhi::Stage::Pixel, s.second, readable(t ? t : black_));
        DWORD plain[14];
        emitSampler(bf2rhi::Stage::Pixel, s.first, samplerShared(s.first, samplerOf(linked->compareStages, s.first, k.sampler[s.first], plain)));
    }
    for (uint32_t i = 0; i < 4; ++i) {
        if (!k.vertexStageBound[i]) continue;
        emitTexture(bf2rhi::Stage::Vertex, i, readable(k.texture[kVertexStage0 + i]));
        DWORD plain[14];
        emitSampler(bf2rhi::Stage::Vertex, i, samplerShared(kVertexStage0 + i, samplerOf(0, kVertexStage0 + i, k.sampler[kVertexStage0 + i], plain)));
    }
    for (uint32_t s = 0; s < kStreams; ++s)
        if (k.stream[s].set) out.setVertexBuffer(s, k.stream[s].buffer, k.stream[s].offset, k.stream[s].stride);
    if (k.indexSet) out.setIndexBuffer(k.indexBuffer, k.indexWide, k.indexOffset);
    if (k.indexed) out.drawIndexed(k.count, k.first, k.base, k.instances);
    else out.draw(k.count, k.first);
    return true;
}

bf2rhi::SamplerRef Device::samplerShared(uint32_t stage, const DWORD (&s)[14])
{
    std::unique_lock<std::mutex> shared(translateMutex_, std::defer_lock);
    if (xActive_.load(std::memory_order_acquire)) shared.lock();
    return samplerCached(stage, s);
}

// [CHOSEN, not recovered] BF2_DX_PARALLELX=<2..4>: a run of consecutive draw items (no raw bytes between them, at least 2 * minimum) is split into ranges.
// Each worker translates its range into a list of its own with its own emitted state, so the list starts with the full state; a range inside an
// open pass begins with the same pass and Load operations (the pass continues). The lists replay in order: Job::parts. The link and sampler caches are
// shared and guarded by translateMutex_; the pipeline cache has its own mutex. Returns the list that continues after the run.
bf2rhi::CommandList* Device::translateRun(Job& job, size_t first, size_t last, bf2rhi::CommandList* out)
{
    const bool open = job.items[first].passOpenBefore;
    bf2rhi::PassDesc cont = xlPass_;
    for (auto& c : cont.color) c.load = bf2rhi::LoadOp::Load;
    cont.depthLoad = bf2rhi::LoadOp::Load;
    const size_t count = last - first;
    const size_t workers = std::max<size_t>(1, std::min<size_t>(xWorkers_, count / std::max<size_t>(1, xMinDraws_)));
    struct Range { Emitted emitted; bf2rhi::PassDesc pass; std::unique_ptr<bf2rhi::CommandList> list; };
    std::vector<Range> ranges(workers);
    auto work = [&](size_t w) {
        Range& r = ranges[w];
        r.pass = cont;
        r.list.reset(new bf2rhi::CommandList());
        TranslateScope scope{ &r.emitted, &r.pass, r.list.get() };
        scopes_ = true;
        scope_ = &scope;
        if (open) r.list->beginPass(r.pass);
        const size_t begin = first + count * w / workers, end = first + count * (w + 1) / workers;
        for (size_t i = begin; i < end; ++i) translateDraw(job.packets[job.items[i].index], *r.list);
        scope_ = nullptr;
    };
    xActive_.store(true, std::memory_order_release);
    std::vector<std::future<void>> futures;
    for (size_t w = 1; w < workers; ++w) futures.push_back(std::async(std::launch::async, [&work, w] { work(w); }));
    work(0);
    for (auto& f : futures) f.get();
    xActive_.store(xAlways_, std::memory_order_release);
    for (Range& r : ranges) job.parts.push_back(std::move(r.list));
    std::unique_ptr<bf2rhi::CommandList> next(new bf2rhi::CommandList());
    next->copyObjects(*out);
    bf2rhi::CommandList* result = next.get();
    job.parts.push_back(std::move(next));
    emitList_ = result;
    resetEmitted();
    if (open) result->beginPass(cont);
    return result;
}

// Submit thread: builds job.expanded from the draw thread's list and the deferred items (see DeferredItem).
void Device::expandStandalone(Job& job)
{
    Emitted emitted = Emitted();   // every flag false; expand() resets it again at the start
    bf2rhi::PassDesc pass;
    TranslateScope scope{ &emitted, &pass, &job.expanded };
    TranslateScope* const previous = scope_;
    scopes_ = true;
    scope_ = &scope;
    try { expand(job, true); } catch (...) { scope_ = previous; throw; }
    scope_ = previous;
    job.expandedDone = true;
}

void Device::expand(Job& job, bool standalone)
{
    if (job.expandedDone) return;   // translated on the recording thread (Q9)
    bf2rhi::CommandList* out = &job.expanded;
    out->reset();
    job.parts.clear();
    out->takeObjects(job.list);   // the object indices inside the copied bytes stay valid
    const bf2rhi::CommandBytes& bytes = job.list.data();
    setEmitList(out);
    resetEmitted();
    xp() = bf2rhi::PassDesc();
    size_t at = 0;
    auto copyTo = [&](size_t end) {
        if (end > bytes.size()) end = bytes.size();
        if (end > at) { out->appendBytes(bytes.data() + at, end - at); at = end; }
    };
    const size_t itemCount = job.items.size();
    for (size_t i = 0; i < itemCount; ++i) {
        const DeferredItem& item = job.items[i];
        copyTo(item.offset);
        out->setInPass(item.passOpenBefore);
        switch (item.kind) {
        case DeferredItem::Pass:
            xp() = job.passes[item.index];
            out->beginPass(xp());
            resetEmittedTextures();   // a pass clears the texture bindings
            break;
        case DeferredItem::Invalidate:
            resetEmitted();
            break;
        case DeferredItem::Draw: {
            size_t end = i + 1;
            if (xWorkers_ > 1 && !standalone)
                while (end < itemCount && job.items[end].kind == DeferredItem::Draw && job.items[end].offset == item.offset &&
                       job.items[end].passOpenBefore == item.passOpenBefore && !job.items[end].inQuery) ++end;
            if (xWorkers_ > 1 && !standalone && !item.inQuery && end - i >= 2 * std::max<size_t>(1, xMinDraws_)) {
                out = translateRun(job, i, end, out);
                i = end - 1;
            } else {
                translateDraw(job.packets[item.index], *out);   // a failed translation records nothing: the draw is dropped
            }
            break;
        }
        }
    }
    copyTo(bytes.size());
    out->setInPass(job.list.inPass());
    if (!scope_) emitList_ = &list_;
    for (size_t i = 0; i < job.packetCount; ++i) {
        DrawPacket& k = job.packets[i];
        for (bf2rhi::TextureRef& t : k.texture) t.reset();   // a stale reference would keep a resized swap chain alive
        for (DrawPacket::Stream& s : k.stream) s.buffer.reset();
        k.indexBuffer.reset();
    }
    job.passes.clear();
    job.items.clear();
    job.packetCount = 0;
}

// ------------------------------------------------------------------------------------------------ draws

namespace {

// A triangle fan as a list; D3D11 has no fans.
std::vector<uint32_t> fanIndices(UINT primitives)
{
    std::vector<uint32_t> out;
    out.reserve(static_cast<size_t>(primitives) * 3);
    for (UINT i = 0; i < primitives; ++i) {
        out.push_back(i + 1);
        out.push_back(i + 2);
        out.push_back(0);
    }
    return out;
}

} // namespace

void Device::convertStream(uint32_t i, size_t first, size_t count, uint8_t* out)
{
    const BufferData& data = state.streams[i]->data;
    const uint32_t stride = state.streamStride[i];
    const uint32_t target = convertedStride_[i];
    if (!count) return;
    const uint8_t* const from = data.memory.data() + first * stride;
    copyVertices(from, count, stride, target, out);
    for (const ConvertedElement& c : converted_[i]) {
        const IntegerElement type = c.type == D3DDECLTYPE_UBYTE4 ? IntegerElement::UByte4 : c.type == D3DDECLTYPE_DEC3N ? IntegerElement::Dec3N
                                  : c.type == D3DDECLTYPE_UDEC3 ? IntegerElement::UDec3 : c.type == D3DDECLTYPE_SHORT2 ? IntegerElement::Short2 : IntegerElement::Short4;
        convertElement(type, from + c.source, count, stride, target, out + c.target);
    }
}

// A dynamic vertex buffer that is rewritten all the time: only the vertices of this draw are converted, into the
// scratch ring. Possible when it is the only stream. `shift` is the first vertex the draw no longer has to skip.
bool Device::bindRangedStream(uint32_t firstVertex, uint32_t vertexCount, uint32_t& shift)
{
    if (!kept_.converted || g_noRanged) return false;       // nothing to convert
    bool any = false;
    for (uint32_t i = 0; i < kStreams; ++i) any = any || (state.streams[i] && !converted_[i].empty());
    if (!any || !vertexCount) return false;
    {   // A converted stream that is not dynamic is converted once per buffer (bindVertexStream); only a buffer that is
        // rewritten all the time is converted per draw. [CHOSEN, not recovered] BF2_DX_RANGEDALL=1 forces the per-draw path.
        bool dynamic = g_rangedAll;
        for (uint32_t i = 0; i < kStreams && !dynamic; ++i)
            if (state.streams[i] && !converted_[i].empty() && (state.streams[i]->data.usage & D3DUSAGE_DYNAMIC)) dynamic = true;
        if (!dynamic) return false;
    }
    // Only the converted streams are copied; the others are bound in place, moved by the same first vertex, so one base
    // vertex serves them all. A stream an earlier draw left bound may be shorter than this range: it must not send the
    // draw back to the conversion of the whole buffer (AIX's particles: hundreds of new 384 KB buffers per frame).
    for (uint32_t i = 0; i < kStreams; ++i) {
        if (!state.streams[i] || converted_[i].empty()) continue;
        const BufferData& data = state.streams[i]->data;
        const uint32_t stride = state.streamStride[i];
        if (!stride || data.memory.size() < stride) return false;
        if (state.streamOffset[i] / stride + static_cast<size_t>(firstVertex) >= data.memory.size() / stride) return false;
    }
    for (uint32_t i = 0; i < kStreams; ++i) {
        if (!state.streams[i]) continue;
        const BufferData& data = state.streams[i]->data;
        const uint32_t stride = state.streamStride[i];
        if (converted_[i].empty()) {
            const uint64_t moved = static_cast<uint64_t>(state.streamOffset[i]) + static_cast<uint64_t>(firstVertex) * stride;
            if (moved < data.memory.size()) bindStreamBuffer(i, readyBuffer(state.streams[i]->data), static_cast<uint32_t>(moved), stride);
            continue;
        }
        const size_t begin = state.streamOffset[i] / stride + firstVertex;
        const size_t count = std::min<size_t>(vertexCount, data.memory.size() / stride - begin);
        const uint32_t target = convertedStride_[i];
        uint32_t offset;
        uint8_t* to = nullptr;
        const bf2rhi::BufferRef buffer = scratch(bf2rhi::BufferKind::Vertex, static_cast<uint32_t>(count * target), offset, to);
        convertStream(i, begin, count, to);
        bindStreamBuffer(i, buffer, offset, target);
    }
    shift = firstVertex;
    changedStreams_ = ~0u;      // they are bound otherwise than the state says
    return true;
}

void Device::sendWritten(BufferData& d, size_t from, size_t to)
{
    if (d.waitFrom == d.waitTo || from >= d.waitTo || to <= d.waitFrom) return;
    // One piece stays behind: what comes before the part that is read goes with it.
    const uint32_t end = static_cast<uint32_t>(std::min<size_t>(to, d.waitTo));
    list_.updateBuffer(d.buffer, d.waitFrom, d.memory.data() + d.waitFrom, end - d.waitFrom, d.waitDiscard);
    PerfStats& perf = perfStats();
    perf.sent += end - d.waitFrom;
    ++perf.pieces;
    d.waitDiscard = false;
    d.waitFrom = end;
}

Device::Emitted& Device::scopedEmitted() { return scope_ ? *scope_->emitted : emitted_; }
bf2rhi::CommandList& Device::scopedList() { return scope_ ? *scope_->list : *emitList_; }

bf2rhi::CommandList& Device::beforeDraws()
{
    static const bool off = std::getenv("BF2_DX_NOEARLY") != nullptr;
    return off ? list_ : early_;
}

void Device::sendEarly(BufferData& d, uint32_t from, uint32_t size, bool inDraw)
{
    if (d.usedIn == sentLists_) {       // a draw of this list reads it as it was
        if (!inDraw) { list_.updateBuffer(d.buffer, from, d.memory.data() + from, size, false); return; }
        const bf2rhi::BufferRef other = gpuRef_->createBuffer(d.vertices ? bf2rhi::BufferKind::Vertex : bf2rhi::BufferKind::Index, static_cast<uint32_t>(d.memory.size()), false, nullptr);
        if (!other) return;
        d.buffer = other;
        d.usedIn = ~0ull;
        streamsWritten();
        from = 0;
        size = static_cast<uint32_t>(d.memory.size());
    }
    beforeDraws().updateBuffer(d.buffer, from, d.memory.data() + from, size, false);
    sendEarlyList();
}

const bf2rhi::BufferRef& Device::readyBuffer(BufferData& d)
{
    if (!d.dynamic()) {
        if (d.waitFrom != d.waitTo) {
            sendEarly(d, d.waitFrom, d.waitTo - d.waitFrom, true);
            d.waitFrom = d.waitTo = 0;
        }
        d.usedIn = sentLists_;
    }
    return d.buffer;
}

void Device::sendStreams(uint32_t first, uint32_t count)
{
    const uint32_t mask = dynamicStreams_ & ~kept_.converted;       // a converted stream is read from the memory of the buffer
    for (uint32_t i = 0; mask >> i; ++i) {
        if (!(mask >> i & 1)) continue;
        BufferData& d = state.streams[i]->data;
        const size_t from = state.streamOffset[i] + static_cast<size_t>(first) * state.streamStride[i];
        if (count && state.streamStride[i]) sendWritten(d, from, from + static_cast<size_t>(count) * state.streamStride[i]);
        else sendWritten(d, 0, d.memory.size());
    }
}

void Device::sendIndices(uint32_t first, uint32_t count)
{
    BufferData& d = state.indices->data;
    if (!d.dynamic()) return;
    const size_t size = state.indices->format == D3DFMT_INDEX32 ? 4 : 2;
    sendWritten(d, first * size, (static_cast<size_t>(first) + count) * size);
}

// The streams that have changed, and those with something to convert, whose buffer may have been written.
void Device::bindStreams()
{
    const uint32_t mask = deferred_ ? ~0u : changedStreams_ | kept_.converted;      // a captured draw carries all of its streams
    for (uint32_t i = 0; mask >> i && i < kStreams; ++i) if (mask >> i & 1) bindVertexStream(i);
    changedStreams_ = 0;
    if (g_keptCheck && !deferred_) {
        const size_t before = list_.data().size();
        for (uint32_t i = 0; i < kStreams; ++i) bindVertexStream(i);
        keptChecked(before, list_.data().size(), "its streams");
    }
}

void Device::bindVertexStream(uint32_t i)
{
    VertexBuffer* vb = state.streams[i];
    if (!vb) return;
    const uint32_t stride = state.streamStride[i];
    BufferData& data = vb->data;
    if (converted_[i].empty() || !stride || data.memory.size() < stride) {
        if (data.dynamic() && !converted_[i].empty()) sendWritten(data, 0, data.memory.size());      // sendStreams took it for a converted one
        bindStreamBuffer(i, readyBuffer(data), state.streamOffset[i], stride);
        return;
    }
    // The plan of the draw says what is converted, and a buffer is mostly drawn with the same one. Another looks by what it converts.
    if (!data.lastConverted || data.lastPlan != planSerial_ || data.lastStream != i) {
        static thread_local std::string key;
        key.assign(reinterpret_cast<const char*>(&stride), sizeof stride);
        for (const ConvertedElement& c : converted_[i]) {
            const uint32_t fields[3] = { static_cast<uint32_t>(c.source), static_cast<uint32_t>(c.target), static_cast<uint32_t>(c.type) };
            key.append(reinterpret_cast<const char*>(fields), sizeof fields);
        }
        data.lastConverted = &data.converted[key];
        data.lastPlan = planSerial_;
        data.lastStream = i;
    }
    BufferData::Converted& slot = *data.lastConverted;
    const uint32_t target = convertedStride_[i];
    if (!slot.buffer || slot.generation != data.generation || g_noConvCache) {
        // Only what was written since, into the copy that is there: undergrowth and trees write to their buffers all the time while the camera moves,
        // and a new buffer for each of these copies cost more than the draw.
        const uint32_t vertices = static_cast<uint32_t>(data.memory.size() / stride);
        uint32_t first = 0, last = vertices;
        if (slot.buffer && slot.buffer->size == vertices * target && slot.usedIn != sentLists_ && !g_noConvCache) {
            first = std::min(slot.from / stride, vertices);
            last = std::min((slot.to + stride - 1) / stride, vertices);
        } else slot.buffer = gpuRef_->createBuffer(bf2rhi::BufferKind::Vertex, vertices * target, false, nullptr);     // none yet, or a draw of this list reads it as it was
        // A buffer that is replaced lives as long as a list or the card needs it (CommandList::keep, D3D12Buffer), and no longer: held by a static it
        // would outlive the device.
        if (slot.buffer && last > first) convertStream(i, first, last - first, beforeDraws().updateBuffer(slot.buffer, first * target, (last - first) * target, false));
        slot.generation = data.generation;
        slot.from = slot.to = 0;
        sendEarlyList();
    }
    slot.usedIn = sentLists_;
    bindStreamBuffer(i, slot.buffer, state.streamOffset[i] / stride * target, target);
}

HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT primitives)
{
    D9_DEVICE_LOCK();
    if (!primitives) return D3DERR_INVALIDCALL;
    if (!prepareDraw(type, state.declaration, state.fvf)) return D3D_OK;
    uint32_t shift = 0;
    if (dynamicStreams_) sendStreams(start, vertexCount(type, primitives));
    if (!bindRangedStream(start, vertexCount(type, primitives), shift)) bindStreams();
    if (type == D3DPT_TRIANGLEFAN) {
        const std::vector<uint32_t> indices = fanIndices(primitives);
        uint32_t offset;
        const bf2rhi::BufferRef ib = scratch(bf2rhi::BufferKind::Index, indices.data(),
                                             static_cast<uint32_t>(indices.size() * 4), offset);
        bindIndexBuffer(ib, true, offset);
        drawIndexedList(static_cast<uint32_t>(indices.size()), 0, static_cast<int32_t>(start - shift));
    } else {
        drawArrays(vertexCount(type, primitives), start - shift);
    }
    finishDraw();
    return D3D_OK;
}

// [TEMP] BF2_DX_DRAWSTATS=1, RETIRE-WHEN the GPU-driven plan has its numbers. For every indexed draw: the kind (label set by the engine from the current QueueProfiler title), and whether the
// draw has the same mesh and material as the draw before it of the same kind (vertex/index buffer, shader pair, textures, index range, declaration). Such a run could be one instanced draw
// (the per-instance matrices are shader constants, so they are not part of the key). Printed with the perf line, per frame. Costs a hash per draw: never in an FPS row.
namespace {
struct DrawStat {
    unsigned long long draws = 0, runs = 0, prims = 0, maxRun = 0, run = 0, last = 0;
    // What a sort by the new key would give (per frame, summed): groups = distinct (mesh, shader pair, declaration, textures, range); groupsNoTex = the same without the textures; meshes = distinct (buffers, range).
    unsigned long long groups = 0, groupsNoTex = 0, meshes = 0;
    unsigned long long dynamicDraws = 0;   // draws that read a vertex or index buffer made with D3DUSAGE_DYNAMIC (an upload heap on DX12: read over the bus at every draw)
    std::unordered_set<unsigned long long> frameGroups, frameNoTex, frameMeshes;
};
thread_local const char* t_drawLabel = nullptr;
std::mutex g_drawStatLock;
std::map<std::string, DrawStat>& drawStatMap() { static std::map<std::string, DrawStat> m; return m; }
}
bool drawStatsOn() { return g_drawStats; }
void drawLabelSet(const char* label) { t_drawLabel = label; }
static void drawStatsNote(const State& s, INT base, UINT startIndex, UINT primitives)
{
    unsigned long long hm = 1469598103934665603ull;   // the mesh: buffers and index range
    {
        auto mixm = [&hm](const void* p) { hm ^= static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); hm *= 1099511628211ull; };
        mixm(s.indices); mixm(s.streams[0]);
        hm ^= (static_cast<unsigned long long>(startIndex) << 20) ^ primitives ^ (static_cast<unsigned long long>(static_cast<uint32_t>(base)) << 40); hm *= 1099511628211ull;
    }
    unsigned long long hn = hm;   // + shader pair and declaration, no textures
    {
        auto mixn = [&hn](const void* p) { hn ^= static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); hn *= 1099511628211ull; };
        mixn(s.vertexShader); mixn(s.pixelShader); mixn(s.declaration);
    }
    unsigned long long h = 1469598103934665603ull;
    auto mix = [&h](const void* p) { h ^= static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); h *= 1099511628211ull; };
    mix(s.indices); mix(s.streams[0]); mix(s.vertexShader); mix(s.pixelShader); mix(s.declaration);
    for (uint32_t i = 0; i < kStages; ++i) if (s.textures[i]) mix(s.textures[i]);
    h ^= (static_cast<unsigned long long>(startIndex) << 20) ^ primitives ^ (static_cast<unsigned long long>(static_cast<uint32_t>(base)) << 40); h *= 1099511628211ull;
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    DrawStat& d = drawStatMap()[t_drawLabel ? t_drawLabel : "(none)"];
    ++d.draws; d.prims += primitives;
    {
        const bool dynVertex = s.streams[0] && s.streams[0]->data.buffer && s.streams[0]->data.buffer->dynamic;
        const bool dynIndex = s.indices && s.indices->data.buffer && s.indices->data.buffer->dynamic;
        if (dynVertex || dynIndex) ++d.dynamicDraws;
    }
    d.frameGroups.insert(h); d.frameNoTex.insert(hn); d.frameMeshes.insert(hm);
    if (d.draws == 1 || h != d.last) { ++d.runs; d.run = 1; } else { ++d.run; }
    if (d.run > d.maxRun) d.maxRun = d.run;
    d.last = h;
}
// Present: closes the frame's distinct-key sets.
void drawStatsFrame()
{
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    for (auto& e : drawStatMap()) {
        DrawStat& d = e.second;
        d.groups += d.frameGroups.size(); d.groupsNoTex += d.frameNoTex.size(); d.meshes += d.frameMeshes.size();
        d.frameGroups.clear(); d.frameNoTex.clear(); d.frameMeshes.clear();
    }
}
void drawStatsReport(uint32_t frames)
{
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    std::vector<std::pair<std::string, DrawStat>> all(drawStatMap().begin(), drawStatMap().end());
    std::sort(all.begin(), all.end(), [](const std::pair<std::string, DrawStat>& a, const std::pair<std::string, DrawStat>& b) { return a.second.draws > b.second.draws; });
    unsigned long long total = 0, runs = 0, groups = 0, groupsNoTex = 0, meshes = 0, dynamicDraws = 0;
    for (const auto& e : all) { dynamicDraws += e.second.dynamicDraws; total += e.second.draws; runs += e.second.runs; groups += e.second.groups; groupsNoTex += e.second.groupsNoTex; meshes += e.second.meshes; }
    const double f = frames ? static_cast<double>(frames) : 1.0;
    log("[TEMP dx drawstats] per frame: %.0f indexed draws, %.0f of them start a new mesh+material run (%.0f could join a run before them)", total / f, runs / f, (total - runs) / f);
    log("[TEMP dx drawstats] if sorted by key (per label, per frame): %.0f groups with textures, %.0f without textures, %.0f distinct meshes; joinable = %.0f / %.0f / %.0f of %.0f draws", groups / f, groupsNoTex / f, meshes / f, (total - groups) / f, (total - groupsNoTex) / f, (total - meshes) / f, total / f);
    log("[TEMP dx drawstats] draws that read a DYNAMIC (upload heap on DX12) vertex or index buffer: %.0f of %.0f per frame", dynamicDraws / f, total / f);
    for (size_t i = 0; i < all.size() && i < 14; ++i) {
        const DrawStat& d = all[i].second;
        log("[TEMP dx drawstats]   %-34s %7.1f draws  %7.1f runs  %6.1f prims/draw  longest run %llu", all[i].first.c_str(), d.draws / f, d.runs / f, d.draws ? static_cast<double>(d.prims) / d.draws : 0.0, d.maxRun);
    }
    drawStatMap().clear();
}

HRESULT Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT base, UINT minVertex, UINT numVertices, UINT startIndex, UINT primitives)
{
    D9_DEVICE_LOCK();
    if (!primitives || !state.indices) { ++perfStats().dropIndices; return D3DERR_INVALIDCALL; }
    if (type == D3DPT_TRIANGLEFAN) {
        stub("IDirect3DDevice9::DrawIndexedPrimitive (triangle fan)");
        return D3DERR_INVALIDCALL;
    }
    if (!prepareDraw(type, state.declaration, state.fvf)) return D3D_OK;
    if (drawStatsOn()) drawStatsNote(state, base, startIndex, primitives);   // [TEMP] BF2_DX_DRAWSTATS
    uint32_t shift = 0;
    if (dynamicStreams_) sendStreams(0, 0);          // the range of vertices the engine names is only a hint to Direct3D 9
    if (g_keptCheck && dynamicStreams_) {
        const uint8_t* indices = state.indices->data.memory.data();
        const bool wide = state.indices->format == D3DFMT_INDEX32;
        const size_t end = std::min<size_t>(startIndex + static_cast<size_t>(vertexCount(type, primitives)), state.indices->data.memory.size() / (wide ? 4 : 2));
        uint32_t low = ~0u, high = 0;
        for (size_t k = startIndex; k < end; ++k) {
            const uint32_t v = wide ? reinterpret_cast<const uint32_t*>(indices)[k] : reinterpret_cast<const uint16_t*>(indices)[k];
            low = std::min(low, v);
            high = std::max(high, v);
        }
        ++perfStats().ranges;
        if (low < minVertex || high >= minVertex + numVertices) ++perfStats().rangesFalse;
    }
    sendIndices(startIndex, vertexCount(type, primitives));
    const uint32_t instances = instanceCount();      // the instance stream must not move with the vertex range
    const bool ranged = instances == 1 && base + static_cast<INT>(minVertex) >= 0 &&
                        bindRangedStream(static_cast<uint32_t>(base + static_cast<INT>(minVertex)), numVertices, shift);
    if (!ranged) bindStreams();
    bindIndexBuffer(readyBuffer(state.indices->data), state.indices->format == D3DFMT_INDEX32, 0);
    drawIndexedList(vertexCount(type, primitives), startIndex, base - static_cast<INT>(shift), instances);
    finishDraw();
    if (g_flushEach) {
        {
            std::string conv;
            for (uint32_t k = 0; k < kStreams; ++k)
                if (state.streams[k]) conv += " s" + std::to_string(k) + ":stride" + std::to_string(state.streamStride[k]) + "/off" + std::to_string(state.streamOffset[k]) + "/mem" + std::to_string(state.streams[k]->data.memory.size()) + "/conv" + std::to_string(converted_[k].size());
            std::fprintf(stderr, "[TEMP dx trace] draw indexed prims %u base %d min %u num %u start %u ranged %d |%s | ib %zu\n", primitives, base,
                         minVertex, numVertices, startIndex, ranged ? 1 : 0, conv.c_str(), state.indices ? state.indices->data.memory.size() : 0);
            flush();
        }
    }
    return D3D_OK;
}

HRESULT Device::DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitives, const void* data, UINT stride)
{
    D9_DEVICE_LOCK();
    if (!primitives || !data || !stride) return D3DERR_INVALIDCALL;
    const uint32_t count = vertexCount(type, primitives);
    // D3D9 unbinds stream 0 after a user pointer draw
    if (prepareDraw(type, state.declaration, state.fvf)) {
        uint32_t offset;
        const bf2rhi::BufferRef vb = scratch(bf2rhi::BufferKind::Vertex, data, count * stride, offset);
        bindStreamBuffer(0, vb, offset, stride);
        changedStreams_ |= 1;
        if (type == D3DPT_TRIANGLEFAN) {
            const std::vector<uint32_t> indices = fanIndices(primitives);
            uint32_t at;
            const bf2rhi::BufferRef ib = scratch(bf2rhi::BufferKind::Index, indices.data(),
                                                 static_cast<uint32_t>(indices.size() * 4), at);
            bindIndexBuffer(ib, true, at);
            drawIndexedList(static_cast<uint32_t>(indices.size()), 0, 0);
        } else {
            drawArrays(count, 0);
        }
        finishDraw();
    }
    SetStreamSource(0, nullptr, 0, 0);
    return D3D_OK;
}

HRESULT Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minVertex, UINT vertices, UINT primitives,
                                       const void* indices, D3DFORMAT format, const void* data, UINT stride)
{
    D9_DEVICE_LOCK();
    if (!primitives || !data || !indices || !stride || type == D3DPT_TRIANGLEFAN) return D3DERR_INVALIDCALL;
    const uint32_t count = vertexCount(type, primitives);
    const bool wide = format == D3DFMT_INDEX32;
    if (prepareDraw(type, state.declaration, state.fvf)) {
        uint32_t offset, at;
        const bf2rhi::BufferRef vb = scratch(bf2rhi::BufferKind::Vertex, data, (minVertex + vertices) * stride, offset);
        const bf2rhi::BufferRef ib = scratch(bf2rhi::BufferKind::Index, indices, count * (wide ? 4 : 2), at);
        bindStreamBuffer(0, vb, offset, stride);
        changedStreams_ |= 1;
        bindIndexBuffer(ib, wide, at);
        drawIndexedList(count, 0, 0);
        finishDraw();
    }
    SetStreamSource(0, nullptr, 0, 0);
    SetIndices(nullptr);
    return D3D_OK;
}

} // namespace bf2d9
