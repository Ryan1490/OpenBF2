// [CHOSEN, not recovered] DX11 renderer: the D3D11 backend of bf2rhi. Loads d3d11.dll and dxgi.dll at run time, so
// an image that runs on D3D9 has no new import.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../DrawingCard.h"
#include "../Fullscreen.h"
#include "../RhiCommandStream.h"
#include "../RhiReflect.h"
#include "../RhiUploadRing.h"
#include "../RhiValidate.h"
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <dxgi1_5.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace bf2rhi {
namespace {

using Microsoft::WRL::ComPtr;
using namespace stream;

struct FormatInfo { DXGI_FORMAT resource, view, depth; uint32_t bytes; bool block; };

FormatInfo formatInfo(Format f)
{
    const DXGI_FORMAT none = DXGI_FORMAT_UNKNOWN;
    switch (f) {
    case Format::RGBA8: return { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, none, 4, false };
    case Format::BGRA8: return { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, none, 4, false };
    case Format::BGRX8: return { DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM, none, 4, false };
    case Format::B5G6R5: return { DXGI_FORMAT_B5G6R5_UNORM, DXGI_FORMAT_B5G6R5_UNORM, none, 2, false };
    case Format::BGR5A1: return { DXGI_FORMAT_B5G5R5A1_UNORM, DXGI_FORMAT_B5G5R5A1_UNORM, none, 2, false };
    case Format::BGRA4: return { DXGI_FORMAT_B4G4R4A4_UNORM, DXGI_FORMAT_B4G4R4A4_UNORM, none, 2, false };
    case Format::R8: return { DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM, none, 1, false };
    case Format::RG8: return { DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_UNORM, none, 2, false };
    case Format::A8: return { DXGI_FORMAT_A8_UNORM, DXGI_FORMAT_A8_UNORM, none, 1, false };
    case Format::R16: return { DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_R16_UNORM, none, 2, false };
    case Format::RG16: return { DXGI_FORMAT_R16G16_UNORM, DXGI_FORMAT_R16G16_UNORM, none, 4, false };
    case Format::RGBA16: return { DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R16G16B16A16_UNORM, none, 8, false };
    case Format::R16F: return { DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_R16_FLOAT, none, 2, false };
    case Format::RG16F: return { DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, none, 4, false };
    case Format::RGBA16F: return { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, none, 8, false };
    case Format::R32F: return { DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT, none, 4, false };
    case Format::RG32F: return { DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R32G32_FLOAT, none, 8, false };
    case Format::RGBA32F: return { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, none, 16, false };
    case Format::RG8Snorm: return { DXGI_FORMAT_R8G8_SNORM, DXGI_FORMAT_R8G8_SNORM, none, 2, false };
    case Format::RGBA8Snorm: return { DXGI_FORMAT_R8G8B8A8_SNORM, DXGI_FORMAT_R8G8B8A8_SNORM, none, 4, false };
    case Format::BC1: return { DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM, none, 8, true };
    case Format::BC2: return { DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM, none, 16, true };
    case Format::BC3: return { DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM, none, 16, true };
    // depth formats are typeless so that shaders can sample them (shadow maps)
    case Format::D16: return { DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_D16_UNORM, 2, false };
    case Format::D24S8: return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS,
                                 DXGI_FORMAT_D24_UNORM_S8_UINT, 4, false };
    case Format::D32F: return { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_D32_FLOAT, 4, false };
    case Format::ReversedDepth: return { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_D32_FLOAT, 4, false };
    case Format::ReversedDepthStencil: return { DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS, DXGI_FORMAT_D32_FLOAT_S8X24_UINT, 8, false };
    default: return { none, none, none, 0, false };
    }
}

DXGI_FORMAT vertexFormat(Format f)
{
    switch (f) {
    case Format::Float1: return DXGI_FORMAT_R32_FLOAT;
    case Format::Float2: return DXGI_FORMAT_R32G32_FLOAT;
    case Format::Float3: return DXGI_FORMAT_R32G32B32_FLOAT;
    case Format::Float4: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case Format::UByte4: return DXGI_FORMAT_R8G8B8A8_UINT;
    case Format::UByte4N: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case Format::Short2: return DXGI_FORMAT_R16G16_SINT;
    case Format::Short4: return DXGI_FORMAT_R16G16B16A16_SINT;
    case Format::Short2N: return DXGI_FORMAT_R16G16_SNORM;
    case Format::Short4N: return DXGI_FORMAT_R16G16B16A16_SNORM;
    case Format::BGRA8Vertex: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case Format::Half2: return DXGI_FORMAT_R16G16_FLOAT;
    case Format::Half4: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case Format::UShort2N: return DXGI_FORMAT_R16G16_UNORM;
    case Format::UShort4N: return DXGI_FORMAT_R16G16B16A16_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

struct D3D11Buffer : Buffer { ComPtr<ID3D11Buffer> buffer; };
struct D3D11Texture : Texture {
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> light;    // TextureDesc::light: one sample for each pixel, on the way to a typed image
    ComPtr<ID3D11ShaderResourceView> view;
    std::vector<ComPtr<ID3D11RenderTargetView>> targets; // face * levels + level
    std::vector<ComPtr<ID3D11DepthStencilView>> depths;
    std::vector<ComPtr<ID3D11DepthStencilView>> depthsReadOnly;   // same sub-resources, D3D11_DSV_READ_ONLY_*: depth test, no write, readable as a shader resource
};
struct D3D11Shader : Shader {
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    std::vector<uint8_t> code;
};
struct D3D11Pipeline : Pipeline {
    ShaderRef vertexShader, pixelShader;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11BlendState> blend;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    UINT sampleMask = 0xFFFFFFFF;
    DepthRange range;                           // depthRangeFor
};
struct D3D11Sampler : Sampler { ComPtr<ID3D11SamplerState> state; };
struct D3D11Query : Query { ComPtr<ID3D11Query> query; bool ended = false; };

class D3D11Device final : public Device {
public:
    ~D3D11Device() override { releaseChain(); }
    bool init(const DeviceDesc& desc, std::string& error);

    BufferRef createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial) override;
    TextureRef createTexture(const TextureDesc& desc) override;
    uint64_t frameNumber() const override { return frame_; }
    uint32_t supportedSamples(Format format, uint32_t requested) override;
    ShaderRef createShader(Stage stage, const void* bytecode, size_t size) override;
    PipelineRef createPipeline(const PipelineDesc& desc) override;
    SamplerRef createSampler(const SamplerState& state) override;
    void submit(const CommandList& list) override;
    QueryRef createQuery(QueryKind kind) override;
    bool queryData(const QueryRef& query, void* out, uint32_t size, bool flush) override;
    bool readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out) override;
    bool readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out) override;
    TextureRef createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen) override;
    TextureRef resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen) override;
    bool leftFullscreen() const override { return left_.load(std::memory_order_acquire); }
    bool fullscreen_ = false;
    std::atomic<bool> left_{ false };            // see leftFullscreen()
    // DXGI ends the program when a swap chain is released in full screen.
    void releaseChain() { if (chain_) chain_->SetFullscreenState(FALSE, nullptr); chain_.Reset(); }
    bool present(uint32_t interval) override;
    const std::string& adapterName() const override { return adapter_; }
    void start(bool) override { context_->Flush(); }
    bool resolvesDepth() const override { return context1_ != nullptr; }
    std::string lastError() const override;
    std::vector<std::string> debugMessages() override;

private:
    friend struct Replayer;
    void setConstants(Stage stage, uint32_t slot, const void* data, uint32_t size);
    void resolveDepth(D3D11Texture& to, D3D11Texture& from);
    bool check(HRESULT hr, const char* what);
    TextureRef wrap(ID3D11Texture2D* texture, const TextureDesc& desc);
    bool createViews(D3D11Texture& texture);

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> chain_;
    UINT chainFlags_ = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    bool tearing_ = false;
    ComPtr<ID3D11InfoQueue> messages_;
    ComPtr<ID3D11Buffer> constants_[2][MaxConstantSlots];
    uint32_t constantSize_[2][MaxConstantSlots] = {};
    // [CHOSEN, not recovered] Constant upload filter: the bytes last written into each per-slot buffer, and whether that buffer
    // is bound in the current submit() (ClearState unbinds everything). Identical bytes cost no Map; BF2_DX11_NOSTATECACHE=1 off.
    std::vector<uint8_t> constantData_[2][MaxConstantSlots];
    bool constantBound_[2][MaxConstantSlots] = {};
    // All constants go into one buffer when the driver can bind a range of it (D3D11.1).
    ComPtr<ID3D11DeviceContext1> context1_;
    ComPtr<ID3D11Buffer> ringBuffer_;
    UploadRing ring_;
    bool ringFresh_ = true;
    // resolveDepth: its two shaders and a state of the context of its own, so that the draws around it keep theirs
    ComPtr<ID3DDeviceContextState> depthState_;
    ComPtr<ID3D11VertexShader> depthVertex_;
    ComPtr<ID3D11PixelShader> depthPixel_;
    ComPtr<ID3D11DepthStencilState> depthWrites_;
    bool depthFailed_ = false;
    std::atomic<uint64_t> frame_{ 0 }; // recording threads read it
    bool validate_ = false;
    std::vector<std::string> invalid_;
    std::string adapter_;
    mutable std::mutex errorLock_;
    std::string error_;
};

bool D3D11Device::check(HRESULT hr, const char* what)
{
    if (SUCCEEDED(hr)) return true;
    char text[160];
    std::snprintf(text, sizeof text, "%s failed (0x%08lx)", what, static_cast<unsigned long>(hr));
    std::lock_guard<std::mutex> lock(errorLock_);
    error_ = text;
    return false;
}

std::string D3D11Device::lastError() const
{
    std::lock_guard<std::mutex> lock(errorLock_);
    return error_;
}

bool D3D11Device::init(const DeviceDesc& desc, std::string& error)
{
    HMODULE module = LoadLibraryW(L"d3d11.dll");
    auto create = module ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(module, "D3D11CreateDevice"))
                         : nullptr;
    if (!create) {
        error = "d3d11.dll is not available";
        return false;
    }
    // Keep the caller's x87 control word: the game simulation depends on it.
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    if (desc.debugLayer) flags |= D3D11_CREATE_DEVICE_DEBUG;
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    ComPtr<IDXGIAdapter1> card;
    if (!desc.software) card = drawingCard();
    const D3D_DRIVER_TYPE type = desc.software ? D3D_DRIVER_TYPE_WARP : card ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
    HRESULT hr = create(card.Get(), type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &device_, nullptr, &context_);
    if (hr == E_INVALIDARG)
        hr = create(card.Get(), type, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION, &device_, nullptr, &context_);
    if (FAILED(hr)) {
        check(hr, "D3D11CreateDevice");
        error = lastError();
        return false;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC info = {};
    if (SUCCEEDED(device_.As(&dxgi)) && SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&info))) {
        for (const wchar_t* c = info.Description; *c; ++c) adapter_ += *c < 128 ? static_cast<char>(*c) : '?';
    }
    validate_ = desc.debugLayer;
    if (desc.debugLayer) device_.As(&messages_);
    D3D11_FEATURE_DATA_D3D11_OPTIONS options = {};
    if (SUCCEEDED(context_.As(&context1_)) &&
        SUCCEEDED(device_->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof options)) &&
        options.ConstantBufferOffsetting && options.MapNoOverwriteOnDynamicConstantBuffer) {
        const uint32_t capacity = 4u << 20;
        const D3D11_BUFFER_DESC d = { capacity, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER,
                                      D3D11_CPU_ACCESS_WRITE, 0, 0 };
        if (SUCCEEDED(device_->CreateBuffer(&d, nullptr, &ringBuffer_))) ring_.init(capacity, 256);
    }
    return true;
}

// [CHOSEN, not recovered] Direct3D 11 resolves colours only. The nearest sample of each pixel, drawn into the depth buffer `to`.
void D3D11Device::resolveDepth(D3D11Texture& to, D3D11Texture& from)
{
    if (depthFailed_ || !context1_ || to.depths.empty()) return;
    if (!depthState_) {
        static const char kSource[] =
            "Texture2DMS<float> samples : register(t0);\n"
            "float4 cover(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3.0 : -1.0, i == 2 ? -3.0 : 1.0, 0.0, 1.0); }\n"
            "float nearest(float4 at : SV_Position) : SV_Depth\n"
            "{\n"
            "    uint width, height, count;\n"
            "    samples.GetDimensions(width, height, count);\n"
            "    float depth = samples.Load(int2(at.xy), 0);\n"
            "    for (uint i = 1; i < count; ++i) depth = NEARER(depth, samples.Load(int2(at.xy), i));\n"
            "    return depth;\n"
            "}\n";
        depthFailed_ = true;
        ComPtr<ID3D11Device1> device1;
        ComPtr<ID3DBlob> vertex, pixel, log;
        const D3D_FEATURE_LEVEL level = device_->GetFeatureLevel();
        const D3D_SHADER_MACRO macros[] = { { "NEARER", formatIsReversedDepth(from.format) ? "max" : "min" }, { nullptr, nullptr } };
        D3D11_DEPTH_STENCIL_DESC d = {};
        d.DepthEnable = TRUE;
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        d.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (!check(device_.As(&device1), "ID3D11Device1") ||
            !check(D3DCompile(kSource, sizeof kSource - 1, "depth", nullptr, nullptr, "cover", "vs_5_0", 0, 0, &vertex, &log), "depth vertex shader") ||
            !check(D3DCompile(kSource, sizeof kSource - 1, "depth", macros, nullptr, "nearest", "ps_5_0", 0, 0, &pixel, &log), "depth pixel shader") ||
            !check(device_->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &depthVertex_), "depth vertex shader") ||
            !check(device_->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &depthPixel_), "depth pixel shader") ||
            !check(device_->CreateDepthStencilState(&d, &depthWrites_), "depth state") ||
            !check(device1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, &depthState_), "context state"))
            return;
        depthFailed_ = false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC v = {};
    v.Format = formatInfo(from.format).view;
    v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
    ComPtr<ID3D11ShaderResourceView> view;
    if (!check(device_->CreateShaderResourceView(from.resource.Get(), &v, &view), "view of a multisampled depth buffer")) {
        depthFailed_ = true;
        return;
    }
    // the draws around this one may have either texture bound
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    ComPtr<ID3DDeviceContextState> scene;
    context1_->SwapDeviceContextState(depthState_.Get(), &scene);
    context_->ClearState();
    const D3D11_VIEWPORT whole = { 0.0f, 0.0f, static_cast<float>(to.width), static_cast<float>(to.height), 0.0f, 1.0f };
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(depthVertex_.Get(), nullptr, 0);
    context_->PSSetShader(depthPixel_.Get(), nullptr, 0);
    context_->PSSetShaderResources(0, 1, view.GetAddressOf());
    context_->OMSetDepthStencilState(depthWrites_.Get(), 0);
    context_->RSSetViewports(1, &whole);
    context_->OMSetRenderTargets(0, nullptr, to.depths[0].Get());
    context_->Draw(3, 0);
    context_->ClearState();
    context1_->SwapDeviceContextState(scene.Get(), nullptr);
}

BufferRef D3D11Device::createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial)
{
    auto out = std::make_shared<D3D11Buffer>();
    out->size = size;
    out->kind = kind;
    out->dynamic = dynamic;
    D3D11_BUFFER_DESC d = {};
    d.ByteWidth = kind == BufferKind::Constant ? (size + 15u) & ~15u : size;
    d.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    d.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    d.BindFlags = kind == BufferKind::Vertex ? D3D11_BIND_VERTEX_BUFFER
                : kind == BufferKind::Index ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_CONSTANT_BUFFER;
    const D3D11_SUBRESOURCE_DATA data = { initial, 0, 0 };
    if (!check(device_->CreateBuffer(&d, initial ? &data : nullptr, &out->buffer), "CreateBuffer")) return nullptr;
    return out;
}

bool D3D11Device::createViews(D3D11Texture& t)
{
    const FormatInfo f = formatInfo(t.format);
    const uint32_t faces = t.cube ? 6 : 1;
    ComPtr<ID3D11Texture3D> volume;
    if (t.samples > 1) {
        // no shader resource view: the buffer is only rendered to and resolved by copyTexture / readTexture
    } else if (t.depth <= 1) {
        D3D11_SHADER_RESOURCE_VIEW_DESC v = {};
        v.Format = f.view;
        v.ViewDimension = t.cube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
        v.Texture2D.MipLevels = t.levels; // same member layout for the cube view
        if (!check(device_->CreateShaderResourceView(t.resource.Get(), &v, &t.view), "CreateShaderResourceView"))
            return false;
    } else if (!check(device_->CreateShaderResourceView(t.resource.Get(), nullptr, &t.view), "CreateShaderResourceView"))
        return false;
    for (uint32_t face = 0; face < faces; ++face) {
        for (uint32_t level = 0; level < t.levels; ++level) {
            if (t.usage & UsageRenderTarget) {
                D3D11_RENDER_TARGET_VIEW_DESC v = {};
                v.Format = f.view;
                if (t.cube) {
                    v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
                    v.Texture2DArray.MipSlice = level;
                    v.Texture2DArray.FirstArraySlice = face;
                    v.Texture2DArray.ArraySize = 1;
                } else if (t.samples > 1) {
                    v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
                } else {
                    v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                    v.Texture2D.MipSlice = level;
                }
                t.targets.emplace_back();
                if (!check(device_->CreateRenderTargetView(t.resource.Get(), &v, &t.targets.back()),
                           "CreateRenderTargetView")) return false;
            }
            if (t.usage & UsageDepthStencil) {
                D3D11_DEPTH_STENCIL_VIEW_DESC v = {};
                v.Format = f.depth;
                if (t.cube) {
                    v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
                    v.Texture2DArray.MipSlice = level;
                    v.Texture2DArray.FirstArraySlice = face;
                    v.Texture2DArray.ArraySize = 1;
                } else if (t.samples > 1) {
                    v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
                } else {
                    v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                    v.Texture2D.MipSlice = level;
                }
                t.depths.emplace_back();
                if (!check(device_->CreateDepthStencilView(t.resource.Get(), &v, &t.depths.back()),
                           "CreateDepthStencilView")) return false;
                if (!t.cube && t.samples <= 1 && (t.usage & UsageSampled)) {
                    v.Flags = D3D11_DSV_READ_ONLY_DEPTH | (f.depth == DXGI_FORMAT_D24_UNORM_S8_UINT || f.depth == DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? D3D11_DSV_READ_ONLY_STENCIL : 0);
                    t.depthsReadOnly.emplace_back();
                    if (!check(device_->CreateDepthStencilView(t.resource.Get(), &v, &t.depthsReadOnly.back()),
                               "CreateDepthStencilView (read-only)")) return false;
                }
            }
        }
    }
    return true;
}

uint32_t D3D11Device::supportedSamples(Format format, uint32_t requested)
{
    const FormatInfo f = formatInfo(format);
    for (uint32_t n = std::min<uint32_t>(requested, 8); n > 1; --n) {
        UINT quality = 0;
        if (SUCCEEDED(device_->CheckMultisampleQualityLevels(f.depth != DXGI_FORMAT_UNKNOWN ? f.depth : f.view, n, &quality)) && quality > 0) return n;
    }
    return 1;
}

TextureRef D3D11Device::createTexture(const TextureDesc& desc)
{
    const FormatInfo f = formatInfo(desc.format);
    if (f.resource == DXGI_FORMAT_UNKNOWN) {
        check(E_INVALIDARG, "texture format");
        return nullptr;
    }
    auto out = std::make_shared<D3D11Texture>();
    out->width = desc.width;
    out->height = desc.height;
    out->depth = desc.depth;
    out->levels = desc.levels;
    out->format = desc.format;
    out->cube = desc.cube;
    out->usage = desc.usage;
    const uint32_t samples = (desc.samples > 1 && desc.depth <= 1 && !desc.cube && desc.levels == 1 &&
                              (desc.usage & (UsageRenderTarget | UsageDepthStencil))) ? desc.samples : 1;
    out->samples = samples;
    // of the multisampled textures only a depth buffer is read, by resolveDepth
    UINT bind = samples > 1 && !(desc.usage & UsageDepthStencil) ? 0 : D3D11_BIND_SHADER_RESOURCE;
    if (samples > 1) bind = 0;
    if (desc.usage & UsageRenderTarget) bind |= D3D11_BIND_RENDER_TARGET;
    if (desc.usage & UsageDepthStencil) bind |= D3D11_BIND_DEPTH_STENCIL;
    if (desc.depth > 1) {
        D3D11_TEXTURE3D_DESC d = { desc.width, desc.height, desc.depth, desc.levels, f.resource,
                                   D3D11_USAGE_DEFAULT, bind, 0, 0 };
        ComPtr<ID3D11Texture3D> t;
        if (!check(device_->CreateTexture3D(&d, nullptr, &t), "CreateTexture3D")) return nullptr;
        out->resource = t;
    } else {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = desc.width;
        d.Height = desc.height;
        d.MipLevels = desc.levels;
        d.ArraySize = desc.cube ? 6 : 1;
        // [CHOSEN, not recovered] As the drivers of Direct3D 9 put samples together; see D3D12Device::createTexture.
        const bool light = desc.light && samples > 1 && desc.format == Format::BGRA8;
        d.Format = light ? DXGI_FORMAT_B8G8R8A8_TYPELESS : f.resource;
        d.SampleDesc.Count = samples;
        d.BindFlags = bind;
        d.MiscFlags = desc.cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
        ComPtr<ID3D11Texture2D> t;
        if (!check(device_->CreateTexture2D(&d, nullptr, &t), "CreateTexture2D")) return nullptr;
        out->resource = t;
        if (light) {
            d.SampleDesc.Count = 1;
            d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (!check(device_->CreateTexture2D(&d, nullptr, &out->light), "samples put together")) return nullptr;
        }
    }
    if (!createViews(*out)) return nullptr;
    return out;
}

ShaderRef D3D11Device::createShader(Stage stage, const void* bytecode, size_t size)
{
    auto out = std::make_shared<D3D11Shader>();
    out->stage = stage;
    const uint8_t* bytes = static_cast<const uint8_t*>(bytecode);
    out->code.assign(bytes, bytes + size);
    const HRESULT hr = stage == Stage::Vertex ? device_->CreateVertexShader(bytecode, size, nullptr, &out->vertex)
                                              : device_->CreatePixelShader(bytecode, size, nullptr, &out->pixel);
    if (!check(hr, "CreateShader")) return nullptr;
    out->bindings = reflectBindings(bytecode, size);
    return out;
}

PipelineRef D3D11Device::createPipeline(const PipelineDesc& desc)
{
    auto vertex = std::static_pointer_cast<D3D11Shader>(desc.vertex);
    if (!vertex) return nullptr;
    auto out = std::make_shared<D3D11Pipeline>();
    out->vertexShader = desc.vertex;
    out->pixelShader = desc.pixel;
    out->vertexBindings = desc.vertex->bindings;
    if (desc.pixel) out->pixelBindings = desc.pixel->bindings;
    std::memcpy(out->colorFormats, desc.colorFormats, sizeof out->colorFormats);
    out->depthFormat = desc.depthFormat;

    std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
    for (const VertexElement& e : desc.elements) {
        elements.push_back({ e.semantic, e.semanticIndex, vertexFormat(e.format), e.stream, e.offset,
                             e.instanceStep ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, e.instanceStep });
    }
    if (!elements.empty() &&
        !check(device_->CreateInputLayout(elements.data(), static_cast<UINT>(elements.size()), vertex->code.data(),
                                          vertex->code.size(), &out->layout), "CreateInputLayout")) return nullptr;

    D3D11_RASTERIZER_DESC r = {};
    r.FillMode = desc.raster.fill == Fill::Solid ? D3D11_FILL_SOLID : D3D11_FILL_WIREFRAME;
    r.CullMode = desc.raster.cull == Cull::None ? D3D11_CULL_NONE
               : desc.raster.cull == Cull::Front ? D3D11_CULL_FRONT : D3D11_CULL_BACK;
    r.ScissorEnable = desc.raster.scissor;
    r.DepthClipEnable = TRUE;
    r.MultisampleEnable = TRUE; // D3D9 behaviour with a multisampled target; no effect on single-sample ones
    // D3D9 bias is a fraction of the depth range; D3D11 counts 24-bit depth steps.
    r.DepthBias = depthBiasSteps(rasterBiasOf(desc.raster.depthBias, desc.depthFormat), desc.depthFormat == Format::D16, formatIsFloatDepth(desc.depthFormat));
    r.SlopeScaledDepthBias = desc.raster.slopeBias * depthBiasSign(desc.depthFormat);
    if (desc.raster.pixelCentre) {
        const D3D11_RASTERIZER_DESC1 one = { r.FillMode, r.CullMode, r.FrontCounterClockwise, r.DepthBias, r.DepthBiasClamp, r.SlopeScaledDepthBias,
                                             r.DepthClipEnable, r.ScissorEnable, r.MultisampleEnable, r.AntialiasedLineEnable, 1 };
        ComPtr<ID3D11Device1> device1;
        ComPtr<ID3D11RasterizerState1> raster1;
        if (SUCCEEDED(device_.As(&device1)) && SUCCEEDED(device1->CreateRasterizerState1(&one, &raster1))) out->raster = raster1;
    }
    if (!out->raster && !check(device_->CreateRasterizerState(&r, &out->raster), "CreateRasterizerState")) return nullptr;

    auto compare = [](Compare c) { return static_cast<D3D11_COMPARISON_FUNC>(static_cast<int>(c) + 1); };
    auto stencil = [](StencilOp op) { return static_cast<D3D11_STENCIL_OP>(static_cast<int>(op) + 1); };
    D3D11_DEPTH_STENCIL_DESC d = {};
    d.DepthEnable = desc.depth.test;
    d.DepthWriteMask = desc.depth.write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = compare(depthCompareFor(desc.depth.compare, desc.depthFormat));
    d.StencilEnable = desc.depth.stencil;
    d.StencilReadMask = desc.depth.readMask;
    d.StencilWriteMask = desc.depth.writeMask;
    d.FrontFace = { stencil(desc.depth.front.fail), stencil(desc.depth.front.depthFail),
                    stencil(desc.depth.front.pass), compare(desc.depth.front.compare) };
    d.BackFace = { stencil(desc.depth.back.fail), stencil(desc.depth.back.depthFail), stencil(desc.depth.back.pass),
                   compare(desc.depth.back.compare) };
    if (!check(device_->CreateDepthStencilState(&d, &out->depth), "CreateDepthStencilState")) return nullptr;

    static const D3D11_BLEND kBlend[] = {
        D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_SRC_COLOR, D3D11_BLEND_INV_SRC_COLOR, D3D11_BLEND_SRC_ALPHA,
        D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA, D3D11_BLEND_DEST_COLOR,
        D3D11_BLEND_INV_DEST_COLOR, D3D11_BLEND_SRC_ALPHA_SAT, D3D11_BLEND_BLEND_FACTOR,
        D3D11_BLEND_INV_BLEND_FACTOR };
    // Colour factors are not allowed on the alpha channel; D3D9 used the matching alpha factor there.
    auto alpha = [](Blend b) {
        switch (b) {
        case Blend::SrcColor: return Blend::SrcAlpha;
        case Blend::InvSrcColor: return Blend::InvSrcAlpha;
        case Blend::DestColor: return Blend::DestAlpha;
        case Blend::InvDestColor: return Blend::InvDestAlpha;
        case Blend::SrcAlphaSat: return Blend::One;
        default: return b;
        }
    };
    D3D11_BLEND_DESC b = {};
    b.IndependentBlendEnable = TRUE;
    b.AlphaToCoverageEnable = desc.blend.alphaToCoverage;
    for (uint32_t i = 0; i < 8; ++i) {
        D3D11_RENDER_TARGET_BLEND_DESC& t = b.RenderTarget[i];
        t.BlendEnable = desc.blend.enable;
        t.SrcBlend = kBlend[static_cast<int>(desc.blend.src)];
        t.DestBlend = kBlend[static_cast<int>(desc.blend.dst)];
        t.SrcBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.srcAlpha))];
        t.DestBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.dstAlpha))];
        t.BlendOp = static_cast<D3D11_BLEND_OP>(static_cast<int>(desc.blend.op) + 1);
        t.BlendOpAlpha = static_cast<D3D11_BLEND_OP>(static_cast<int>(desc.blend.opAlpha) + 1);
        t.RenderTargetWriteMask = desc.blend.writeMask[i < MaxTargets ? i : 0];
    }
    if (!check(device_->CreateBlendState(&b, &out->blend), "CreateBlendState")) return nullptr;

    static const D3D11_PRIMITIVE_TOPOLOGY kTopology[] = {
        D3D11_PRIMITIVE_TOPOLOGY_POINTLIST, D3D11_PRIMITIVE_TOPOLOGY_LINELIST, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP,
        D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP };
    out->topology = kTopology[static_cast<int>(desc.topology)];
    out->sampleMask = desc.sampleMask;
    out->range.shift = depthShiftOf(desc.raster.depthBias, desc.depthFormat);
    out->range.screen = !desc.vertex->bindings.matrix;
    return out;
}

SamplerRef D3D11Device::createSampler(const SamplerState& s)
{
    D3D11_SAMPLER_DESC d = {};
    const bool anisotropic = s.min == Filter::Anisotropic || s.mag == Filter::Anisotropic;
    if (anisotropic) d.Filter = D3D11_FILTER_ANISOTROPIC;
    else d.Filter = static_cast<D3D11_FILTER>((s.min == Filter::Linear ? 0x10 : 0) |
                                              (s.mag == Filter::Linear ? 0x04 : 0) |
                                              (s.mip == Filter::Linear ? 0x01 : 0));
    auto address = [](Address a) { return static_cast<D3D11_TEXTURE_ADDRESS_MODE>(static_cast<int>(a) + 1); };
    d.AddressU = address(s.u);
    d.AddressV = address(s.v);
    d.AddressW = address(s.w);
    d.MipLODBias = s.lodBias;
    d.MaxAnisotropy = std::max<uint32_t>(1, std::min<uint32_t>(16, s.anisotropy));
    if (s.compare) d.Filter = static_cast<D3D11_FILTER>(d.Filter | 0x80); // D3D11_FILTER_COMPARISON_*
    d.ComparisonFunc = s.compare ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_NEVER;
    std::memcpy(d.BorderColor, s.border, sizeof d.BorderColor);
    d.MinLOD = s.minLod;
    d.MaxLOD = s.noMips ? s.minLod : D3D11_FLOAT32_MAX;
    auto out = std::make_shared<D3D11Sampler>();
    if (!check(device_->CreateSamplerState(&d, &out->state), "CreateSamplerState")) return nullptr;
    return out;
}

QueryRef D3D11Device::createQuery(QueryKind kind)
{
    auto out = std::make_shared<D3D11Query>();
    out->kind = kind;
    static const D3D11_QUERY kKinds[] = { D3D11_QUERY_OCCLUSION, D3D11_QUERY_EVENT, D3D11_QUERY_TIMESTAMP,
                                          D3D11_QUERY_TIMESTAMP_DISJOINT };
    const D3D11_QUERY_DESC d = { kKinds[static_cast<int>(kind)], 0 };
    if (!check(device_->CreateQuery(&d, &out->query), "CreateQuery")) return nullptr;
    return out;
}

bool D3D11Device::queryData(const QueryRef& query, void* out, uint32_t size, bool flush)
{
    auto q = std::static_pointer_cast<D3D11Query>(query);
    if (!q || !q->ended) return false;
    const UINT flags = flush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH;
    uint64_t data[2] = {};
    UINT expected = sizeof(uint64_t);
    if (q->kind == QueryKind::Event) expected = sizeof(BOOL);
    if (q->kind == QueryKind::TimestampDisjoint) expected = sizeof(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT);
    if (context_->GetData(q->query.Get(), data, expected, flags) != S_OK) return false;
    if (out && size) std::memcpy(out, data, size < expected ? size : expected);
    return true;
}

// Turns the commands of one list into immediate context calls.
// [TEMP] BF2_DX_SKIPDRAWS=1 (FPS test only, no picture): the replay does all its work but the draw calls themselves. RETIRE-WHEN the GPU-versus-CPU question is answered.
static bool skipDraws() { static const bool on = std::getenv("BF2_DX_SKIPDRAWS") != nullptr; return on; }

struct Replayer final : CommandSink {
    D3D11Device& device;
    ID3D11DeviceContext* c;
    ID3D11RenderTargetView* targets[MaxTargets] = {};
    ID3D11DepthStencilView* depth = nullptr;
    bool depthReadOnly = false;               // the bound depth view is the read-only one (no clears)
    Format depthFormatNow = Format::Unknown;  // of the bound depth texture
    uint32_t targetCount = 0;
    const D3D11Pipeline* bound = nullptr;
    UINT stencil = 0;
    float factor[4] = { 1, 1, 1, 1 };

    // [CHOSEN, not recovered] Shadow of the context state set during this submit(): a call that would set what is already set
    // is not made (the bf2rhi stream repeats the full state with every draw). submit() starts from ClearState(), so a fresh
    // Replayer matches an empty context. BF2_DX11_NOSTATECACHE=1 turns the filter off (every call is made as before).
    const bool filter = std::getenv("BF2_DX11_NOSTATECACHE") == nullptr;
    ID3D11InputLayout* haveLayout = nullptr;
    D3D11_PRIMITIVE_TOPOLOGY haveTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11VertexShader* haveVs = nullptr;
    ID3D11PixelShader* havePs = nullptr;
    ID3D11RasterizerState* haveRaster = nullptr;
    ID3D11DepthStencilState* haveDepth = nullptr;
    UINT haveStencil = 0;
    ID3D11BlendState* haveBlend = nullptr;
    UINT haveMask = 0xFFFFFFFF;
    float haveFactor[4] = { 1, 1, 1, 1 };
    bool haveViewport = false, haveScissor = false;
    D3D11_VIEWPORT viewportNow = {}, viewportAsked = {};    // as the card has it, and before depthRangeFor
    D3D11_RECT scissorNow = {};
    struct { ID3D11Buffer* buffer; UINT offset, stride; } haveStream[MaxStreams + 1] = {};
    ID3D11Buffer* haveIndex = nullptr;
    DXGI_FORMAT haveIndexFormat = DXGI_FORMAT_UNKNOWN;
    UINT haveIndexOffset = 0;
    ID3D11ShaderResourceView* haveView[2][MaxTextures] = {};
    ID3D11SamplerState* haveSampler[2][MaxTextures] = {};

    explicit Replayer(D3D11Device& d) : device(d), c(d.context_.Get()) {}

    static UINT subresource(const D3D11Texture& t, const Region& r) { return r.face * t.levels + r.level; }
    static ID3D11Buffer* native(Buffer* b) { return b ? static_cast<D3D11Buffer*>(b)->buffer.Get() : nullptr; }

    // A pass names a texture the layer made without render target views: the draws of this pass go nowhere. Logged
    // (once per kind), never silent.
    static void refusedTarget(const char* kind, uint32_t slot, size_t index, size_t views, const Texture* t = nullptr)
    {
        static bool logged[2] = {};
        bool& once = logged[kind[0] == 'd'];
        if (once) return;
        once = true;
        std::fprintf(stderr, "bf2rhi: D3D11 pass %s target %u refused: view %zu of %zu (the texture was not created as a target)\n",
                     kind, slot, index, views);
        if (t) std::fprintf(stderr, "bf2rhi:   texture %ux%u levels %u format %d usage 0x%x\n", t->width, t->height, t->levels,
                            static_cast<int>(t->format), t->usage);
    }

    void beginPass(const PassTargets& pass) override
    {
        targetCount = pass.colorCount;
        for (uint32_t i = 0; i < MaxTargets; ++i) {
            D3D11Texture* t = static_cast<D3D11Texture*>(pass.color[i].texture);
            targets[i] = nullptr;
            if (!t) continue;
            const size_t at = static_cast<size_t>(pass.color[i].face) * t->levels + pass.color[i].level;
            if (at < t->targets.size()) targets[i] = t->targets[at].Get();
            else refusedTarget("color", i, at, t->targets.size(), t);
        }
        D3D11Texture* d = static_cast<D3D11Texture*>(pass.depth);
        depth = nullptr;
        depthReadOnly = false;
        const bool turns = formatIsReversedDepth(depthFormatNow) != formatIsReversedDepth(d ? d->format : Format::Unknown);
        depthFormatNow = d ? d->format : Format::Unknown;
        if (turns) setView();
        if (d && pass.depthReadOnly && !d->depthsReadOnly.empty()) { depth = d->depthsReadOnly[0].Get(); depthReadOnly = true; }
        else if (d && !d->depths.empty()) depth = d->depths[0].Get();
        else if (d) refusedTarget("depth", 0, 0, d->depths.size(), d);
        // a resource must not stay bound for reading while it is a target
        ID3D11ShaderResourceView* none[MaxTextures] = {};
        c->PSSetShaderResources(0, MaxTextures, none);
        c->VSSetShaderResources(0, MaxTextures, none);
        std::memset(haveView, 0, sizeof haveView);
        c->OMSetRenderTargets(targetCount, targets, depth);
        for (uint32_t i = 0; i < targetCount; ++i)
            if (targets[i] && pass.color[i].load == LoadOp::Clear)
                c->ClearRenderTargetView(targets[i], pass.color[i].clear);
        if (depth && !depthReadOnly && pass.depthLoad == LoadOp::Clear)
            c->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, depthClearFor(pass.clearDepth, depthFormatNow), pass.clearStencil);
    }
    // D3D11 has no resource states: the targets stay bound until the next pass or copy.
    void endPass() override {}
    void viewport(const Viewport& v) override
    {
        viewportAsked = { v.x, v.y, v.width, v.height, v.minDepth, v.maxDepth };
        setView();
    }
    void setView()
    {
        D3D11_VIEWPORT out = viewportAsked;
        if (!(out.Width > 0.0f)) return;
        depthRangeFor(out.MinDepth, out.MaxDepth, depthFormatNow, bound ? bound->range : DepthRange());
        if (filter && haveViewport && !std::memcmp(&out, &viewportNow, sizeof out)) return;
        viewportNow = out;
        haveViewport = true;
        c->RSSetViewports(1, &out);
    }
    void scissor(const Rect& r) override
    {
        const D3D11_RECT out = { r.left, r.top, r.right, r.bottom };
        if (filter && haveScissor && !std::memcmp(&out, &scissorNow, sizeof out)) return;
        scissorNow = out;
        haveScissor = true;
        c->RSSetScissorRects(1, &out);
    }
    void clear(uint32_t flags, const float rgba[4], float z, uint8_t s) override
    {
        if (flags & ClearColor)
            for (uint32_t i = 0; i < targetCount; ++i)
                if (targets[i]) c->ClearRenderTargetView(targets[i], rgba);
        UINT what = 0;
        if (flags & ClearDepth) what |= D3D11_CLEAR_DEPTH;
        if (flags & ClearStencil) what |= D3D11_CLEAR_STENCIL;
        if (what && depth && !depthReadOnly) c->ClearDepthStencilView(depth, what, depthClearFor(z, depthFormatNow), s);
    }
    // Depth-stencil and blend state go together with the stencil reference and the blend factor.
    void applyOutputMerger()
    {
        if (!bound) return;
        ID3D11DepthStencilState* d = bound->depth.Get();
        if (!filter || d != haveDepth || stencil != haveStencil) {
            c->OMSetDepthStencilState(d, stencil);
            haveDepth = d;
            haveStencil = stencil;
        }
        ID3D11BlendState* b = bound->blend.Get();
        if (!filter || b != haveBlend || bound->sampleMask != haveMask || std::memcmp(factor, haveFactor, sizeof factor)) {
            c->OMSetBlendState(b, factor, bound->sampleMask);
            haveBlend = b;
            haveMask = bound->sampleMask;
            std::memcpy(haveFactor, factor, sizeof factor);
        }
    }
    void pipeline(Pipeline* p) override
    {
        const DepthRange before = bound ? bound->range : DepthRange();
        bound = static_cast<D3D11Pipeline*>(p);
        if (!bound) return;
        if (bound->range != before) setView();
        auto* vs = static_cast<D3D11Shader*>(bound->vertexShader.get());
        auto* ps = static_cast<D3D11Shader*>(bound->pixelShader.get());
        ID3D11InputLayout* layout = bound->layout.Get();
        if (!filter || layout != haveLayout) { c->IASetInputLayout(layout); haveLayout = layout; }
        if (!filter || bound->topology != haveTopology) { c->IASetPrimitiveTopology(bound->topology); haveTopology = bound->topology; }
        ID3D11VertexShader* v = vs->vertex.Get();
        if (!filter || v != haveVs) { c->VSSetShader(v, nullptr, 0); haveVs = v; }
        ID3D11PixelShader* pixel = ps ? ps->pixel.Get() : nullptr;
        if (!filter || pixel != havePs) { c->PSSetShader(pixel, nullptr, 0); havePs = pixel; }
        ID3D11RasterizerState* r = bound->raster.Get();
        if (!filter || r != haveRaster) { c->RSSetState(r); haveRaster = r; }
        applyOutputMerger();
    }
    void stencilReference(uint8_t value) override
    {
        stencil = value;
        applyOutputMerger();
    }
    void blendFactor(const float rgba[4]) override
    {
        std::memcpy(factor, rgba, sizeof factor);
        applyOutputMerger();
    }
    void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t offset, uint32_t stride) override
    {
        ID3D11Buffer* b = native(buffer);
        if (filter && stream <= MaxStreams) {
            auto& have = haveStream[stream];
            if (have.buffer == b && have.offset == offset && have.stride == stride) return;
            have = { b, offset, stride };
        }
        c->IASetVertexBuffers(stream, 1, &b, &stride, &offset);
    }
    void indexBuffer(Buffer* buffer, bool wide, uint32_t offset) override
    {
        ID3D11Buffer* b = native(buffer);
        const DXGI_FORMAT format = wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
        if (filter && b == haveIndex && format == haveIndexFormat && offset == haveIndexOffset) return;
        haveIndex = b;
        haveIndexFormat = format;
        haveIndexOffset = offset;
        c->IASetIndexBuffer(b, format, offset);
    }
    void constants(Stage stage, uint32_t slot, const void* data, uint32_t size) override
    {
        device.setConstants(stage, slot, data, size);
    }
    void texture(Stage stage, uint32_t slot, Texture* t) override
    {
        ID3D11ShaderResourceView* view = t ? static_cast<D3D11Texture*>(t)->view.Get() : nullptr;
        if (slot < MaxTextures) {
            ID3D11ShaderResourceView*& have = haveView[stage == Stage::Vertex ? 0 : 1][slot];
            if (filter && have == view) return;
            have = view;
        }
        if (stage == Stage::Vertex) c->VSSetShaderResources(slot, 1, &view);
        else c->PSSetShaderResources(slot, 1, &view);
    }
    void sampler(Stage stage, uint32_t slot, Sampler* s) override
    {
        ID3D11SamplerState* state = s ? static_cast<D3D11Sampler*>(s)->state.Get() : nullptr;
        if (slot < MaxTextures) {
            ID3D11SamplerState*& have = haveSampler[stage == Stage::Vertex ? 0 : 1][slot];
            if (filter && have == state) return;
            have = state;
        }
        if (stage == Stage::Vertex) c->VSSetSamplers(slot, 1, &state);
        else c->PSSetSamplers(slot, 1, &state);
    }
    void draw(uint32_t vertices, uint32_t firstVertex) override { if (!skipDraws()) c->Draw(vertices, firstVertex); }
    void drawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex, uint32_t instances) override
    {
        if (skipDraws()) return;
        if (instances == 1) c->DrawIndexed(indices, firstIndex, baseVertex);
        else c->DrawIndexedInstanced(indices, instances, firstIndex, baseVertex, 0);
    }
    void updateBuffer(Buffer* buffer, uint32_t offset, const void* data, uint32_t size, bool discard) override
    {
        auto* b = static_cast<D3D11Buffer*>(buffer);
        if (!b || !size || offset + size > b->size) return;
        if (b->dynamic) {
            D3D11_MAPPED_SUBRESOURCE map;
            const D3D11_MAP mode = discard ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;
            if (!device.check(c->Map(b->buffer.Get(), 0, mode, 0, &map), "Map buffer")) return;
            std::memcpy(static_cast<uint8_t*>(map.pData) + offset, data, size);
            c->Unmap(b->buffer.Get(), 0);
        } else {
            const D3D11_BOX box = { offset, 0, 0, offset + size, 1, 1 };
            c->UpdateSubresource(b->buffer.Get(), 0, b->kind == BufferKind::Constant ? nullptr : &box, data, 0, 0);
        }
    }
    void updateTexture(Texture* texture, const Region& r, const void* data, uint32_t rowPitch,
                       uint32_t slicePitch) override
    {
        auto* t = static_cast<D3D11Texture*>(texture);
        if (!t) return;
        const bool block = formatInfo(t->format).block;
        const UINT right = block ? (r.x + r.width + 3) & ~3u : r.x + r.width;
        const UINT bottom = block ? (r.y + r.height + 3) & ~3u : r.y + r.height;
        const D3D11_BOX box = { r.x, r.y, r.z, right, bottom, r.z + r.depth };
        const bool whole = !r.x && !r.y && !r.z && r.width == std::max(1u, t->width >> r.level) &&
                           r.height == std::max(1u, t->height >> r.level);
        c->UpdateSubresource(t->resource.Get(), subresource(*t, r), whole ? nullptr : &box, data, rowPitch, slicePitch);
    }
    void copyTexture(Texture* destination, const Region& to, Texture* source, const Region& from) override
    {
        auto* out = static_cast<D3D11Texture*>(destination);
        auto* in = static_cast<D3D11Texture*>(source);
        if (!out || !in) return;
        if (in->samples > 1 && (in->usage & UsageDepthStencil)) {
            if (out->samples == 1 && out->width == in->width && out->height == in->height) device.resolveDepth(*out, *in);
            return;
        }
        if (in->samples > 1) {   // multisampled source: resolve (whole surface, equal size) into a single-sample target
            if (out->samples == 1 && in->light) {
                c->ResolveSubresource(in->light.Get(), 0, in->resource.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
                const D3D11_BOX box = { from.x, from.y, from.z, from.x + from.width, from.y + from.height, from.z + from.depth };
                c->CopySubresourceRegion(out->resource.Get(), subresource(*out, to), to.x, to.y, to.z, in->light.Get(), 0, from.width ? &box : nullptr);
            } else if (out->samples == 1 && out->width == in->width && out->height == in->height && !from.width) {
                c->ResolveSubresource(out->resource.Get(), subresource(*out, to), in->resource.Get(), 0, formatInfo(in->format).view);
            } else if (out->samples == 1) {   // partial or scaled: resolve to a temporary, then copy the box
                D3D11_TEXTURE2D_DESC td = {};
                td.Width = in->width; td.Height = in->height; td.MipLevels = 1; td.ArraySize = 1;
                td.Format = formatInfo(in->format).view; td.SampleDesc.Count = 1; td.BindFlags = 0;
                ComPtr<ID3D11Texture2D> tmp;
                if (SUCCEEDED(device.device_->CreateTexture2D(&td, nullptr, &tmp))) {
                    c->ResolveSubresource(tmp.Get(), 0, in->resource.Get(), 0, td.Format);
                    if (!from.width) {
                        c->CopySubresourceRegion(out->resource.Get(), subresource(*out, to), to.x, to.y, to.z, tmp.Get(), 0, nullptr);
                    } else {
                        const D3D11_BOX box = { from.x, from.y, from.z, from.x + from.width, from.y + from.height, from.z + from.depth };
                        c->CopySubresourceRegion(out->resource.Get(), subresource(*out, to), to.x, to.y, to.z, tmp.Get(), 0, &box);
                    }
                }
            } else if (out->samples == in->samples && !from.width) {
                c->CopySubresourceRegion(out->resource.Get(), 0, 0, 0, 0, in->resource.Get(), 0, nullptr);
            }
            return;
        }
        if (out->samples > 1) return;   // single-sample into multisampled: not supported (a draw would be needed)
        if (!from.width) {
            c->CopySubresourceRegion(out->resource.Get(), subresource(*out, to), 0, 0, 0, in->resource.Get(),
                                     subresource(*in, from), nullptr);
        } else {
            const D3D11_BOX box = { from.x, from.y, from.z, from.x + from.width, from.y + from.height,
                                    from.z + from.depth };
            c->CopySubresourceRegion(out->resource.Get(), subresource(*out, to), to.x, to.y, to.z, in->resource.Get(),
                                     subresource(*in, from), &box);
        }
    }
    void beginQuery(Query* query) override
    {
        auto* q = static_cast<D3D11Query*>(query);
        if (!q) return;
        q->ended = false;
        c->Begin(q->query.Get());
    }
    void endQuery(Query* query) override
    {
        auto* q = static_cast<D3D11Query*>(query);
        if (!q) return;
        c->End(q->query.Get());
        q->ended = true;
    }
};

void D3D11Device::setConstants(Stage stage, uint32_t slot, const void* data, uint32_t size)
{
    if (slot >= MaxConstantSlots || !size) return;
    ID3D11DeviceContext* c = context_.Get();
    const bool vertex = stage == Stage::Vertex;
    D3D11_MAPPED_SUBRESOURCE map;
    // a shader sees at most 4096 constants of 16 bytes
    // [CHOSEN, not recovered] Constants go through one renamed (DISCARD) buffer per slot and stage. The offset ring below
    // (MAP_NO_OVERWRITE + VS/PSSetConstantBuffers1) made whole draws read wrong constants on AMD (black objects, black
    // frames; verified 2026-12-22: only this switch removed the flicker). BF2_DX11_CBRING=1 brings the ring back for tests.
    static const bool useRing = std::getenv("BF2_DX11_CBRING") != nullptr;
    if (ringBuffer_ && size <= 65536 && useRing) {
        uint32_t offset = 0;
        if (!ring_.allocate(size, offset)) {
            ring_.reset();
            ringFresh_ = true;
            ring_.allocate(size, offset);
        }
        const D3D11_MAP mode = ringFresh_ ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;
        if (!check(c->Map(ringBuffer_.Get(), 0, mode, 0, &map), "Map constant ring")) return;
        std::memcpy(static_cast<uint8_t*>(map.pData) + offset, data, size);
        c->Unmap(ringBuffer_.Get(), 0);
        ringFresh_ = false;
        const UINT first = offset / 16, count = ((size + 255u) & ~255u) / 16;
        if (vertex) context1_->VSSetConstantBuffers1(slot, 1, ringBuffer_.GetAddressOf(), &first, &count);
        else context1_->PSSetConstantBuffers1(slot, 1, ringBuffer_.GetAddressOf(), &first, &count);
        return;
    }
    // drivers without D3D11.1 buffer ranges: one renamed buffer per slot
    ComPtr<ID3D11Buffer>& cb = constants_[static_cast<int>(stage)][slot];
    uint32_t& have = constantSize_[static_cast<int>(stage)][slot];
    const uint32_t rounded = (size + 15u) & ~15u;
    bool recreated = false;
    if (have < rounded) {
        recreated = true;
        const D3D11_BUFFER_DESC d = { rounded, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE,
                                      0, 0 };
        if (!check(device_->CreateBuffer(&d, nullptr, cb.ReleaseAndGetAddressOf()), "constant buffer")) return;
        have = rounded;
    }
    static const bool filter = std::getenv("BF2_DX11_NOSTATECACHE") == nullptr;
    std::vector<uint8_t>& last = constantData_[static_cast<int>(stage)][slot];
    bool& bound = constantBound_[static_cast<int>(stage)][slot];
    if (last.size() == size && std::memcmp(last.data(), data, size) == 0 && filter && !recreated) {
        // same bytes: the renamed buffer still holds them (DISCARD keeps the last written content)
        if (bound) return;
    } else {
        if (!check(c->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map), "Map constants")) return;
        std::memcpy(map.pData, data, size);
        c->Unmap(cb.Get(), 0);
        last.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    }
    bound = true;
    if (vertex) c->VSSetConstantBuffers(slot, 1, cb.GetAddressOf());
    else c->PSSetConstantBuffers(slot, 1, cb.GetAddressOf());
}

void D3D11Device::submit(const CommandList& list)
{
    if (validate_) validate(list, invalid_);
    context_->ClearState();
    std::memset(constantBound_, 0, sizeof constantBound_);
    Replayer replayer(*this);
    if (!replay(list, replayer)) check(E_FAIL, "unknown command");
}

bool D3D11Device::readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out)
{
    auto t = std::static_pointer_cast<D3D11Texture>(texture);
    ComPtr<ID3D11Texture2D> source;
    if (!t || FAILED(t->resource.As(&source))) return false;
    D3D11_TEXTURE2D_DESC d;
    source->GetDesc(&d);
    if (d.SampleDesc.Count > 1) {   // resolve first
        D3D11_TEXTURE2D_DESC rd = d;
        rd.SampleDesc.Count = 1; rd.BindFlags = 0; rd.MiscFlags = 0; rd.CPUAccessFlags = 0; rd.Usage = D3D11_USAGE_DEFAULT;
        ComPtr<ID3D11Texture2D> resolved;
        if (!check(device_->CreateTexture2D(&rd, nullptr, &resolved), "resolve texture")) return false;
        context_->ResolveSubresource(resolved.Get(), 0, source.Get(), 0, t->light ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : d.Format);
        source = resolved;
        source->GetDesc(&d);
    }
    d.Width = std::max(1u, t->width >> level);
    d.Height = std::max(1u, t->height >> level);
    d.MipLevels = d.ArraySize = 1;
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (!check(device_->CreateTexture2D(&d, nullptr, &staging), "staging texture")) return false;
    context_->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, source.Get(), face * t->levels + level, nullptr);
    D3D11_MAPPED_SUBRESOURCE map;
    if (!check(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map), "Map staging")) return false;
    const FormatInfo f = formatInfo(t->format);
    const uint32_t columns = f.block ? (d.Width + 3) / 4 : d.Width, rows = f.block ? (d.Height + 3) / 4 : d.Height;
    out.resize(static_cast<size_t>(columns) * f.bytes * rows);
    for (uint32_t y = 0; y < rows; ++y)
        std::memcpy(&out[static_cast<size_t>(y) * columns * f.bytes],
                    static_cast<const uint8_t*>(map.pData) + static_cast<size_t>(y) * map.RowPitch, columns * f.bytes);
    context_->Unmap(staging.Get(), 0);
    return true;
}

bool D3D11Device::readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out)
{
    auto b = std::static_pointer_cast<D3D11Buffer>(buffer);
    if (!b) return false;
    D3D11_BUFFER_DESC d;
    b->buffer->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    if (!check(device_->CreateBuffer(&d, nullptr, &staging), "staging buffer")) return false;
    context_->CopyResource(staging.Get(), b->buffer.Get());
    D3D11_MAPPED_SUBRESOURCE map;
    if (!check(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map), "Map staging")) return false;
    out.assign(static_cast<const uint8_t*>(map.pData), static_cast<const uint8_t*>(map.pData) + b->size);
    context_->Unmap(staging.Get(), 0);
    return true;
}

TextureRef D3D11Device::wrap(ID3D11Texture2D* texture, const TextureDesc& desc)
{
    auto out = std::make_shared<D3D11Texture>();
    out->width = desc.width;
    out->height = desc.height;
    out->format = desc.format;
    out->usage = UsageRenderTarget | UsagePresent;
    out->resource = texture;
    out->targets.emplace_back();
    if (!check(device_->CreateRenderTargetView(texture, nullptr, &out->targets.back()), "back buffer view"))
        return nullptr;
    return out;
}

TextureRef D3D11Device::createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen)
{
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    if (FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return nullptr;
    DXGI_SWAP_CHAIN_DESC d = {};
    d.BufferDesc.Width = width;
    d.BufferDesc.Height = height;
    d.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; // no sRGB conversion, as D3D9
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 1;
    d.OutputWindow = static_cast<HWND>(window);
    d.Windowed = TRUE;
    d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    chainFlags_ = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    tearing_ = false;
    // [CHOSEN, not recovered] BF2_DX11_FLIP=1: flip model swap chain (cheaper present, no DWM blt, tearing when uncapped). Off by default.
    static const bool flip = [] { const char* v = std::getenv("BF2_DX11_FLIP"); return v && v[0] == '1'; }();
    if (flip && !fullscreen) {
        ComPtr<IDXGIFactory5> factory5;
        BOOL tearing = FALSE;
        if (SUCCEEDED(factory.As(&factory5)) &&
            SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing)) && tearing)
            tearing_ = true;
        d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        chainFlags_ = tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    }
    d.Flags = chainFlags_;
    releaseChain();
    if (!check(factory->CreateSwapChain(device_.Get(), &d, &chain_), "CreateSwapChain")) return nullptr;
    factory->MakeWindowAssociation(d.OutputWindow, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    return resizeSwapChain(width, height, fullscreen);
}

TextureRef D3D11Device::resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen)
{
    if (!chain_) return nullptr;
    context_->ClearState();
    context_->Flush();
    if (fullscreen) fullscreen_ = enterFullscreen(chain_.Get());
    else {
        chain_->SetFullscreenState(FALSE, nullptr);
        fullscreen_ = false;
    }
    left_.store(false, std::memory_order_release);
    if (!check(chain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, chainFlags_),
               "ResizeBuffers (is an old back buffer still referenced?)")) return nullptr;
    ComPtr<ID3D11Texture2D> back;
    if (!check(chain_->GetBuffer(0, IID_PPV_ARGS(&back)), "GetBuffer")) return nullptr;
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = Format::BGRA8;
    return wrap(back.Get(), desc);
}

bool D3D11Device::present(uint32_t interval)
{
    ++frame_;
    if (!chain_) return false;
    const HRESULT shown = chain_->Present(interval, !interval && tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0);
    if (fullscreen_) {
        BOOL still = TRUE;
        if (shown == DXGI_STATUS_OCCLUDED || (SUCCEEDED(chain_->GetFullscreenState(&still, nullptr)) && !still)) left_.store(true, std::memory_order_release);
    }
    if (left_.load(std::memory_order_relaxed)) return false;     // its buffers are gone, nothing more to say
    return check(shown, "Present");
}

std::vector<std::string> D3D11Device::debugMessages()
{
    std::vector<std::string> out;
    out.swap(invalid_);
    if (!messages_) return out;
    const UINT64 count = messages_->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T size = 0;
        messages_->GetMessage(i, nullptr, &size);
        std::vector<uint8_t> storage(size);
        auto* m = reinterpret_cast<D3D11_MESSAGE*>(storage.data());
        if (SUCCEEDED(messages_->GetMessage(i, m, &size)) && m->Severity <= D3D11_MESSAGE_SEVERITY_WARNING)
            out.emplace_back(m->pDescription);
    }
    messages_->ClearStoredMessages();
    return out;
}

} // namespace

std::unique_ptr<Device> createD3D11Device(const DeviceDesc& desc, std::string& error)
{
    std::unique_ptr<D3D11Device> device(new D3D11Device);
    if (!device->init(desc, error)) return nullptr;
    return std::move(device);
}

} // namespace bf2rhi
