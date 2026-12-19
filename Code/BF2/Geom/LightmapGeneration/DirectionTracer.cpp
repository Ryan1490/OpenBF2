// [CHOSEN, not recovered] See DirectionTracer.h. Nothing here comes from a retail image.

// The editor's RendDX9 flavour and the stand-alone check are its only images.
#if (defined(BF2_IMAGE_RENDDX9) && defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR) || defined(BF2_LIGHTMAP_CHECK)
#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "DirectionTracer.h"

#include <windows.h>
#include <d3d11_1.h>
#include <dxgi.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {

namespace {

const unsigned int kChunkSamples    = 8192;        // samples culled and dispatched together
const unsigned int kGroupsPerChunk  = kChunkSamples / 256;
const unsigned int kChunksPerCall   = 65535 / kGroupsPerChunk;
const unsigned int kMaxTileSize     = 8192;        // pixels of one rasterised tile's side
const unsigned int kMinTileSize     = 256;
const unsigned int kNodeBytes       = 12;
const unsigned int kSampleBytes     = 16;
const unsigned int kCountSlots      = 4096;        // fragment counts kept before they are read back
const unsigned int kReadChunk       = 1u << 20;    // samples per result read-back
// The least distance, across the surface, between a sample and an occluding plane. The samples start
// sampleOffset (0.02 m) off their own surface; this only absorbs rounding.
const float        kPlaneClearance  = 0.005f;

struct Vector
{
    float x, y, z;
};

inline Vector make(float x, float y, float z) { Vector v = { x, y, z }; return v; }
inline float  dot(const Vector& a, const Vector& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vector cross(const Vector& a, const Vector& b)
{
    return make(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline Vector normalised(const Vector& v)
{
    const float length = std::sqrt(dot(v, v));
    return length > 0.0f ? make(v.x / length, v.y / length, v.z / length) : make(0.0f, 1.0f, 0.0f);
}
// Two axes across `forward`; straight up and down take the x axis as their up.
inline void basis(const Vector& forward, Vector& right, Vector& up)
{
    right = normalised(cross(std::fabs(forward.y) > 0.99f ? make(1.0f, 0.0f, 0.0f) : make(0.0f, 1.0f, 0.0f), forward));
    up = cross(forward, right);
}
inline float fraction(float v) { return v - std::floor(v); }

// The sample as the GPU reads it: position and an octahedral normal, 16 bits an axis.
struct PackedSample
{
    float        position[3];
    unsigned int normal;
};

inline unsigned int packNormal(const float* n)
{
    const float sum = std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2]);
    float x = sum > 0.0f ? n[0] / sum : 0.0f;
    float y = sum > 0.0f ? n[1] / sum : 1.0f;
    if (n[2] < 0.0f)
    {
        const float fx = (1.0f - std::fabs(y)) * (x >= 0.0f ? 1.0f : -1.0f);
        const float fy = (1.0f - std::fabs(x)) * (y >= 0.0f ? 1.0f : -1.0f);
        x = fx;
        y = fy;
    }
    const unsigned int qx = static_cast<unsigned int>(static_cast<int>(std::floor(x * 32767.0f + 0.5f))) & 0xFFFFu;
    const unsigned int qy = static_cast<unsigned int>(static_cast<int>(std::floor(y * 32767.0f + 0.5f))) & 0xFFFFu;
    return qx | (qy << 16);
}

struct Constants
{
    float        right[4];        // clip x = dot(p, xyz) + w
    float        up[4];
    float        forward[4];      // depth toward the light, metres
    float        light[4];        // the light's direction as given; w: the response power
    float        sun[4];          // the sun's direction; w: 1 when the term is darkened by it
    float        pixels;          // the tile's side
    float        viewDistance;
    float        clearance;
    float        gradientScale;   // (pixels per metre) squared
    unsigned int capacity;
    unsigned int first;
    unsigned int end;
    unsigned int listOffset;
    float        weight;          // one direction's share of the visibility
    float        intensity;
    float        shadowIntensity;
    float        softness;
    unsigned int noPhongAngle;
    unsigned int thresholdTerm;
    unsigned int sky;
    float        alphaThreshold;
    unsigned int firstTriangle;   // the drawn range's, in the scene's triangle normals
    float        slopeScale;      // a triangle's slope in clip units to metres of depth per pixel
    unsigned int oneSided;
    unsigned int unused;
};

const char kCommon[] =
    "cbuffer C : register(b0) {\n"
    "  float4 right; float4 up; float4 fwd; float4 light; float4 sun;\n"
    "  float pixels; float viewDistance; float clearance; float gradientScale;\n"
    "  uint capacity; uint first; uint end; uint listOffset;\n"
    "  float weight; float intensity; float shadowIntensity; float softness;\n"
    "  uint noPhongAngle; uint thresholdTerm; uint sky; float alphaThreshold;\n"
    "  uint firstTriangle; float slopeScale; uint oneSided; uint unused; };\n"
    "struct Node { float t; uint gradient; uint next; };\n"
    "struct Sample { float3 position; uint normal; };\n"
    "float3 unpackNormal(uint v) {\n"
    "  float2 e = float2((int)(v << 16) >> 16, (int)v >> 16) / 32767.0;\n"
    "  float3 n = float3(e, 1 - abs(e.x) - abs(e.y));\n"
    "  if (n.z < 0) n.xy = (1 - abs(n.yx)) * float2(n.x >= 0 ? 1 : -1, n.y >= 0 ? 1 : -1);\n"
    "  return normalize(n); }\n";

const char kVertexShader[] =
    "struct Out { float4 h : SV_Position; float t : T; float2 uv : UV; };\n"
    "Out main(float3 p : P, float2 uv : UV) { Out o;\n"
    "  o.h = float4(dot(p, right.xyz) + right.w, dot(p, up.xyz) + up.w, 0.5, 1);\n"
    "  o.t = dot(p, fwd.xyz) + fwd.w; o.uv = uv; return o; }\n";

// Every covered pixel prepends the surface's depth and its slope, so the sample side evaluates the surface's
// plane at the sample itself and not at the pixel's centre. The slope comes from the triangle's own normal:
// ddx/ddy are wrong along triangle edges on real hardware (measured on an RTX 4070 Ti, right on WARP), which
// striped open ground with shadows.
const char kPixelShader[] =
    "struct In { float4 h : SV_Position; float t : T; float2 uv : UV; };\n"
    "StructuredBuffer<uint> normals : register(t1);\n"
    "RWTexture2D<uint> heads : register(u0); RWStructuredBuffer<Node> nodes : register(u1);\n"
    "#if ALPHA\n"
    "Texture2D<float> coverage : register(t0); SamplerState wrap : register(s0);\n"
    "#endif\n"
    "void main(In i, uint triangleId : SV_PrimitiveID) {\n"
    "#if ALPHA\n"
    "  if (coverage.SampleLevel(wrap, i.uv, 0) <= alphaThreshold) discard;\n"
    "#endif\n"
    "  float3 a = unpackNormal(normals[firstTriangle + triangleId]); float along = dot(a, fwd.xyz);\n"
    "  if (oneSided && along >= 0) return;\n"
    "  uint k = nodes.IncrementCounter(); if (k >= capacity) return;\n"
    "  along = along < 0 ? min(along, -1e-6) : max(along, 1e-6);\n"
    "  float2 g = clamp(float2(-dot(a, right.xyz), dot(a, up.xyz)) / along * slopeScale, -60000, 60000);\n"
    "  Node n; n.t = i.t; n.gradient = f32tof16(g.x) | (f32tof16(g.y) << 16);\n"
    "  InterlockedExchange(heads[uint2(i.h.xy)], k + 1, n.next); nodes[k] = n; }\n";

// One direction over the chunks the tile touches: a sample is lit when no surface of its pixel lies between it
// and the light's view distance. The clearance is measured across the surface, not along the ray, so a low
// light does not turn millimetres of terrain into a shadow.
const char kTraceShader[] =
    "StructuredBuffer<Sample> samples : register(t0); Texture2D<uint> heads : register(t1);\n"
    "StructuredBuffer<Node> nodes : register(t2); StructuredBuffer<uint> chunks : register(t3);\n"
    "RWStructuredBuffer<float> visibility : register(u0);\n"
    "[numthreads(256, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
    "  uint i = chunks[listOffset + id.x / CHUNK] * CHUNK + id.x % CHUNK;\n"
    "  if (i < first || i >= end) return;\n"
    "  Sample s = samples[i]; if (dot(unpackNormal(s.normal), light.xyz) <= 0) return;\n"
    "  float2 c = float2(dot(s.position, right.xyz) + right.w, dot(s.position, up.xyz) + up.w);\n"
    "  float2 p = float2(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5) * pixels;\n"
    "  if (any(p < 0) || any(p >= pixels)) return;\n"
    "  uint2 pixel = uint2(p); float2 d = p - (pixel + 0.5);\n"
    "  float t = dot(s.position, fwd.xyz) + fwd.w; float lit = 1; uint k = heads[pixel];\n"
    "  [loop] for (uint guard = 0; k != 0 && guard < 1024; ++guard) {\n"
    "    Node n = nodes[k - 1]; float2 g = float2(f16tof32(n.gradient), f16tof32(n.gradient >> 16));\n"
    "    float h = n.t + dot(g, d) - t;\n"
    "    if (h < viewDistance && h * rsqrt(1 + dot(g, g) * gradientScale) > clearance) { lit = 0; break; }\n"
    "    k = n.next; }\n"
    "  visibility[i] += lit * weight; }\n";

// The light's contribution from the mean visibility, as traceIntensity sums it, and the visibility cleared.
const char kResolveShader[] =
    "StructuredBuffer<Sample> samples : register(t0); StructuredBuffer<uint> chunks : register(t3);\n"
    "RWStructuredBuffer<float> visibility : register(u0); RWStructuredBuffer<float2> sums : register(u1);\n"
    "float response(float f) { return f <= 0 ? 0 : saturate(light.w == 1 ? f : pow(f, light.w)); }\n"
    "[numthreads(256, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
    "  uint i = chunks[listOffset + id.x / CHUNK] * CHUNK + id.x % CHUNK;\n"
    "  if (i < first || i >= end) return;\n"
    "  float lit = saturate(visibility[i]); visibility[i] = 0;\n"
    "  float3 n = unpackNormal(samples[i].normal); float facing = dot(n, light.xyz); if (facing <= 0) return;\n"
    "  float term = noPhongAngle ? (facing > 0.1 ? 1 : 0) : response(facing);\n"
    "  if (sun.w != 0) term *= 1 - (noPhongAngle ? (dot(n, sun.xyz) > 0.1 ? 1 : 0) : response(dot(n, sun.xyz)));\n"
    "  if (thresholdTerm) term = term < 0.1 ? 0 : 1;\n"
    "  float add = intensity > 0 ? (term + softness) / (softness + 1) * intensity * lit\n"
    "                            : -saturate((1 - lit) * shadowIntensity);\n"
    "  sums[i] += sky ? float2(0, add) : float2(add, 0); }\n";

// The scene around a point: 90 degree faces, the nearest surface's distance in each texel.
const char kFaceVertexShader[] =
    "struct Out { float4 h : SV_Position; float3 p : T; float2 uv : UV; };\n"
    "Out main(float3 p : P, float2 uv : UV) { Out o; o.p = p - light.xyz; o.uv = uv;\n"
    "  float z = dot(o.p, fwd.xyz); o.h = float4(dot(o.p, right.xyz), dot(o.p, up.xyz), z - 0.01, z); return o; }\n";

const char kFacePixelShader[] =
    "struct In { float4 h : SV_Position; float3 p : T; float2 uv : UV; };\n"
    "StructuredBuffer<uint> normals : register(t1);\n"
    "#if ALPHA\n"
    "Texture2D<float> coverage : register(t0); SamplerState wrap : register(s0);\n"
    "#endif\n"
    "float main(In i, uint triangleId : SV_PrimitiveID) : SV_Target {\n"
    "#if ALPHA\n"
    "  if (coverage.SampleLevel(wrap, i.uv, 0) <= alphaThreshold) discard;\n"
    "#endif\n"
    "  if (oneSided && dot(unpackNormal(normals[firstTriangle + triangleId]), i.p) <= 0) discard;\n"
    "  return length(i.p); }\n";

typedef HRESULT (WINAPI* CompileFn)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR,
                                    LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);

template <class T> inline void drop(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

std::string failure(const char* what, HRESULT result)
{
    char text[160];
    std::snprintf(text, sizeof(text), "%s failed (0x%08lX)", what, static_cast<unsigned long>(result));
    return text;
}

struct Box
{
    float low[3];
    float high[3];
};

inline void clearBox(Box& box)
{
    for (int i = 0; i < 3; ++i)
    {
        box.low[i] = 3.0e38f;
        box.high[i] = -3.0e38f;
    }
}

// The box's extent along `axis`.
inline void project(const Box& box, const Vector& axis, float& low, float& high)
{
    const float centre = 0.5f * ((box.low[0] + box.high[0]) * axis.x + (box.low[1] + box.high[1]) * axis.y
                                 + (box.low[2] + box.high[2]) * axis.z);
    const float half = 0.5f * ((box.high[0] - box.low[0]) * std::fabs(axis.x)
                               + (box.high[1] - box.low[1]) * std::fabs(axis.y)
                               + (box.high[2] - box.low[2]) * std::fabs(axis.z));
    low = centre - half;
    high = centre + half;
}

} // anonymous namespace


struct DirectionTracer::State
{
    State()
        : direct3d(0), compiler(0), device(0), context(0), clearing(0), vertexShader(0), solidShader(0), alphaShader(0),
          traceShader(0), resolveShader(0), faceVertexShader(0), faceSolidShader(0), faceAlphaShader(0), face(0),
          faceTarget(0), faceRead(0), faceDepth(0), faceDepthTarget(0), faceSize(0), layout(0), raster(0), wrap(0), constants(0), heads(0), headsView(0),
          headsAccess(0), nodes(0), nodesView(0), nodesAccess(0), counts(0), countsRead(0), vertices(0), indices(0),
          normals(0), normalsView(0),
          samples(0), samplesView(0), visibility(0), visibilityAccess(0), sums(0), sumsAccess(0), sumsRead(0),
          chunkList(0), chunkListView(0), chunkListCapacity(0), capacity(0), sampleLimit(0), sampleCount(0),
          sampleRoom(0), tileSize(kMaxTileSize), passes(0), peak(0)
    {
        origin = make(0.0f, 0.0f, 0.0f);
    }

    ~State()
    {
        releaseScene();
        releaseSamples();
        drop(chunkListView); drop(chunkList);
        drop(countsRead); drop(counts);
        drop(nodesAccess); drop(nodesView); drop(nodes);
        drop(headsAccess); drop(headsView); drop(heads);
        drop(constants); drop(wrap); drop(raster); drop(layout);
        releaseFace();
        drop(faceAlphaShader); drop(faceSolidShader); drop(faceVertexShader);
        drop(resolveShader); drop(traceShader); drop(alphaShader); drop(solidShader); drop(vertexShader);
        if (context)
        {
            context->ClearState();
            context->Flush();
        }
        drop(clearing); drop(context);
        drop(device);
        if (compiler)
            FreeLibrary(compiler);
        if (direct3d)
            FreeLibrary(direct3d);
    }

    void releaseScene()
    {
        drop(vertices);
        drop(indices);
        drop(normalsView);
        drop(normals);
        for (size_t i = 0; i < textures.size(); ++i)
            drop(textures[i]);
        textures.clear();
        thresholds.clear();
        ranges.clear();
    }

    void releaseFace()
    {
        drop(faceDepthTarget); drop(faceDepth); drop(faceRead); drop(faceTarget); drop(face);
        faceSize = 0;
    }

    // The targets of one face of `size` texels a side.
    bool makeFace(unsigned int size, std::string& error)
    {
        if (size == faceSize)
            return true;
        releaseFace();
        D3D11_TEXTURE2D_DESC desc;
        std::memset(&desc, 0, sizeof(desc));
        desc.Width = desc.Height = size;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        D3D11_TEXTURE2D_DESC depth = desc;
        depth.Format = DXGI_FORMAT_D32_FLOAT;
        depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        D3D11_TEXTURE2D_DESC read = desc;
        read.BindFlags = 0;
        read.Usage = D3D11_USAGE_STAGING;
        read.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        HRESULT result = device->CreateTexture2D(&desc, 0, &face);
        if (SUCCEEDED(result))
            result = device->CreateRenderTargetView(face, 0, &faceTarget);
        if (SUCCEEDED(result))
            result = device->CreateTexture2D(&depth, 0, &faceDepth);
        if (SUCCEEDED(result))
            result = device->CreateDepthStencilView(faceDepth, 0, &faceDepthTarget);
        if (SUCCEEDED(result))
            result = device->CreateTexture2D(&read, 0, &faceRead);
        if (FAILED(result))
        {
            error = failure("a lamp's depth target", result);
            releaseFace();
            return false;
        }
        faceSize = size;
        return true;
    }

    void releaseSamples()
    {
        drop(samplesView); drop(samples);
        drop(visibilityAccess); drop(visibility);
        drop(sumsAccess); drop(sums); drop(sumsRead);
        sampleRoom = 0;
    }

    bool buffer(unsigned long long bytes, UINT bind, UINT stride, UINT misc, D3D11_USAGE usage, UINT cpu,
                const void* data, ID3D11Buffer** out, const char* what, std::string& error)
    {
        if (bytes > 0xFFFFFFFFull)
        {
            error = std::string(what) + " is too large";
            return false;
        }
        D3D11_BUFFER_DESC desc;
        std::memset(&desc, 0, sizeof(desc));
        desc.ByteWidth = static_cast<UINT>(bytes);
        desc.Usage = usage;
        desc.BindFlags = bind;
        desc.CPUAccessFlags = cpu;
        desc.MiscFlags = misc;
        desc.StructureByteStride = stride;
        D3D11_SUBRESOURCE_DATA initial;
        std::memset(&initial, 0, sizeof(initial));
        initial.pSysMem = data;
        const HRESULT result = device->CreateBuffer(&desc, data ? &initial : 0, out);
        if (FAILED(result))
            error = failure(what, result);
        return SUCCEEDED(result);
    }

    bool structured(unsigned int count, unsigned int stride, bool write, bool counter, ID3D11Buffer** out,
                    ID3D11ShaderResourceView** view, ID3D11UnorderedAccessView** access, const char* what,
                    std::string& error)
    {
        if (!buffer(static_cast<unsigned long long>(count) * stride,
                    (view ? D3D11_BIND_SHADER_RESOURCE : 0) | (write ? D3D11_BIND_UNORDERED_ACCESS : 0), stride,
                    D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, D3D11_USAGE_DEFAULT, 0, 0, out, what, error))
            return false;
        HRESULT result = S_OK;
        if (view)
            result = device->CreateShaderResourceView(*out, 0, view);
        if (SUCCEEDED(result) && write)
        {
            D3D11_UNORDERED_ACCESS_VIEW_DESC desc;
            std::memset(&desc, 0, sizeof(desc));
            desc.Format = DXGI_FORMAT_UNKNOWN;
            desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            desc.Buffer.NumElements = count;
            desc.Buffer.Flags = counter ? D3D11_BUFFER_UAV_FLAG_COUNTER : 0;
            result = device->CreateUnorderedAccessView(*out, &desc, access);
        }
        if (FAILED(result))
            error = failure(what, result);
        return SUCCEEDED(result);
    }

    bool compile(CompileFn fn, const char* body, const char* target, const char* alpha, ID3DBlob** out,
                 std::string& error)
    {
        char chunk[16];
        std::snprintf(chunk, sizeof(chunk), "%u", kChunkSamples);
        const D3D_SHADER_MACRO macros[] = { { "CHUNK", chunk }, { "ALPHA", alpha }, { 0, 0 } };
        const std::string source = std::string(kCommon) + body;
        ID3DBlob* messages = 0;
        const HRESULT result = fn(source.c_str(), source.size(), "DirectionTracer", macros, 0, "main", target,
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &messages);
        if (FAILED(result))
            error = failure("the shader compilation", result)
                  + (messages ? std::string(": ") + static_cast<const char*>(messages->GetBufferPointer())
                              : std::string());
        drop(messages);
        return SUCCEEDED(result);
    }

    // The card's own memory, which sizes the buffers; a software or shared-memory device counts as 1 GB.
    unsigned long long videoMemory(bool software)
    {
        unsigned long long memory = 1ull << 30;
        IDXGIDevice* dxgi = 0;
        if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi))))
            return memory;
        IDXGIAdapter* adapter = 0;
        DXGI_ADAPTER_DESC desc;
        if (SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&desc)))
        {
            for (size_t i = 0; i < 128 && desc.Description[i]; ++i)
                name += desc.Description[i] < 128 ? static_cast<char>(desc.Description[i]) : '?';
            if (!software && desc.DedicatedVideoMemory > memory)
                memory = desc.DedicatedVideoMemory;
        }
        drop(adapter);
        drop(dxgi);
        return memory;
    }

    HRESULT createStates()
    {
        D3D11_RASTERIZER_DESC rasterDesc;
        std::memset(&rasterDesc, 0, sizeof(rasterDesc));
        rasterDesc.FillMode = D3D11_FILL_SOLID;
        rasterDesc.CullMode = D3D11_CULL_NONE;
        rasterDesc.DepthClipEnable = TRUE;
        rasterDesc.ScissorEnable = TRUE;
        D3D11_SAMPLER_DESC samplerDesc;
        std::memset(&samplerDesc, 0, sizeof(samplerDesc));
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        D3D11_TEXTURE2D_DESC headDesc;
        std::memset(&headDesc, 0, sizeof(headDesc));
        headDesc.Width = headDesc.Height = kMaxTileSize;
        headDesc.MipLevels = headDesc.ArraySize = 1;
        headDesc.Format = DXGI_FORMAT_R32_UINT;
        headDesc.SampleDesc.Count = 1;
        headDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        HRESULT result = device->CreateRasterizerState(&rasterDesc, &raster);
        if (SUCCEEDED(result))
            result = device->CreateSamplerState(&samplerDesc, &wrap);
        if (SUCCEEDED(result))
            result = device->CreateTexture2D(&headDesc, 0, &heads);
        if (SUCCEEDED(result))
            result = device->CreateShaderResourceView(heads, 0, &headsView);
        if (SUCCEEDED(result))
            result = device->CreateUnorderedAccessView(heads, 0, &headsAccess);
        return result;
    }

    bool createShaders(CompileFn fn, std::string& error)
    {
        ID3DBlob* vertex = 0;
        ID3DBlob* solid = 0;
        ID3DBlob* alpha = 0;
        ID3DBlob* traced = 0;
        ID3DBlob* resolved = 0;
        ID3DBlob* around = 0;
        ID3DBlob* aroundSolid = 0;
        ID3DBlob* aroundAlpha = 0;
        bool ok = compile(fn, kVertexShader, "vs_5_0", "0", &vertex, error)
               && compile(fn, kPixelShader, "ps_5_0", "0", &solid, error)
               && compile(fn, kPixelShader, "ps_5_0", "1", &alpha, error)
               && compile(fn, kTraceShader, "cs_5_0", "0", &traced, error)
               && compile(fn, kResolveShader, "cs_5_0", "0", &resolved, error)
               && compile(fn, kFaceVertexShader, "vs_5_0", "0", &around, error)
               && compile(fn, kFacePixelShader, "ps_5_0", "0", &aroundSolid, error)
               && compile(fn, kFacePixelShader, "ps_5_0", "1", &aroundAlpha, error);
        if (ok)
        {
            const D3D11_INPUT_ELEMENT_DESC elements[2] = {
                { "P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "UV", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
            HRESULT result = device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), 0,
                                                        &vertexShader);
            if (SUCCEEDED(result))
                result = device->CreatePixelShader(solid->GetBufferPointer(), solid->GetBufferSize(), 0, &solidShader);
            if (SUCCEEDED(result))
                result = device->CreatePixelShader(alpha->GetBufferPointer(), alpha->GetBufferSize(), 0, &alphaShader);
            if (SUCCEEDED(result))
                result = device->CreateComputeShader(traced->GetBufferPointer(), traced->GetBufferSize(), 0,
                                                     &traceShader);
            if (SUCCEEDED(result))
                result = device->CreateComputeShader(resolved->GetBufferPointer(), resolved->GetBufferSize(), 0,
                                                     &resolveShader);
            if (SUCCEEDED(result))
                result = device->CreateVertexShader(around->GetBufferPointer(), around->GetBufferSize(), 0,
                                                    &faceVertexShader);
            if (SUCCEEDED(result))
                result = device->CreatePixelShader(aroundSolid->GetBufferPointer(), aroundSolid->GetBufferSize(), 0,
                                                   &faceSolidShader);
            if (SUCCEEDED(result))
                result = device->CreatePixelShader(aroundAlpha->GetBufferPointer(), aroundAlpha->GetBufferSize(), 0,
                                                   &faceAlphaShader);
            if (SUCCEEDED(result))
                result = device->CreateInputLayout(elements, 2, vertex->GetBufferPointer(), vertex->GetBufferSize(),
                                                   &layout);
            if (SUCCEEDED(result))
                result = createStates();
            if (FAILED(result))
            {
                error = failure("creating the tracer's shaders", result);
                ok = false;
            }
        }
        drop(vertex); drop(solid); drop(alpha); drop(traced); drop(resolved);
        drop(around); drop(aroundSolid); drop(aroundAlpha);
        return ok;
    }

    bool init(bool software, std::string& error)
    {
        direct3d = LoadLibraryA("d3d11.dll");
        compiler = LoadLibraryA("d3dcompiler_47.dll");
        const PFN_D3D11_CREATE_DEVICE createDevice = direct3d
            ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(direct3d, "D3D11CreateDevice")) : 0;
        const CompileFn compileFn = compiler
            ? reinterpret_cast<CompileFn>(GetProcAddress(compiler, "D3DCompile")) : 0;
        if (!createDevice || !compileFn)
        {
            error = createDevice ? "d3dcompiler_47.dll is missing" : "Direct3D 11 is missing";
            return false;
        }
        const D3D_FEATURE_LEVEL wanted = D3D_FEATURE_LEVEL_11_0;
        D3D_FEATURE_LEVEL got;
        const HRESULT result = createDevice(0, software ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, 0, 0,
                                            &wanted, 1, D3D11_SDK_VERSION, &device, &got, &context);
        if (FAILED(result))
        {
            error = failure("D3D11CreateDevice", result);
            return false;
        }
        D3D11_FEATURE_DATA_D3D11_OPTIONS options;
        std::memset(&options, 0, sizeof(options));
        if (SUCCEEDED(device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof(options))) && options.ClearView
            && FAILED(context->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(&clearing))))
            clearing = 0;
        const unsigned long long memory = videoMemory(software);
        const unsigned long long sampleMemory = memory / 4 / (kSampleBytes + 4 + 8);
        capacity = static_cast<unsigned int>(std::min<unsigned long long>(memory / 3 / kNodeBytes, 96000000ull));
        sampleLimit = static_cast<unsigned int>(std::min<unsigned long long>(
            sampleMemory, sizeof(void*) == 4 ? 8ull << 20 : 72ull << 20));
        sampleLimit -= sampleLimit % kChunkSamples;
        return createShaders(compileFn, error)
            && buffer(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, 0, 0, D3D11_USAGE_DEFAULT, 0, 0, &constants,
                      "the constant buffer", error)
            && structured(capacity, kNodeBytes, true, true, &nodes, &nodesView, &nodesAccess, "the fragment buffer",
                          error)
            && buffer(4 * kCountSlots, 0, 0, 0, D3D11_USAGE_DEFAULT, 0, 0, &counts, "the count buffer", error)
            && buffer(4 * kCountSlots, 0, 0, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ, 0, &countsRead,
                      "the count read-back", error);
    }

    bool growChunkList(unsigned int count, std::string& error)
    {
        if (count <= chunkListCapacity)
            return true;
        drop(chunkListView);
        drop(chunkList);
        chunkListCapacity = 0;
        if (!buffer(4ull * count, D3D11_BIND_SHADER_RESOURCE, 4, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,
                    D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE, 0, &chunkList, "the chunk list", error))
            return false;
        const HRESULT result = device->CreateShaderResourceView(chunkList, 0, &chunkListView);
        if (FAILED(result))
        {
            error = failure("the chunk list", result);
            return false;
        }
        chunkListCapacity = count;
        return true;
    }

    bool uploadChunks(std::string& error)
    {
        D3D11_MAPPED_SUBRESOURCE mapped;
        const HRESULT result = context->Map(chunkList, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result))
        {
            error = failure("filling the chunk list", result);
            return false;
        }
        std::memcpy(mapped.pData, visible.data(), 4 * visible.size());
        context->Unmap(chunkList, 0);
        return true;
    }

    void dispatchChunks(Constants& c)
    {
        const unsigned int count = static_cast<unsigned int>(visible.size());
        for (unsigned int offset = 0; offset < count; offset += kChunksPerCall)
        {
            c.listOffset = offset;
            context->UpdateSubresource(constants, 0, 0, &c, 0, 0);
            context->Dispatch(std::min(kChunksPerCall, count - offset) * kGroupsPerChunk, 1, 1);
        }
    }

    void unbind()
    {
        ID3D11ShaderResourceView* const noViews[4] = { 0, 0, 0, 0 };
        ID3D11UnorderedAccessView* const noAccess[2] = { 0, 0 };
        context->CSSetShaderResources(0, 4, noViews);
        context->CSSetUnorderedAccessViews(0, 2, noAccess, 0);
        context->PSSetShaderResources(0, 2, noViews);
        context->OMSetRenderTargetsAndUnorderedAccessViews(0, 0, 0, 0, 2, noAccess, 0);
    }

    // Reads back the fragment counts of the last `used` passes; lowers `fits` when one overflowed.
    bool readCounts(unsigned int used, bool& fits, std::string& error)
    {
        if (!used)
            return true;
        context->CopyResource(countsRead, counts);
        D3D11_MAPPED_SUBRESOURCE mapped;
        const HRESULT result = context->Map(countsRead, 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(result))
        {
            error = failure("reading the fragment counts", result);
            return false;
        }
        const unsigned int* const values = static_cast<const unsigned int*>(mapped.pData);
        for (unsigned int i = 0; i < used; ++i)
        {
            peak = std::max(peak, values[i]);
            if (values[i] > capacity)
                fits = false;
        }
        context->Unmap(countsRead, 0);
        return true;
    }

    // The scene's ranges sharing a bit with `mask`, into the fragment lists of the tile `c` describes.
    // Only the pixels of `area` are cleared and drawn.
    void rasterise(Constants& c, unsigned int mask, const D3D11_RECT& area)
    {
        const UINT zero[4] = { 0, 0, 0, 0 };
        const D3D11_VIEWPORT viewport = { 0.0f, 0.0f, c.pixels, c.pixels, 0.0f, 1.0f };
        ID3D11UnorderedAccessView* const targets[2] = { headsAccess, nodesAccess };
        const UINT counters[2] = { 0, 0 };
        const FLOAT none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        unbind();
        if (clearing)
            clearing->ClearView(headsAccess, none, &area, 1);
        else
            context->ClearUnorderedAccessViewUint(headsAccess, zero);
        context->OMSetRenderTargetsAndUnorderedAccessViews(0, 0, 0, 0, 2, targets, counters);
        context->RSSetViewports(1, &viewport);
        context->RSSetScissorRects(1, &area);
        draw(c, mask, vertexShader, solidShader, alphaShader);
    }

    // Draws the ranges sharing a bit with `mask` into the bound targets.
    void draw(Constants& c, unsigned int mask, ID3D11VertexShader* vertex, ID3D11PixelShader* solid,
              ID3D11PixelShader* alpha)
    {
        const UINT stride = sizeof(TracerVertex);
        const UINT offset = 0;
        context->RSSetState(raster);
        context->IASetInputLayout(layout);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
        context->IASetIndexBuffer(indices, DXGI_FORMAT_R32_UINT, 0);
        context->VSSetShader(vertex, 0, 0);
        context->VSSetConstantBuffers(0, 1, &constants);
        context->PSSetConstantBuffers(0, 1, &constants);
        context->PSSetSamplers(0, 1, &wrap);
        context->PSSetShaderResources(1, 1, &normalsView);
        for (size_t r = 0; r < ranges.size(); ++r)
        {
            const TracerRange& range = ranges[r];
            if (!(range.mask & mask) || !range.indexCount)
                continue;
            c.firstTriangle = range.firstIndex / 3;
            c.oneSided = range.oneSided ? 1u : 0u;
            c.alphaThreshold = range.alphaTexture >= 0 ? thresholds[range.alphaTexture] : 0.0f;
            context->UpdateSubresource(constants, 0, 0, &c, 0, 0);
            if (range.alphaTexture >= 0)
            {
                context->PSSetShaderResources(0, 1, &textures[range.alphaTexture]);
                context->PSSetShader(alpha, 0, 0);
            }
            else
                context->PSSetShader(solid, 0, 0);
            context->DrawIndexed(range.indexCount, range.firstIndex, 0);
        }
    }

    // Tests the visible chunks' samples against the fragment lists.
    bool test(Constants& c, std::string& error)
    {
        unbind();
        if (!uploadChunks(error))
            return false;
        ID3D11ShaderResourceView* const views[4] = { samplesView, headsView, nodesView, chunkListView };
        context->CSSetShader(traceShader, 0, 0);
        context->CSSetConstantBuffers(0, 1, &constants);
        context->CSSetShaderResources(0, 4, views);
        context->CSSetUnorderedAccessViews(0, 1, &visibilityAccess, 0);
        dispatchChunks(c);
        context->Flush();
        return true;
    }

    bool resolve(Constants& c, const std::vector<TracerSampleGroup>& groups, std::string& error)
    {
        ID3D11ShaderResourceView* const views[4] = { samplesView, 0, 0, chunkListView };
        ID3D11UnorderedAccessView* const access[2] = { visibilityAccess, sumsAccess };
        for (size_t g = 0; g < groups.size(); ++g)
        {
            if (!groups[g].count)
                continue;
            c.first = groups[g].first;
            c.end = groups[g].first + groups[g].count;
            visible.clear();
            for (unsigned int chunk = c.first / kChunkSamples; chunk * kChunkSamples < c.end; ++chunk)
                visible.push_back(chunk);
            unbind();
            if (!uploadChunks(error))
                return false;
            context->CSSetShader(resolveShader, 0, 0);
            context->CSSetConstantBuffers(0, 1, &constants);
            context->CSSetShaderResources(0, 4, views);
            context->CSSetUnorderedAccessViews(0, 2, access, 0);
            dispatchChunks(c);
        }
        unbind();
        context->Flush();
        return true;
    }

    HMODULE                    direct3d;
    HMODULE                    compiler;
    ID3D11Device*              device;
    ID3D11DeviceContext*       context;
    ID3D11DeviceContext1*      clearing;            // the same, where it can clear a rectangle; 0 elsewhere
    ID3D11VertexShader*        vertexShader;
    ID3D11PixelShader*         solidShader;
    ID3D11PixelShader*         alphaShader;
    ID3D11ComputeShader*       traceShader;
    ID3D11ComputeShader*       resolveShader;
    ID3D11InputLayout*         layout;
    ID3D11RasterizerState*     raster;
    ID3D11SamplerState*        wrap;
    ID3D11VertexShader*        faceVertexShader;
    ID3D11PixelShader*         faceSolidShader;
    ID3D11PixelShader*         faceAlphaShader;
    ID3D11Texture2D*           face;                // distancesAround's target
    ID3D11RenderTargetView*    faceTarget;
    ID3D11Texture2D*           faceRead;
    ID3D11Texture2D*           faceDepth;
    ID3D11DepthStencilView*    faceDepthTarget;
    unsigned int               faceSize;
    ID3D11Buffer*              constants;
    ID3D11Texture2D*           heads;               // per pixel, 1 + its last fragment's node, 0 for none
    ID3D11ShaderResourceView*  headsView;
    ID3D11UnorderedAccessView* headsAccess;
    ID3D11Buffer*              nodes;
    ID3D11ShaderResourceView*  nodesView;
    ID3D11UnorderedAccessView* nodesAccess;
    ID3D11Buffer*              counts;
    ID3D11Buffer*              countsRead;
    ID3D11Buffer*              vertices;
    ID3D11Buffer*              indices;
    ID3D11Buffer*              normals;             // one packed normal per scene triangle
    ID3D11ShaderResourceView*  normalsView;
    ID3D11Buffer*              samples;
    ID3D11ShaderResourceView*  samplesView;
    ID3D11Buffer*              visibility;
    ID3D11UnorderedAccessView* visibilityAccess;
    ID3D11Buffer*              sums;
    ID3D11UnorderedAccessView* sumsAccess;
    ID3D11Buffer*              sumsRead;
    ID3D11Buffer*              chunkList;
    ID3D11ShaderResourceView*  chunkListView;
    unsigned int               chunkListCapacity;

    std::vector<TracerRange>               ranges;
    std::vector<ID3D11ShaderResourceView*> textures;
    std::vector<float>                     thresholds;
    std::vector<Box>                       chunkBoxes;
    std::vector<unsigned int>              visible;  // the chunks of the pass at hand
    Vector                                 origin;   // the scene's centre: depths are measured from it
    std::string                            name;
    unsigned int                           capacity; // fragments one tile may hold
    unsigned int                           sampleLimit;
    unsigned int                           sampleCount;
    unsigned int                           sampleRoom;
    unsigned int                           tileSize; // pixels; halved when a tile overflowed
    unsigned int                           passes;
    unsigned int                           peak;
};


TracerLight::TracerLight()
    : fovDegrees(0.0f), viewDistance(500.0f), intensity(1.0f), shadowIntensity(1.0f), softness(0.0f),
      responsePower(1.0f), noPhongAngle(false), thresholdTerm(false), darkenedBySun(false), sky(false), mask(~0u),
      directions(64), texel(0.125f)
{
    direction[0] = 0.0f; direction[1] = 1.0f; direction[2] = 0.0f;
    sunDirection[0] = 0.0f; sunDirection[1] = 1.0f; sunDirection[2] = 0.0f;
}

DirectionTracer* DirectionTracer::create(bool software, std::string& error)
{
    State* const state = new State();
    if (!state->init(software, error))
    {
        delete state;
        return 0;
    }
    return new DirectionTracer(state);
}

DirectionTracer::DirectionTracer(State* state) : m_state(state) {}
DirectionTracer::~DirectionTracer() { delete m_state; }

unsigned int DirectionTracer::maxSamples() const { return m_state->sampleLimit; }
unsigned int DirectionTracer::passCount() const { return m_state->passes; }
unsigned int DirectionTracer::peakFragments() const { return m_state->peak; }
const std::string& DirectionTracer::deviceName() const { return m_state->name; }

bool DirectionTracer::setScene(const TracerScene& scene, std::string& error)
{
    State& s = *m_state;
    s.releaseScene();
    if (scene.vertices.empty() || scene.indices.empty())
    {
        error = "the scene has no geometry";
        return false;
    }
    for (size_t i = 0; i < scene.ranges.size(); ++i)
    {
        const TracerRange& range = scene.ranges[i];
        if (range.firstIndex % 3 || range.indexCount % 3 || range.firstIndex > scene.indices.size()
            || range.indexCount > scene.indices.size() - range.firstIndex
            || range.alphaTexture >= static_cast<int>(scene.textures.size()))
        {
            error = "a scene range lies outside its arrays";
            return false;
        }
    }
    Box box;
    clearBox(box);
    for (size_t i = 0; i < scene.vertices.size(); ++i)
    {
        const float* const p = &scene.vertices[i].x;
        for (int k = 0; k < 3; ++k)
        {
            box.low[k] = std::min(box.low[k], p[k]);
            box.high[k] = std::max(box.high[k], p[k]);
        }
    }
    s.origin = make(0.5f * (box.low[0] + box.high[0]), 0.5f * (box.low[1] + box.high[1]),
                    0.5f * (box.low[2] + box.high[2]));
    if (!s.buffer(scene.vertices.size() * static_cast<unsigned long long>(sizeof(TracerVertex)),
                  D3D11_BIND_VERTEX_BUFFER, 0, 0, D3D11_USAGE_IMMUTABLE, 0, scene.vertices.data(), &s.vertices,
                  "the scene's vertex buffer", error)
        || !s.buffer(scene.indices.size() * 4ull, D3D11_BIND_INDEX_BUFFER, 0, 0, D3D11_USAGE_IMMUTABLE, 0,
                     scene.indices.data(), &s.indices, "the scene's index buffer", error))
        return false;
    std::vector<unsigned int> normals(scene.indices.size() / 3);
    for (size_t i = 0; i < normals.size(); ++i)
    {
        Vector corners[3];
        for (int k = 0; k < 3; ++k)
        {
            if (scene.indices[3 * i + k] >= scene.vertices.size())
            {
                error = "a scene index lies outside the vertices";
                return false;
            }
            const TracerVertex& v = scene.vertices[scene.indices[3 * i + k]];
            corners[k] = make(v.x, v.y, v.z);
        }
        const Vector n = normalised(cross(
            make(corners[1].x - corners[0].x, corners[1].y - corners[0].y, corners[1].z - corners[0].z),
            make(corners[2].x - corners[0].x, corners[2].y - corners[0].y, corners[2].z - corners[0].z)));
        normals[i] = packNormal(&n.x);
    }
    if (!s.buffer(normals.size() * 4ull, D3D11_BIND_SHADER_RESOURCE, 4, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,
                  D3D11_USAGE_IMMUTABLE, 0, normals.data(), &s.normals, "the scene's normals", error))
        return false;
    const HRESULT viewed = s.device->CreateShaderResourceView(s.normals, 0, &s.normalsView);
    if (FAILED(viewed))
    {
        error = failure("the scene's normals", viewed);
        return false;
    }
    for (size_t i = 0; i < scene.textures.size(); ++i)
    {
        const TracerAlphaTexture& texture = scene.textures[i];
        if (!texture.width || !texture.height
            || texture.alpha.size() != static_cast<size_t>(texture.width) * texture.height)
        {
            error = "an alpha texture has the wrong size";
            return false;
        }
        D3D11_TEXTURE2D_DESC desc;
        std::memset(&desc, 0, sizeof(desc));
        desc.Width = texture.width;
        desc.Height = texture.height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data;
        std::memset(&data, 0, sizeof(data));
        data.pSysMem = texture.alpha.data();
        data.SysMemPitch = texture.width;
        ID3D11Texture2D* created = 0;
        ID3D11ShaderResourceView* view = 0;
        HRESULT result = s.device->CreateTexture2D(&desc, &data, &created);
        if (SUCCEEDED(result))
            result = s.device->CreateShaderResourceView(created, 0, &view);
        drop(created);
        if (FAILED(result))
        {
            error = failure("an alpha texture", result);
            return false;
        }
        s.textures.push_back(view);
        s.thresholds.push_back(static_cast<float>(texture.threshold) / 255.0f);
    }
    s.ranges = scene.ranges;
    return true;
}

bool DirectionTracer::distancesAround(const float* centre, unsigned int mask, unsigned int size,
                                      std::vector<float>& distances, std::string& error)
{
    State& s = *m_state;
    if (!s.vertices)
    {
        error = "no scene";
        return false;
    }
    if (!s.makeFace(size, error))
        return false;
    distances.resize(6 * static_cast<size_t>(size) * size);
    const float none[4] = { 1.0e30f, 0.0f, 0.0f, 0.0f };
    const D3D11_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f };
    const D3D11_RECT whole = { 0, 0, static_cast<LONG>(size), static_cast<LONG>(size) };
    for (unsigned int f = 0; f < 6; ++f)
    {
        const unsigned int axis = f / 2;
        Constants c;
        std::memset(&c, 0, sizeof(c));
        for (int i = 0; i < 3; ++i)
            c.light[i] = centre[i];
        c.right[(axis + 1) % 3] = 1.0f;
        c.up[(axis + 2) % 3] = 1.0f;
        c.forward[axis] = f % 2 ? -1.0f : 1.0f;
        s.unbind();
        s.context->ClearRenderTargetView(s.faceTarget, none);
        s.context->ClearDepthStencilView(s.faceDepthTarget, D3D11_CLEAR_DEPTH, 1.0f, 0);
        s.context->OMSetRenderTargets(1, &s.faceTarget, s.faceDepthTarget);
        s.context->RSSetViewports(1, &viewport);
        s.context->RSSetScissorRects(1, &whole);
        s.draw(c, mask, s.faceVertexShader, s.faceSolidShader, s.faceAlphaShader);
        s.context->OMSetRenderTargets(0, 0, 0);
        s.context->CopyResource(s.faceRead, s.face);
        D3D11_MAPPED_SUBRESOURCE mapped;
        const HRESULT result = s.context->Map(s.faceRead, 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(result))
        {
            error = failure("reading a lamp's distances", result);
            return false;
        }
        for (unsigned int y = 0; y < size; ++y)
            std::memcpy(&distances[(static_cast<size_t>(f) * size + y) * size],
                        static_cast<const char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, size * 4ull);
        s.context->Unmap(s.faceRead, 0);
    }
    return true;
}

bool DirectionTracer::beginSamples(unsigned int count, std::string& error)
{
    State& s = *m_state;
    if (count > s.sampleLimit)
    {
        error = "too many samples in one trace";
        return false;
    }
    const unsigned int room = std::max(1u, (count + kChunkSamples - 1) / kChunkSamples) * kChunkSamples;
    if (room > s.sampleRoom)
    {
        s.releaseSamples();
        if (!s.structured(room, kSampleBytes, false, false, &s.samples, &s.samplesView, 0, "the sample buffer", error)
            || !s.structured(room, 4, true, false, &s.visibility, 0, &s.visibilityAccess, "the visibility buffer",
                             error)
            || !s.structured(room, 8, true, false, &s.sums, 0, &s.sumsAccess, "the result buffer", error)
            || !s.buffer(8ull * std::min(room, kReadChunk), 0, 0, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ, 0,
                         &s.sumsRead, "the result read-back", error)
            || !s.growChunkList(room / kChunkSamples, error))
        {
            s.releaseSamples();
            return false;
        }
        s.sampleRoom = room;
    }
    s.sampleCount = count;
    const UINT zero[4] = { 0, 0, 0, 0 };
    s.context->ClearUnorderedAccessViewUint(s.visibilityAccess, zero);
    s.context->ClearUnorderedAccessViewUint(s.sumsAccess, zero);
    s.chunkBoxes.resize((count + kChunkSamples - 1) / kChunkSamples);
    for (size_t i = 0; i < s.chunkBoxes.size(); ++i)
        clearBox(s.chunkBoxes[i]);
    return true;
}

void DirectionTracer::setSamples(unsigned int first, const TracerSample* samples, unsigned int count)
{
    State& s = *m_state;
    if (!s.samples || first > s.sampleCount)
        return;
    count = std::min(count, s.sampleCount - first);
    std::vector<PackedSample> packed(std::min(count, 1u << 18));
    while (count)
    {
        const unsigned int now = std::min(count, 1u << 18);
        for (unsigned int i = 0; i < now; ++i)
        {
            const TracerSample& in = samples[i];
            PackedSample& out = packed[i];
            Box& box = s.chunkBoxes[(first + i) / kChunkSamples];
            for (int k = 0; k < 3; ++k)
            {
                out.position[k] = in.position[k];
                box.low[k] = std::min(box.low[k], in.position[k]);
                box.high[k] = std::max(box.high[k], in.position[k]);
            }
            out.normal = packNormal(in.normal);
        }
        const D3D11_BOX region = { first * kSampleBytes, 0, 0, (first + now) * kSampleBytes, 1, 1 };
        s.context->UpdateSubresource(s.samples, 0, &region, packed.data(), 0, 0);
        first += now;
        samples += now;
        count -= now;
    }
}

bool DirectionTracer::trace(const TracerLight& light, const std::vector<TracerSampleGroup>& groups,
                            std::string& error)
{
    State& s = *m_state;
    if (!s.vertices || !s.samples)
    {
        error = "no scene or no samples";
        return false;
    }
    for (size_t g = 0; g < groups.size(); ++g)
        if (groups[g].first > s.sampleCount || groups[g].count > s.sampleCount - groups[g].first)
        {
            error = "a sample group lies outside the set";
            return false;
        }
    const unsigned int directions = std::max(1u, light.directions);
    const float texel = std::max(0.01f, light.texel);
    const Vector axis = normalised(make(light.direction[0], light.direction[1], light.direction[2]));
    Vector axisRight, axisUp;
    basis(axis, axisRight, axisUp);
    const float spread = std::tan(std::min(std::max(light.fovDegrees, 0.0f), 170.0f) * 0.5f * 0.017453292f);

    Constants c;
    std::memset(&c, 0, sizeof(c));
    for (int i = 0; i < 3; ++i)
    {
        c.light[i] = light.direction[i];
        c.sun[i] = light.sunDirection[i];
    }
    c.light[3] = light.responsePower;
    c.sun[3] = light.darkenedBySun ? 1.0f : 0.0f;
    c.clearance = kPlaneClearance;
    c.gradientScale = 1.0f / (texel * texel);
    c.capacity = s.capacity;
    c.weight = 1.0f / static_cast<float>(directions);
    c.intensity = light.intensity;
    c.shadowIntensity = light.shadowIntensity;
    c.softness = light.softness;
    c.noPhongAngle = light.noPhongAngle ? 1 : 0;
    c.thresholdTerm = light.thresholdTerm ? 1 : 0;
    c.sky = light.sky ? 1 : 0;

    for (;;)
    {
        bool fits = true;
        unsigned int used = 0;                      // fragment counts not read back yet
        for (unsigned int k = 0; k < directions && fits; ++k)
        {
            // Directions fill the cone's square with an additive recurrence: the same light always gives the same
            // directions and pixel grids, so a part traced again matches the whole.
            const float u = fraction(0.5f + static_cast<float>(k) * 0.7548776662f) * 2.0f - 1.0f;
            const float v = fraction(0.5f + static_cast<float>(k) * 0.5698402910f) * 2.0f - 1.0f;
            const Vector toLight = normalised(make(
                axis.x + (axisRight.x * u + axisUp.x * v) * spread, axis.y + (axisRight.y * u + axisUp.y * v) * spread,
                axis.z + (axisRight.z * u + axisUp.z * v) * spread));
            Vector right, up;
            basis(toLight, right, up);
            const float shiftX = fraction(static_cast<float>(k) * 0.8191725134f) * texel;
            const float shiftY = fraction(static_cast<float>(k) * 0.6710436067f) * texel;
            c.viewDistance = light.viewDistance / std::max(0.05f, dot(toLight, axis));

            for (size_t g = 0; g < groups.size() && fits; ++g)
            {
                const TracerSampleGroup& group = groups[g];
                if (!group.count)
                    continue;
                c.first = group.first;
                c.end = group.first + group.count;
                const unsigned int firstChunk = group.first / kChunkSamples;
                const unsigned int endChunk = (c.end + kChunkSamples - 1) / kChunkSamples;
                float lowX = 3.0e38f, highX = -3.0e38f, lowY = 3.0e38f, highY = -3.0e38f;
                for (unsigned int chunk = firstChunk; chunk < endChunk; ++chunk)
                {
                    float low, high;
                    project(s.chunkBoxes[chunk], right, low, high);
                    lowX = std::min(lowX, low);
                    highX = std::max(highX, high);
                    project(s.chunkBoxes[chunk], up, low, high);
                    lowY = std::min(lowY, low);
                    highY = std::max(highY, high);
                }
                // The tiles start on the direction's own grid, whatever the samples.
                lowX = std::floor((lowX - shiftX) / texel - 1.0f) * texel + shiftX;
                lowY = std::floor((lowY - shiftY) / texel - 1.0f) * texel + shiftY;
                const float side = texel * static_cast<float>(s.tileSize);
                const float half = 2.0f / side;
                for (float tileY = lowY; tileY <= highY && fits; tileY += side)
                {
                    for (float tileX = lowX; tileX <= highX && fits; tileX += side)
                    {
                        s.visible.clear();
                        float left = side, rightmost = 0.0f, bottom = side, top = 0.0f;     // in the tile, metres
                        for (unsigned int chunk = firstChunk; chunk < endChunk; ++chunk)
                        {
                            float low, high, lowUp, highUp;
                            project(s.chunkBoxes[chunk], right, low, high);
                            if (high < tileX || low > tileX + side)
                                continue;
                            project(s.chunkBoxes[chunk], up, lowUp, highUp);
                            if (highUp < tileY || lowUp > tileY + side)
                                continue;
                            s.visible.push_back(chunk);
                            left = std::min(left, low - tileX);
                            rightmost = std::max(rightmost, high - tileX);
                            bottom = std::min(bottom, lowUp - tileY);
                            top = std::max(top, highUp - tileY);
                        }
                        if (s.visible.empty())
                            continue;
                        const LONG pixels = static_cast<LONG>(s.tileSize);
                        const D3D11_RECT area = {
                            std::max<LONG>(0, static_cast<LONG>(std::max(left, 0.0f) / texel) - 2),
                            std::max<LONG>(0, pixels - static_cast<LONG>(std::min(top, side) / texel) - 3),
                            std::min<LONG>(pixels, static_cast<LONG>(std::min(rightmost, side) / texel) + 3),
                            std::min<LONG>(pixels, pixels - static_cast<LONG>(std::max(bottom, 0.0f) / texel) + 2) };

                        c.right[0] = right.x * half; c.right[1] = right.y * half; c.right[2] = right.z * half;
                        c.right[3] = -tileX * half - 1.0f;
                        c.up[0] = up.x * half; c.up[1] = up.y * half; c.up[2] = up.z * half;
                        c.up[3] = -tileY * half - 1.0f;
                        c.forward[0] = toLight.x; c.forward[1] = toLight.y; c.forward[2] = toLight.z;
                        c.forward[3] = -dot(toLight, s.origin);
                        c.pixels = static_cast<float>(s.tileSize);
                        c.slopeScale = texel / half;
                        s.rasterise(c, light.mask & group.mask, area);
                        s.context->CopyStructureCount(s.counts, 4 * used++, s.nodesAccess);
                        if (!s.test(c, error))
                            return false;
                        ++s.passes;
                        if (used == kCountSlots)
                        {
                            if (!s.readCounts(used, fits, error))
                                return false;
                            used = 0;
                        }
                    }
                }
            }
            // The first direction tells early whether a tile's fragments fit.
            if (k == 0)
            {
                if (!s.readCounts(used, fits, error))
                    return false;
                used = 0;
            }
        }
        if (!s.readCounts(used, fits, error))
            return false;
        s.unbind();
        if (fits)
            break;
        const UINT zero[4] = { 0, 0, 0, 0 };
        s.context->ClearUnorderedAccessViewUint(s.visibilityAccess, zero);
        if (s.tileSize <= kMinTileSize)
        {
            error = "the scene is too dense for the fragment buffer";
            return false;
        }
        s.tileSize /= 2;
    }
    if (!s.resolve(c, groups, error))
        return false;
    const HRESULT removed = s.device->GetDeviceRemovedReason();
    if (FAILED(removed))
    {
        error = failure("the graphics device", removed);
        return false;
    }
    return true;
}

bool DirectionTracer::readResults(unsigned int first, unsigned int count, TracerResult* out, std::string& error)
{
    State& s = *m_state;
    if (!s.sums || first > s.sampleCount || count > s.sampleCount - first)
    {
        error = "results outside the sample set";
        return false;
    }
    while (count)
    {
        const unsigned int now = std::min(count, kReadChunk);
        const D3D11_BOX region = { 8 * first, 0, 0, 8 * (first + now), 1, 1 };
        s.context->CopySubresourceRegion(s.sumsRead, 0, 0, 0, 0, s.sums, 0, &region);
        D3D11_MAPPED_SUBRESOURCE mapped;
        const HRESULT result = s.context->Map(s.sumsRead, 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(result))
        {
            error = failure("reading the results", result);
            return false;
        }
        std::memcpy(out, mapped.pData, 8 * static_cast<size_t>(now));
        s.context->Unmap(s.sumsRead, 0);
        first += now;
        out += now;
        count -= now;
    }
    return true;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // _WIN32
#endif // BF2_IMAGE_EDITOR || BF2_LIGHTMAP_CHECK
