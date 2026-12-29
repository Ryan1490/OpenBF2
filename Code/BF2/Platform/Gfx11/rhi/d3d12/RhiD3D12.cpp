// [CHOSEN, not recovered] DX12 renderer: the D3D12 backend of bf2rhi. Loads d3d12.dll and dxgi.dll at run time, so
// an image that runs on D3D9 or D3D11 has no new import.
//
// One direct queue and one command list. submit() records into the open list; the list is executed at present, when
// something is read back, when a query is asked for, and every few thousand draws. Each of FramesInFlight frames has
// its own allocator, upload pages, descriptor heaps and references, reused after the frame's fence value passed.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../DrawingCard.h"
#include "../Fullscreen.h"
#include "../RhiCommandStream.h"
#include "../RhiPipelineCache.h"
#include "../RhiReflect.h"
#include "../RhiValidate.h"
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_5.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace bf2rhi {
namespace {

using Microsoft::WRL::ComPtr;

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

const D3D12_RESOURCE_STATES kShaderRead = static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
const D3D12_RESOURCE_STATES kVertexRead = static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);

enum : uint32_t {
    TableSize = MaxTextures, VertexTextures = 4, ViewHeapSize = 65536, SamplerHeapSize = 2048, QueryHeapSize = 8192,
    UploadPageSize = 4u << 20, DrawsPerExecute = 2000, SwapBuffers = 2, MaxSwapBuffers = 4
};
enum : uint32_t { // root parameters: one for each texture a shader may read (Direct3D 9 has four for a vertex shader)
    RootVertexConstants = 0, RootPixelConstants = 4, RootPixelViews = 8, RootVertexViews = RootPixelViews + TableSize,
    RootVertexSamplers = RootVertexViews + VertexTextures, RootPixelSamplers,
    RootSharedBuffers, RootSharedTextures = RootSharedBuffers + MaxSharedBuffers, RootCount = RootSharedTextures + MaxSharedTextures
};

uint32_t align(uint32_t value, uint32_t to) { return (value + to - 1) / to * to; }

// CPU descriptors with a free list. Objects keep their pool alive, so they may outlive the device object.
class DescriptorPool {
public:
    void init(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type)
    {
        device_ = device;
        type_ = type;
        step_ = device->GetDescriptorHandleIncrementSize(type);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE take()
    {
        std::lock_guard<std::mutex> lock(lock_);
        if (free_.empty()) {
            const D3D12_DESCRIPTOR_HEAP_DESC d = { type_, 256, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 };
            ComPtr<ID3D12DescriptorHeap> heap;
            if (FAILED(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&heap)))) return {};
            D3D12_CPU_DESCRIPTOR_HANDLE at = heap->GetCPUDescriptorHandleForHeapStart();
            for (uint32_t i = 0; i < 256; ++i, at.ptr += step_) free_.push_back(at);
            heaps_.push_back(heap);
        }
        const D3D12_CPU_DESCRIPTOR_HANDLE out = free_.back();
        free_.pop_back();
        return out;
    }
    void give(D3D12_CPU_DESCRIPTOR_HANDLE handle)
    {
        std::lock_guard<std::mutex> lock(lock_);
        if (handle.ptr) free_.push_back(handle);
    }

private:
    ComPtr<ID3D12Device> device_;
    D3D12_DESCRIPTOR_HEAP_TYPE type_ = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    uint32_t step_ = 0;
    std::mutex lock_;
    std::vector<ComPtr<ID3D12DescriptorHeap>> heaps_;
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> free_;
};
using PoolRef = std::shared_ptr<DescriptorPool>;

// D3D12 does not keep what the GPU still uses. Destroyed objects leave their native objects here until the fence
// passed the work that was recorded when they died.
// [CHOSEN, not recovered] Buffers of up to a megabyte lie in heaps of 16 MB. Each had a heap of its own from the system, and to make one took the game's thread
// tens of microseconds, in the middle of a frame: a vertex buffer is converted when it is first drawn. BF2_DX_OWNHEAPS=1: as before.
struct BufferHeaps {
    static constexpr uint32_t kPage = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT, kPages = 256, kLargest = 16;
    struct Block { ComPtr<ID3D12Heap> heap; std::array<bool, kPages> used; uint32_t free; };
    struct Place { ComPtr<ID3D12Heap> heap; uint32_t block = 0, first = 0, pages = 0; };
    std::vector<Block> blocks;
    bool take(ID3D12Device* device, uint32_t pages, Place& out)
    {
        for (uint32_t b = 0; b < blocks.size(); ++b) {
            if (blocks[b].free < pages) continue;
            for (uint32_t at = 0, run = 0; at < kPages; ++at) {
                run = blocks[b].used[at] ? 0 : run + 1;
                if (run == pages) return mark(b, at + 1 - pages, pages, out);
            }
        }
        D3D12_HEAP_DESC d = {};
        d.SizeInBytes = static_cast<UINT64>(kPage) * kPages;
        d.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
        d.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
        Block made;
        if (FAILED(device->CreateHeap(&d, IID_PPV_ARGS(&made.heap)))) return false;
        made.used.fill(false);
        made.free = kPages;
        blocks.push_back(std::move(made));
        return mark(static_cast<uint32_t>(blocks.size() - 1), 0, pages, out);
    }
    void give(const Place& p)
    {
        if (p.block >= blocks.size() || blocks[p.block].heap != p.heap) return;
        for (uint32_t i = 0; i < p.pages; ++i) blocks[p.block].used[p.first + i] = false;
        blocks[p.block].free += p.pages;
    }
private:
    bool mark(uint32_t block, uint32_t first, uint32_t pages, Place& out)
    {
        for (uint32_t i = 0; i < pages; ++i) blocks[block].used[first + i] = true;
        blocks[block].free -= pages;
        out.heap = blocks[block].heap;
        out.block = block;
        out.first = first;
        out.pages = pages;
        return true;
    }
};

// [CHOSEN, not recovered] Every texture has one place, for good, in the heap that the shaders read, and a draw says where each of its textures is. Before, a
// table was put together for each set of textures, with the same one in many places, and a card looks up every place anew: a draw that changed its set cost an
// RTX 4070 Ti 0.17 us and a GeForce 940MX 1.4 us more than one that did not, now half of it.
struct ViewPlaces {
    ComPtr<ID3D12DescriptorHeap> heap;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = {};
    uint32_t step = 0, next = 1;            // 0: no texture
    std::vector<uint32_t> free;
    uint32_t take()
    {
        if (!free.empty()) { const uint32_t place = free.back(); free.pop_back(); return place; }
        return next < ViewHeapSize ? next++ : 0;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE at(uint32_t place) const { return { cpu.ptr + static_cast<SIZE_T>(place) * step }; }
};

struct Graveyard {
    std::mutex lock;
    BufferHeaps heaps;
    ViewPlaces views;
    uint64_t next = 1; // the fence value that covers everything recorded so far
    bool closed = false; // the device is gone and idle
    struct Item { uint64_t fence; BufferHeaps::Place place; ComPtr<IUnknown> object; uint32_t view; };        // the heap goes after what lies in it
    std::vector<Item> items;

    void bury(IUnknown* object, const BufferHeaps::Place& place = BufferHeaps::Place(), uint32_t view = 0)
    {
        std::lock_guard<std::mutex> guard(lock);
        if (object && !closed) items.push_back({ next, place, object, view });
    }
    void collect(uint64_t done)
    {
        std::lock_guard<std::mutex> guard(lock);
        size_t kept = 0;
        for (Item& i : items) {
            if (i.fence > done) { if (&items[kept] != &i) items[kept] = std::move(i); ++kept; continue; }
            i.object.Reset();
            if (i.place.pages) heaps.give(i.place);
            if (i.view) views.free.push_back(i.view);
        }
        items.resize(kept);
    }
};
using GraveyardRef = std::shared_ptr<Graveyard>;

struct Upload { ComPtr<ID3D12Resource> resource; uint8_t* map = nullptr; uint64_t fence = 0; D3D12_GPU_VIRTUAL_ADDRESS gpu = 0; };

struct D3D12Buffer : Buffer {
    BufferHeaps::Place place;        // static and small: where it lies, before the resource, which goes first
    ComPtr<ID3D12Resource> resource; // static
    Upload current;                  // dynamic: renamed on discard
    std::vector<Upload> retired;
    GraveyardRef graveyard;
    // [CHOSEN, not recovered] Static: its address, and the state the open command list (D3D12Device::openList_) left it in. In a list that has not used
    // it yet it is in the common state, and its first use there puts it into the state it needs without a barrier.
    D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
    uint32_t view = 0;               // of a storage: all its words (ViewPlaces)
    uint64_t usedIn = 0;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    D3D12_RESOURCE_STATES readState() const { return kind == BufferKind::Index ? D3D12_RESOURCE_STATE_INDEX_BUFFER : D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER; }

    ~D3D12Buffer() override
    {
        if (!graveyard) return;
        graveyard->bury(resource.Get(), place, view);
        graveyard->bury(current.resource.Get());
        for (const Upload& u : retired) graveyard->bury(u.resource.Get());
    }
};
struct D3D12Texture : Texture {
    ComPtr<ID3D12Resource> resource;
    D3D12_RESOURCE_STATES rest = kShaderRead;
    ComPtr<ID3D12Resource> light;     // TextureDesc::light: one sample for each pixel, on the way to a typed image; rests as RESOLVE_DEST
    PoolRef targetViews, depthViews;
    uint32_t place = 0;               // ViewPlaces
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> targets, depths; // face * levels + level
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> depthsReadOnly;  // the same, D3D12_DSV_FLAG_READ_ONLY_*: depth test, no write, readable as a shader resource
    // the swap chain's back buffer: resource and target view follow the current index
    bool swap = false;
    ComPtr<ID3D12Resource> buffers[MaxSwapBuffers];
    D3D12_CPU_DESCRIPTOR_HANDLE bufferViews[MaxSwapBuffers] = {};
    uint32_t bufferCount = SwapBuffers;   // buffers and views in use
    GraveyardRef graveyard;

    ~D3D12Texture() override
    {
        // the swap chain's buffers must go at once, or ResizeBuffers fails; the device is idle then
        if (graveyard && !swap) graveyard->bury(resource.Get(), BufferHeaps::Place(), place);
        if (graveyard && light) graveyard->bury(light.Get());
        if (targetViews)
            for (const auto& h : swap ? std::vector<D3D12_CPU_DESCRIPTOR_HANDLE>(bufferViews, bufferViews + bufferCount)
                                      : targets) targetViews->give(h);
        if (depthViews)
            for (const auto& h : depths) depthViews->give(h);
        if (depthViews)
            for (const auto& h : depthsReadOnly) depthViews->give(h);
    }
};
struct D3D12Shader : Shader {};
struct D3D12Compute : Compute {
    ComPtr<ID3D12PipelineState> state;
    GraveyardRef graveyard;
    ~D3D12Compute() override
    {
        if (graveyard) graveyard->bury(state.Get());
    }
};
struct D3D12Pipeline : Pipeline {
    ComPtr<ID3D12PipelineState> state;          // empty when the card has refused it
    std::atomic<bool> underWay{ false };        // a thread of Makers is at it: `state` is not to be looked at
    D3D12_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    bool scissor = false;
    float shift = 0.0f;                         // depthRangeFor
    GraveyardRef graveyard;
    ~D3D12Pipeline() override
    {
        if (graveyard) graveyard->bury(state.Get());
    }
};
// [CHOSEN, not recovered] The pipelines that a draw is the first to ask for are made by threads of their own, several at once, and the submit thread waits for one
// when it comes to its draw. Made one after the other by the game's thread, the five hundred of a map that no earlier session has left (PipelineCache::open),
// after every change of a shader too, held the game up for 6.4 s in all on a Ryzen 7 5800X3D, most of it in the first picture.
class Makers {
public:
    void add(std::shared_ptr<D3D12Pipeline> pipeline, std::function<void()> make)
    {
        std::lock_guard<std::mutex> guard(lock_);
        pipeline->underWay.store(true, std::memory_order_relaxed);
        tasks_.push_back({ std::move(pipeline), std::move(make) });
        const size_t most = std::min(8u, std::max(1u, std::thread::hardware_concurrency() / 2));
        if (threads_.size() < most && threads_.size() < tasks_.size() + busy_) threads_.emplace_back([this] { work(); });
        changed_.notify_all();
    }
    void wait(const D3D12Pipeline& pipeline)
    {
        std::unique_lock<std::mutex> guard(lock_);
        changed_.wait(guard, [&] { return !pipeline.underWay.load(std::memory_order_relaxed); });
    }
    void close()
    {
        { std::lock_guard<std::mutex> guard(lock_); stop_ = true; }
        changed_.notify_all();
        for (std::thread& t : threads_) t.join();
        threads_.clear();
        std::lock_guard<std::mutex> guard(lock_);
        for (Task& t : tasks_) t.pipeline->underWay.store(false, std::memory_order_relaxed);
        tasks_.clear();
        changed_.notify_all();
    }

private:
    struct Task { std::shared_ptr<D3D12Pipeline> pipeline; std::function<void()> make; };
    void work()
    {
        std::unique_lock<std::mutex> guard(lock_);
        for (;;) {
            changed_.wait(guard, [this] { return stop_ || !tasks_.empty(); });
            if (stop_) return;
            Task task = std::move(tasks_.front());
            tasks_.pop_front();
            ++busy_;
            guard.unlock();
            task.make();
            guard.lock();
            --busy_;
            task.pipeline->underWay.store(false, std::memory_order_release);
            changed_.notify_all();
            guard.unlock();
            task = Task();                      // may be the last to hold it
            guard.lock();
        }
    }
    std::mutex lock_;
    std::condition_variable changed_;
    std::deque<Task> tasks_;
    std::vector<std::thread> threads_;
    size_t busy_ = 0;
    bool stop_ = false;
};
struct D3D12Sampler : Sampler {
    PoolRef pool;
    D3D12_CPU_DESCRIPTOR_HANDLE handle = {};
    ~D3D12Sampler() override { if (pool) pool->give(handle); }
};
struct D3D12Query : Query {
    std::vector<uint32_t> slots; // one per stretch of an occlusion query, one for a timestamp
    std::atomic<uint64_t> fence{ 0 };   // 0: ended but not executed yet. Atomic: the draw thread reads it without a lock (queryPoll)
    std::atomic<bool> ended{ false };
    bool running = false;
};

struct Frame {
    ComPtr<ID3D12CommandAllocator> allocator;
    uint64_t fence = 0;
    std::vector<Upload> pages;
    size_t page = 0;
    uint32_t pageUsed = 0;
    std::vector<Upload> large; // allocations bigger than a page
    uint64_t uploaded = 0;
    std::vector<std::shared_ptr<Object>> retained;
    std::vector<ComPtr<ID3D12DescriptorHeap>> retiredHeaps;
    std::vector<uint32_t> gpuSlots; // [TEMP] BF2_DX_GPUTIME: first timestamp slot of each list of the frame
};

struct Allocation { ID3D12Resource* resource = nullptr; uint32_t offset = 0; uint8_t* cpu = nullptr; D3D12_GPU_VIRTUAL_ADDRESS gpu = 0; };

class D3D12Device final : public Device {
public:
    ~D3D12Device() override;
    bool init(const DeviceDesc& desc, std::string& error);

    BufferRef createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial) override;
    TextureRef createTexture(const TextureDesc& desc) override;
    ShaderRef createShader(Stage stage, const void* bytecode, size_t size) override;
    PipelineRef createPipeline(const PipelineDesc& desc) override;
    PipelineRef createPipelineSoon(const PipelineDesc& desc) override;
    SamplerRef createSampler(const SamplerState& state) override;
    bool computes() const override { return computeRoot_ != nullptr; }
    ComputeRef createCompute(const void* bytecode, size_t size) override;
    BufferRef createStorage(uint32_t size) override;
    uint64_t frameNumber() const override { return frameNumber_; }
    uint32_t supportedSamples(Format format, uint32_t requested) override
    {
        const FormatInfo f = formatInfo(format);
        for (uint32_t n = std::min<uint32_t>(requested, 8); n > 1; --n) {
            D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q = {};
            q.Format = f.depth != DXGI_FORMAT_UNKNOWN ? f.depth : f.view;
            q.SampleCount = n;
            if (SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &q, sizeof q)) && q.NumQualityLevels > 0) return n;
        }
        return 1;
    }
    void submit(const CommandList& list) override;
    void submitBatch(const CommandList* const* lists, size_t count) override;
    uint32_t parallelWorkers() const override { return parallelWorkers_; }
    QueryRef createQuery(QueryKind kind) override;
    bool queryData(const QueryRef& query, void* out, uint32_t size, bool flush) override;
    int queryPoll(const QueryRef& query) override;
    bool queryAnswer(const QueryRef& query, void* out, uint32_t size) override;
    void queryWait(const QueryRef& query, uint32_t milliseconds) override;
    bool readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out) override;
    bool readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out) override;
    TextureRef createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen) override;
    TextureRef resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen) override;
    bool leftFullscreen() const override { return left_.load(std::memory_order_acquire); }
    bool present(uint32_t interval) override;
    const std::string& adapterName() const override { return adapter_; }
    // [CHOSEN, not recovered] The parts of a frame keep the card from waiting for its end (Device::sendAhead), and each costs the card a few hundredths of a
    // millisecond. While one runs and another waits, the next is not worth it: a card that is behind gets a frame in two parts instead of six.
    // BF2_DX_ALLPARTS=1 sends them all.
    void start(bool now) override
    {
        static const bool all = std::getenv("BF2_DX_ALLPARTS") != nullptr;
        if (now || all || eventWaits_ || (worked_ && fence_->GetCompletedValue() >= parts_[0])) execute();
    }
    bool worksInSubmit() const override { return true; }
    bool makesWholePipelines() const override { return true; }
    bool readsOpaque() const override { return true; }
    bool resolvesDepth() const override { return true; }     // ID3D12GraphicsCommandList1, Windows 10 of 2017
    size_t uploadMemory() const override
    {
        size_t pages = 0;
        for (const Frame& f : frames_) pages += f.pages.size();
        return pages * UploadPageSize;
    }
    std::string lastError() const override;
    std::vector<std::string> debugMessages() override;

private:
    friend struct Replayer;
    friend struct PreSink;
    bool check(HRESULT hr, const char* what);
    bool createRoot(PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize);
    std::shared_ptr<D3D12Pipeline> pipelineOf(const PipelineDesc& desc);
    bool makePipeline(D3D12Pipeline& out, const PipelineDesc& desc);
    ComPtr<ID3D12Resource> committed(D3D12_HEAP_TYPE heap, const D3D12_RESOURCE_DESC& desc,
                                     D3D12_RESOURCE_STATES state, const char* what, const D3D12_CLEAR_VALUE* clear = nullptr);
    Upload uploadBuffer(uint32_t size);
    Allocation allocate(uint32_t size, uint32_t alignment);
    void signal();
    void open();
    void execute();
    void wait(uint64_t value);
    void waitIdle();
    void reclaim(Frame& frame);
    void barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after,
                 UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES);
    void beginSegment(D3D12Query& query);
    void endSegment(D3D12Query& query);
    // Parallel recording (BF2_DX12_PARALLEL=<workers>, default 0 = off). These take resourceLock_ while lists record at once.
    D3D12_GPU_DESCRIPTOR_HANDLE samplerTableShared(Sampler* const* samplers, ID3D12DescriptorHeap*& heap);
    ID3D12DescriptorHeap* samplerHeapShared();
    bool updateDynamic(D3D12Buffer& b, uint32_t offset, const void* data, uint32_t size, bool discard);
    void recordParallel(const CommandList* const* lists, size_t count, const std::vector<size_t>& groupStart);
    bool ensureRecorders(size_t count);
    D3D12_GPU_DESCRIPTOR_HANDLE samplerTable(Sampler* const* samplers);
    bool newSamplerHeap();
    void releaseChain();

    ComPtr<IDXGIFactory4> factory_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Fence> fence_;
    HANDLE event_ = nullptr;
    uint64_t signalled_ = 0;
    uint64_t parts_[2] = {};        // what the last two parts signalled, the older one first
    bool worked_ = false;           // the open list draws, clears or copies pictures
    bool eventWaits_ = false;       // and somebody will ask whether the card has come to a place in it
    ComPtr<ID3D12GraphicsCommandList> list_;
    bool open_ = false;
    uint32_t draws_ = 0;

    // Parallel recording: one command list and one allocator per frame in flight for each bf2rhi list of a batch, a worker
    // pool, and a lock for the shared transient data (upload pages, descriptor heaps) while they record.
    struct Recorder {
        ComPtr<ID3D12GraphicsCommandList> list;
        ComPtr<ID3D12CommandAllocator> allocator[FramesInFlight];
    };
    struct Pool {
        std::vector<std::thread> threads;
        std::mutex lock;
        std::condition_variable wake, done;
        std::function<void(size_t)> job;
        size_t count = 0, finished = 0;
        size_t next = 0;   // guarded by lock, like count and finished
        uint64_t generation = 0;
        bool claim(size_t& index);
        bool stop = false;
        void start(uint32_t workers);
        void run(size_t tasks, const std::function<void(size_t)>& fn);
        void shutdown();
    };
    Makers makers_;
    uint32_t parallelWorkers_ = 0;
    std::vector<Recorder> recorders_;
    Pool pool_;
    std::mutex resourceLock_;
    std::atomic<bool> parallelActive_{ false };
    Frame frames_[FramesInFlight];
    std::atomic<uint64_t> frameNumber_{ 0 };
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12RootSignature> computeRoot_;  // of the programs of createCompute; without it computes() is false
    uint32_t sharedBuffers_[MaxSharedBuffers] = {};                       // CommandList::share, ViewPlaces; 0: nothing_
    uint32_t sharedTextures_[MaxSharedTextures] = {};                     // ViewPlaces
    std::shared_ptr<D3D12Buffer> nothing_;                                // zeros
    void createComputeRoot(PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize);
    GraveyardRef graveyard_ = std::make_shared<Graveyard>();

    PoolRef targetViews_, depthViews_, samplers_;
    D3D12_CPU_DESCRIPTOR_HANDLE nullSampler_ = {};
    D3D12_GPU_DESCRIPTOR_HANDLE viewsAt_ = {};              // the start of graveyard_->views.heap, as the card sees it
    uint32_t viewStep_ = 0, samplerStep_ = 0;
    ComPtr<ID3D12DescriptorHeap> samplerHeap_;
    uint32_t samplerUsed_ = 0;
    std::map<std::array<uint64_t, MaxTextures>, uint32_t> samplerTables_;   // one key per distinct set of samplers (no heap key)
    bool heapsChanged_ = true;

    ComPtr<ID3D12QueryHeap> occlusionHeap_, timestampHeap_;
    ComPtr<ID3D12Resource> occlusionData_, timestampData_;
    uint64_t *occlusionsAt_ = nullptr, *timestampsAt_ = nullptr;      // where they lie, for as long as they are there
    // [TEMP] BF2_DX_GPUTIME=1: a timestamp at the start and at the end of each command list, read back when the frame is reclaimed. RETIRE-WHEN the GPU-versus-CPU question is answered.
    ComPtr<ID3D12QueryHeap> gpuTimeHeap_;
    ComPtr<ID3D12Resource> gpuTimeData_;
    bool gpuTime_ = false;
    uint32_t gpuTimeNext_ = 0;
    uint64_t gpuPrevEnd_ = 0, gpuFrequency_ = 0;
    double gpuBusy_ = 0, gpuLongest_ = 0, gpuGap_ = 0;
    uint64_t gpuLists_ = 0, gpuReports_ = 0;
    static constexpr uint32_t GpuTimeSlots = 512;
    uint32_t occlusionNext_ = 0, timestampNext_ = 0;
    // [CHOSEN, not recovered] The answers that the open list has got, to be copied at its end. A copy in the middle of a picture makes the card finish all it has begun.
    std::vector<uint32_t> occlusionsEnded_, timestampsEnded_;
    void copyAnswers();
    std::vector<std::shared_ptr<Object>> running_;    // occlusion queries between begin and end
    std::vector<std::shared_ptr<Object>> unexecuted_; // ended queries waiting for the next execute

    std::mutex pendingLock_;
    std::vector<std::pair<std::shared_ptr<D3D12Buffer>, std::vector<uint8_t>>> pending_; // initial data of static buffers
    uint64_t openList_ = 1;                   // the number of the open command list; the state of a buffer (D3D12Buffer::state) ends with it
    // [CHOSEN, not recovered] The tables of samplers that were placed last, by what is in them: many draws of a frame read the same.
    // `made` tells whether a table still is where it was put: samplersMade_ counts on when a new heap begins.
    struct Placed { uint64_t ids[TableSize]; uint64_t made = 0; uint32_t count = 0; D3D12_GPU_DESCRIPTOR_HANDLE at = {}; };
    Placed samplersPlaced_[128];
    uint64_t samplersMade_ = 1;
    template<size_t N, class T> static Placed& placedAs(Placed (&all)[N], T* const* objects, uint32_t count, uint64_t (&ids)[TableSize])
    {
        uint64_t hash = count;
        for (uint32_t i = 0; i < count; ++i) {
            ids[i] = objects[i] ? objects[i]->id : 0;
            hash = (hash ^ ids[i]) * 0x9E3779B97F4A7C15ull;
            hash ^= hash >> 32;
        }
        return all[hash % N];
    }

    ComPtr<IDXGISwapChain3> chain_;
    HANDLE latency_ = nullptr;
    // [CHOSEN, not recovered] Swap chain depth and the DXGI frame latency limit. Defaults are the old values (2 buffers, latency FramesInFlight).
    // BF2_DX12_BUFFERS=<2..4> and BF2_DX12_LATENCY=<1..4> change them: a CPU limit on frames ahead alone does not limit the DXGI queue.
    uint32_t swapBuffers_ = SwapBuffers, maxLatency_ = FramesInFlight;
    HWND window_ = nullptr;
    UINT chainFlags_ = 0;
    bool tearing_ = false, fullscreen_ = false;
    std::atomic<bool> left_{ false };            // see leftFullscreen()
    std::shared_ptr<D3D12Texture> back_;

    ComPtr<ID3D12InfoQueue> messages_;
    bool validate_ = false;
    std::vector<std::string> invalid_;
    std::string adapter_;
    mutable std::mutex errorLock_;
    unsigned reported_ = 0;
    std::string error_;
};

bool D3D12Device::check(HRESULT hr, const char* what)
{
    if (SUCCEEDED(hr)) return true;
    char text[200];
    const HRESULT removed = device_ ? device_->GetDeviceRemovedReason() : S_OK;
    if (FAILED(removed) && std::getenv("BF2_GFX_DX12_DRED")) {
        static bool reported = false;
        ComPtr<ID3D12DeviceRemovedExtendedData> data;
        if (!reported && SUCCEEDED(device_.As(&data))) {
            reported = true;
            D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT crumbs = {};
            if (SUCCEEDED(data->GetAutoBreadcrumbsOutput(&crumbs))) {
                for (const D3D12_AUTO_BREADCRUMB_NODE* n = crumbs.pHeadAutoBreadcrumbNode; n; n = n->pNext) {
                    const UINT done = n->pLastBreadcrumbValue ? *n->pLastBreadcrumbValue : 0;
                    if (done < n->BreadcrumbCount)
                        std::fprintf(stderr, "[TEMP dx dred] list stopped at command %u of %u (op %d), last done op %d\n", done,
                                     n->BreadcrumbCount, done < n->BreadcrumbCount ? int(n->pCommandHistory[done]) : -1,
                                     done ? int(n->pCommandHistory[done - 1]) : -1);
                }
            }
            D3D12_DRED_PAGE_FAULT_OUTPUT fault = {};
            if (SUCCEEDED(data->GetPageFaultAllocationOutput(&fault)) && fault.PageFaultVA)
                std::fprintf(stderr, "[TEMP dx dred] page fault at GPU address 0x%llx\n", static_cast<unsigned long long>(fault.PageFaultVA));
        }
    }
    std::snprintf(text, sizeof text, "%s failed (0x%08lx, device removed reason 0x%08lx)", what,
                  static_cast<unsigned long>(hr), static_cast<unsigned long>(removed));
    std::lock_guard<std::mutex> lock(errorLock_);
    error_ = text;
    // a failed draw or present is silent on the way up, so the log gets the first ones
    if (reported_ < 32) {
        ++reported_;
        std::fprintf(stderr, "bf2dx12: %s\n", text);
        std::fflush(stderr);
    }
    return false;
}

std::string D3D12Device::lastError() const
{
    std::lock_guard<std::mutex> lock(errorLock_);
    return error_;
}

bool D3D12Device::init(const DeviceDesc& desc, std::string& error)
{
    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    auto create = d3d12 ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice")) : nullptr;
    auto serialize = d3d12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
                                 GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    typedef HRESULT(WINAPI * CreateFactory)(UINT, REFIID, void**);
    auto createFactory = dxgi ? reinterpret_cast<CreateFactory>(GetProcAddress(dxgi, "CreateDXGIFactory2")) : nullptr;
    if (!create || !serialize || !createFactory) {
        error = "d3d12.dll is not available";
        return false;
    }
    validate_ = desc.debugLayer;
    if (const char* v = std::getenv("BF2_DX12_PARALLEL")) {   // [CHOSEN, not recovered] lists recorded at once; 0 = off
        parallelWorkers_ = static_cast<uint32_t>(std::max(0, std::min(8, std::atoi(v))));
        if (parallelWorkers_) pool_.start(parallelWorkers_);
    }
    if (std::getenv("BF2_GFX_DX12_DRED")) {
        // [TEMP dx dred] Device Removed Extended Data: a GPU hang names the last command it ran (breadcrumbs) and the page
        // fault address. RETIRE-WHEN the DX12 hang on real vertex data is fixed.
        auto debugInterface = reinterpret_cast<PFN_D3D12_GET_DEBUG_INTERFACE>(GetProcAddress(d3d12, "D3D12GetDebugInterface"));
        ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dred;
        if (debugInterface && SUCCEEDED(debugInterface(IID_PPV_ARGS(&dred)))) {
            dred->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            dred->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            std::fprintf(stderr, "[TEMP dx dred] DRED breadcrumbs and page fault data on\n");
        } else std::fprintf(stderr, "[TEMP dx dred] DRED not available (needs the Windows 10 1809 runtime)\n");
    }
    if (desc.debugLayer) {
        auto debugInterface = reinterpret_cast<PFN_D3D12_GET_DEBUG_INTERFACE>(GetProcAddress(d3d12, "D3D12GetDebugInterface"));
        ComPtr<ID3D12Debug> debug;
        if (debugInterface && SUCCEEDED(debugInterface(IID_PPV_ARGS(&debug)))) {
            debug->EnableDebugLayer();
            ComPtr<ID3D12Debug1> more;
            if (desc.gpuValidation && SUCCEEDED(debug.As(&more))) more->SetEnableGPUBasedValidation(TRUE);
        }
    }
    if (FAILED(createFactory(0, IID_PPV_ARGS(&factory_)))) {
        error = "CreateDXGIFactory2 failed";
        return false;
    }
    ComPtr<IDXGIAdapter1> adapter;
    if (desc.software) factory_->EnumWarpAdapter(IID_PPV_ARGS(&adapter));
    else adapter = drawingCard(factory_.Get());
    const HRESULT hr = create(adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device),
                              reinterpret_cast<void**>(device_.GetAddressOf()));
    if (FAILED(hr)) {
        check(hr, "D3D12CreateDevice");
        error = lastError();
        return false;
    }
    DXGI_ADAPTER_DESC info = {};
    if (adapter && SUCCEEDED(adapter->GetDesc(&info)))
        for (const wchar_t* c = info.Description; *c; ++c) adapter_ += *c < 128 ? static_cast<char>(*c) : '?';
    {
        D3D12_FEATURE_DATA_D3D12_OPTIONS options = {};
        LARGE_INTEGER driver = {};
        device_->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof options);      // for the log
        if (adapter) adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
        char more[120];
        std::snprintf(more, sizeof more, ", driver %u.%u.%u.%u, binding tier %d, heap tier %d", HIWORD(driver.HighPart), LOWORD(driver.HighPart),
                      HIWORD(driver.LowPart), LOWORD(driver.LowPart), static_cast<int>(options.ResourceBindingTier), static_cast<int>(options.ResourceHeapTier));
        adapter_ += more;
    }
    if (desc.debugLayer && SUCCEEDED(device_.As(&messages_))) {
        // no optimised clear value is declared for any target
        D3D12_MESSAGE_ID hide[] = { D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
                                    D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE };
        D3D12_INFO_QUEUE_FILTER filter = {};
        filter.DenyList.NumIDs = 2;
        filter.DenyList.pIDList = hide;
        messages_->AddStorageFilterEntries(&filter);
        // written as they come: a serious one ends the process before debugMessages() is asked
        ComPtr<ID3D12InfoQueue1> live;
        if (SUCCEEDED(device_.As(&live))) {
            DWORD cookie = 0;
            live->RegisterMessageCallback(
                [](D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID, LPCSTR text, void*) {
                    if (severity > D3D12_MESSAGE_SEVERITY_ERROR) return;
                    std::fprintf(stderr, "bf2dx12: %s\n", text);
                    std::fflush(stderr);
                },
                D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &cookie);
        }
    }
    const D3D12_COMMAND_QUEUE_DESC queue = { D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0 };
    if (!check(device_->CreateCommandQueue(&queue, IID_PPV_ARGS(&queue_)), "CreateCommandQueue") ||
        !check(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "CreateFence")) {
        error = lastError();
        return false;
    }
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    for (Frame& f : frames_)
        if (!check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&f.allocator)),
                   "CreateCommandAllocator")) {
            error = lastError();
            return false;
        }
    if (!check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames_[0].allocator.Get(), nullptr,
                                          IID_PPV_ARGS(&list_)), "CreateCommandList") || !createRoot(serialize)) {
        error = lastError();
        return false;
    }
    list_->Close();

    targetViews_ = std::make_shared<DescriptorPool>();
    targetViews_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    depthViews_ = std::make_shared<DescriptorPool>();
    depthViews_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    samplers_ = std::make_shared<DescriptorPool>();
    samplers_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
    viewStep_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    samplerStep_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

    ViewPlaces& views = graveyard_->views;
    const D3D12_DESCRIPTOR_HEAP_DESC places = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, ViewHeapSize, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
    if (!check(device_->CreateDescriptorHeap(&places, IID_PPV_ARGS(&views.heap)), "view heap")) {
        error = lastError();
        return false;
    }
    views.cpu = views.heap->GetCPUDescriptorHandleForHeapStart();
    views.step = viewStep_;
    viewsAt_ = views.heap->GetGPUDescriptorHandleForHeapStart();
    D3D12_SHADER_RESOURCE_VIEW_DESC none = {};
    none.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    none.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    none.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    none.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(nullptr, &none, views.at(0));
    if (computes()) nothing_ = std::static_pointer_cast<D3D12Buffer>(createStorage(4096));
    nullSampler_ = samplers_->take();
    D3D12_SAMPLER_DESC plain = {};
    plain.AddressU = plain.AddressV = plain.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    plain.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    plain.MaxLOD = D3D12_FLOAT32_MAX;
    plain.MaxAnisotropy = 1;
    device_->CreateSampler(&plain, nullSampler_);
    if (!newSamplerHeap()) {
        error = lastError();
        return false;
    }

    D3D12_QUERY_HEAP_DESC q = { D3D12_QUERY_HEAP_TYPE_OCCLUSION, QueryHeapSize, 0 };
    D3D12_RESOURCE_DESC b = {};
    b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    b.Width = QueryHeapSize * 8;
    b.Height = b.DepthOrArraySize = b.MipLevels = 1;
    b.SampleDesc.Count = 1;
    b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (!check(device_->CreateQueryHeap(&q, IID_PPV_ARGS(&occlusionHeap_)), "CreateQueryHeap")) {
        error = lastError();
        return false;
    }
    q.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    check(device_->CreateQueryHeap(&q, IID_PPV_ARGS(&timestampHeap_)), "CreateQueryHeap");
    occlusionData_ = committed(D3D12_HEAP_TYPE_READBACK, b, D3D12_RESOURCE_STATE_COPY_DEST, "query readback");
    timestampData_ = committed(D3D12_HEAP_TYPE_READBACK, b, D3D12_RESOURCE_STATE_COPY_DEST, "query readback");
    if (!occlusionData_ || !timestampData_ || !timestampHeap_ || !check(occlusionData_->Map(0, nullptr, reinterpret_cast<void**>(&occlusionsAt_)), "Map queries")
        || !check(timestampData_->Map(0, nullptr, reinterpret_cast<void**>(&timestampsAt_)), "Map queries")) {
        error = lastError();
        return false;
    }
    if (std::getenv("BF2_DX_GPUTIME")) {
        D3D12_QUERY_HEAP_DESC g = { D3D12_QUERY_HEAP_TYPE_TIMESTAMP, GpuTimeSlots, 0 };
        D3D12_RESOURCE_DESC gb = b;
        gb.Width = GpuTimeSlots * 8;
        gpuTime_ = check(device_->CreateQueryHeap(&g, IID_PPV_ARGS(&gpuTimeHeap_)), "CreateQueryHeap gpu time")
            && (gpuTimeData_ = committed(D3D12_HEAP_TYPE_READBACK, gb, D3D12_RESOURCE_STATE_COPY_DEST, "gpu time readback")) != nullptr
            && SUCCEEDED(queue_->GetTimestampFrequency(&gpuFrequency_));
    }
    return true;
}

// b0..b3 of each stage as root descriptors, each texture as a table of one (ViewPlaces), s0..s15 of each stage as a table; what all draws share (CommandList::share) from t16 on.
bool D3D12Device::createRoot(PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize)
{
    D3D12_ROOT_PARAMETER p[RootCount] = {};
    D3D12_DESCRIPTOR_RANGE ranges[RootCount] = {};
    for (uint32_t i = 0; i < 2 * MaxConstantSlots; ++i) {
        p[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        p[i].Descriptor.ShaderRegister = i % MaxConstantSlots;
        p[i].ShaderVisibility = i < MaxConstantSlots ? D3D12_SHADER_VISIBILITY_VERTEX : D3D12_SHADER_VISIBILITY_PIXEL;
    }
    // The buffers as views and not as bare addresses: past the end of a view there are zeros, and past an address there is nothing, which loses the card.
    for (uint32_t i = 0; i < MaxSharedBuffers + MaxSharedTextures; ++i) {
        ranges[RootSharedBuffers + i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[RootSharedBuffers + i].NumDescriptors = 1;
        ranges[RootSharedBuffers + i].BaseShaderRegister = FirstShared + i;
        p[RootSharedBuffers + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[RootSharedBuffers + i].DescriptorTable.NumDescriptorRanges = 1;
        p[RootSharedBuffers + i].DescriptorTable.pDescriptorRanges = &ranges[RootSharedBuffers + i];
        p[RootSharedBuffers + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    }
    for (uint32_t i = RootPixelViews; i < RootSharedBuffers; ++i) {
        const bool samplers = i >= RootVertexSamplers;
        ranges[i].RangeType = samplers ? D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER : D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[i].NumDescriptors = samplers ? TableSize : 1;
        ranges[i].BaseShaderRegister = samplers ? 0 : i - (i < RootVertexViews ? RootPixelViews : RootVertexViews);
        p[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[i].DescriptorTable.NumDescriptorRanges = 1;
        p[i].DescriptorTable.pDescriptorRanges = &ranges[i];
        p[i].ShaderVisibility = i < RootVertexViews || i == RootPixelSamplers ? D3D12_SHADER_VISIBILITY_PIXEL : D3D12_SHADER_VISIBILITY_VERTEX;
    }
    D3D12_ROOT_SIGNATURE_DESC d = {};
    d.NumParameters = RootCount;
    d.pParameters = p;
    d.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ComPtr<ID3DBlob> blob, log;
    if (!check(serialize(&d, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &log), "D3D12SerializeRootSignature")) return false;
    if (!check(device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)), "CreateRootSignature")) return false;
    createComputeRoot(serialize);
    return true;
}

// b0 and u0 to u7 as root descriptors, t0 to t3 as tables of one (ViewPlaces), s0 the nearest texel and s1 a mean of four.
void D3D12Device::createComputeRoot(PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize)
{
    D3D12_ROOT_PARAMETER p[1 + MaxComputeWrites + MaxComputeReads] = {};
    D3D12_DESCRIPTOR_RANGE ranges[MaxComputeReads] = {};
    p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    for (uint32_t i = 0; i < MaxComputeWrites; ++i) {
        p[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        p[1 + i].Descriptor.ShaderRegister = i;
    }
    for (uint32_t i = 0; i < MaxComputeReads; ++i) {
        ranges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[i].NumDescriptors = 1;
        ranges[i].BaseShaderRegister = i;
        D3D12_ROOT_PARAMETER& q = p[1 + MaxComputeWrites + i];
        q.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        q.DescriptorTable.NumDescriptorRanges = 1;
        q.DescriptorTable.pDescriptorRanges = &ranges[i];
    }
    D3D12_STATIC_SAMPLER_DESC samplers[2] = {};
    for (uint32_t i = 0; i < 2; ++i) {
        samplers[i].Filter = i ? D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_POINT;
        samplers[i].AddressU = samplers[i].AddressV = samplers[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[i].ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
        samplers[i].ShaderRegister = i;
    }
    D3D12_ROOT_SIGNATURE_DESC d = {};
    d.NumParameters = 1 + MaxComputeWrites + MaxComputeReads;
    d.pParameters = p;
    d.NumStaticSamplers = 2;
    d.pStaticSamplers = samplers;
    ComPtr<ID3DBlob> blob, log;
    if (!check(serialize(&d, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &log), "D3D12SerializeRootSignature (compute)")) return;
    check(device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&computeRoot_)), "CreateRootSignature (compute)");
}

D3D12Device::~D3D12Device()
{
    if (queue_ && fence_) waitIdle();
    makers_.close();
    pool_.shutdown();
    for (Frame& f : frames_) f.retained.clear();
    running_.clear();
    unexecuted_.clear();
    pending_.clear();
    nothing_.reset();
    releaseChain();
    {
        std::lock_guard<std::mutex> guard(graveyard_->lock);
        graveyard_->closed = true;
        graveyard_->items.clear();
    }
    if (event_) CloseHandle(event_);
}

ComPtr<ID3D12Resource> D3D12Device::committed(D3D12_HEAP_TYPE heap, const D3D12_RESOURCE_DESC& desc,
                                              D3D12_RESOURCE_STATES state, const char* what, const D3D12_CLEAR_VALUE* clear)
{
    D3D12_HEAP_PROPERTIES p = {};
    p.Type = heap;
    ComPtr<ID3D12Resource> out;
    if (!check(device_->CreateCommittedResource(&p, D3D12_HEAP_FLAG_NONE, &desc, state, clear, IID_PPV_ARGS(&out)), what))
        return nullptr;
    wchar_t name[96]; // shown by the debug layer and by PIX
    std::swprintf(name, 96, L"%hs %llux%u heap %d", what, static_cast<unsigned long long>(desc.Width), desc.Height,
                  static_cast<int>(heap));
    out->SetName(name);
    return out;
}

Upload D3D12Device::uploadBuffer(uint32_t size)
{
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = std::max(1u, size);
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    Upload out;
    out.resource = committed(D3D12_HEAP_TYPE_UPLOAD, d, D3D12_RESOURCE_STATE_GENERIC_READ, "upload buffer");
    if (out.resource) {
        const D3D12_RANGE none = { 0, 0 };
        check(out.resource->Map(0, &none, reinterpret_cast<void**>(&out.map)), "Map upload");
        out.gpu = out.resource->GetGPUVirtualAddress();
    }
    return out;
}

Allocation D3D12Device::allocate(uint32_t size, uint32_t alignment)
{
    std::unique_lock<std::mutex> shared(resourceLock_, std::defer_lock);
    if (parallelActive_.load(std::memory_order_relaxed)) shared.lock();
    Frame& f = frames_[frameNumber_ % FramesInFlight];
    f.uploaded += size;
    Upload* from = nullptr;
    uint32_t offset = 0;
    if (size > UploadPageSize) {
        f.large.push_back(uploadBuffer(size));
        from = &f.large.back();
    } else {
        offset = align(f.pageUsed, alignment);
        if (f.pages.empty() || offset + size > UploadPageSize) {
            if (!f.pages.empty()) ++f.page;
            offset = 0;
            if (f.page >= f.pages.size()) f.pages.push_back(uploadBuffer(UploadPageSize));
        }
        f.pageUsed = offset + size;
        from = &f.pages[f.page];
    }
    Allocation out;
    if (!from->map) return out;
    out.resource = from->resource.Get();
    out.offset = offset;
    out.cpu = from->map + offset;
    out.gpu = from->resource->GetGPUVirtualAddress() + offset;
    return out;
}

void D3D12Device::barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after,
                          UINT subresource)
{
    if (before == after) return;
    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = resource;
    b.Transition.Subresource = subresource;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    list_->ResourceBarrier(1, &b);
}

void D3D12Device::beginSegment(D3D12Query& q)
{
    const uint32_t slot = occlusionNext_++ % QueryHeapSize;
    q.slots.push_back(slot);
    q.running = true;
    list_->BeginQuery(occlusionHeap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, slot);
}

void D3D12Device::endSegment(D3D12Query& q)
{
    if (!q.running) return;
    const uint32_t slot = q.slots.back();
    list_->EndQuery(occlusionHeap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, slot);
    occlusionsEnded_.push_back(slot);
    q.running = false;
}

void D3D12Device::copyAnswers()
{
    const auto copy = [this](std::vector<uint32_t>& slots, ID3D12QueryHeap* heap, D3D12_QUERY_TYPE type, ID3D12Resource* to) {
        for (size_t i = 0, n; i < slots.size(); i += n) {           // they were taken one after the other
            for (n = 1; i + n < slots.size() && slots[i + n] == slots[i] + n;) ++n;
            list_->ResolveQueryData(heap, type, slots[i], static_cast<UINT>(n), to, slots[i] * 8ull);
        }
        slots.clear();
    };
    copy(occlusionsEnded_, occlusionHeap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, occlusionData_.Get());
    copy(timestampsEnded_, timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, timestampData_.Get());
}

void D3D12Device::open()
{
    if (open_) return;
    Frame& f = frames_[frameNumber_ % FramesInFlight];
    if (!check(list_->Reset(f.allocator.Get(), nullptr), "command list Reset")) return;
    open_ = true;
    worked_ = eventWaits_ = false;
    draws_ = 0;
    heapsChanged_ = true;
    if (gpuTime_) list_->EndQuery(gpuTimeHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, gpuTimeNext_);
    for (const auto& q : running_) beginSegment(static_cast<D3D12Query&>(*q));
}

void D3D12Device::execute()
{
    if (!open_) return;
    for (const auto& q : running_) endSegment(static_cast<D3D12Query&>(*q));
    copyAnswers();
    open_ = false;
    ++openList_;
    if (gpuTime_) {
        list_->EndQuery(gpuTimeHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, gpuTimeNext_ + 1);
        list_->ResolveQueryData(gpuTimeHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, gpuTimeNext_, 2, gpuTimeData_.Get(), gpuTimeNext_ * 8ull);
        frames_[frameNumber_ % FramesInFlight].gpuSlots.push_back(gpuTimeNext_);
        gpuTimeNext_ = (gpuTimeNext_ + 2) % GpuTimeSlots;
    }
    if (!check(list_->Close(), "command list Close")) return;
    ID3D12CommandList* lists[] = { list_.Get() };
    queue_->ExecuteCommandLists(1, lists);
    signal();
    parts_[0] = parts_[1];
    parts_[1] = signalled_;
    for (const auto& q : unexecuted_) static_cast<D3D12Query&>(*q).fence = signalled_;
    unexecuted_.clear();
}

// Marks the end of the work given to the queue so far, the present of the swap chain included.
void D3D12Device::signal()
{
    check(queue_->Signal(fence_.Get(), ++signalled_), "Signal");
    frames_[frameNumber_ % FramesInFlight].fence = signalled_;
    std::lock_guard<std::mutex> guard(graveyard_->lock);
    graveyard_->next = signalled_ + 1;
}

void D3D12Device::wait(uint64_t value)
{
    if (!value || fence_->GetCompletedValue() >= value) return;
    if (SUCCEEDED(fence_->SetEventOnCompletion(value, event_))) WaitForSingleObject(event_, 10000);
}

void D3D12Device::waitIdle()
{
    execute();
    signal();
    wait(signalled_);
}

// The GPU is done with everything the frame used.
void D3D12Device::reclaim(Frame& f)
{
    check(f.allocator->Reset(), "allocator Reset");
    // Loading a level fills hundreds of pages in one frame. A quarter of those that a frame leaves unused goes each time.
    const size_t used = f.pages.empty() ? 0 : f.page + 1;
    if (f.pages.size() > used + 4) f.pages.resize(f.pages.size() - (f.pages.size() - used) / 4);
    f.page = 0;
    f.pageUsed = 0;
    f.large.clear();
    f.uploaded = 0;
    f.retained.clear();
    f.retiredHeaps.clear();
    if (gpuTime_ && !f.gpuSlots.empty()) {
        const uint64_t* t = nullptr;
        D3D12_RANGE all = { 0, GpuTimeSlots * 8ull };
        if (SUCCEEDED(gpuTimeData_->Map(0, &all, reinterpret_cast<void**>(const_cast<uint64_t**>(&t))))) {
            for (uint32_t slot : f.gpuSlots) {
                const uint64_t a = t[slot], e = t[slot + 1];
                if (e < a) continue;
                const double ms = 1000.0 * double(e - a) / double(gpuFrequency_);
                gpuBusy_ += ms;
                gpuLongest_ = std::max(gpuLongest_, ms);
                if (gpuPrevEnd_ && a > gpuPrevEnd_) gpuGap_ += 1000.0 * double(a - gpuPrevEnd_) / double(gpuFrequency_);
                gpuPrevEnd_ = e;
                ++gpuLists_;
            }
            D3D12_RANGE none = { 0, 0 };
            gpuTimeData_->Unmap(0, &none);
            if (++gpuReports_ % 120 == 0) {
                std::fprintf(stderr, "[TEMP gputime] per frame over 120: %.3f ms GPU busy in command lists, longest list %.3f ms, idle between lists %.3f ms, %.1f lists\n",
                             gpuBusy_ / 120.0, gpuLongest_, gpuGap_ / 120.0, double(gpuLists_) / 120.0);
                std::fflush(stderr);
                gpuBusy_ = gpuLongest_ = gpuGap_ = 0; gpuLists_ = 0;
            }
        }
        f.gpuSlots.clear();
    }
    const size_t frameIndex = static_cast<size_t>(&f - frames_);
    for (Recorder& r : recorders_)
        if (r.allocator[frameIndex]) check(r.allocator[frameIndex]->Reset(), "recorder allocator Reset");
    graveyard_->collect(fence_->GetCompletedValue());
}

BufferRef D3D12Device::createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial)
{
    auto out = std::make_shared<D3D12Buffer>();
    out->graveyard = graveyard_;
    out->size = size;
    out->kind = kind;
    out->dynamic = dynamic;
    if (dynamic) {
        out->current = uploadBuffer(size);
        if (!out->current.map) return nullptr;
        if (initial) std::memcpy(out->current.map, initial, size);
        return out;
    }
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = std::max(1u, size);
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    static const bool ownHeaps = std::getenv("BF2_DX_OWNHEAPS") != nullptr;
    const uint32_t pages = (out->size + BufferHeaps::kPage - 1) / BufferHeaps::kPage;
    if (!ownHeaps && pages && pages <= BufferHeaps::kLargest) {
        std::lock_guard<std::mutex> guard(graveyard_->lock);
        if (graveyard_->heaps.take(device_.Get(), pages, out->place) &&
            !check(device_->CreatePlacedResource(out->place.heap.Get(), static_cast<UINT64>(out->place.first) * BufferHeaps::kPage, &d, D3D12_RESOURCE_STATE_COMMON,
                                                 nullptr, IID_PPV_ARGS(&out->resource)), "placed buffer")) {
            graveyard_->heaps.give(out->place);
            out->place = BufferHeaps::Place();
        }
    }
    if (!out->resource) out->resource = committed(D3D12_HEAP_TYPE_DEFAULT, d, D3D12_RESOURCE_STATE_COMMON, "buffer");
    if (!out->resource) return nullptr;
    out->gpu = out->resource->GetGPUVirtualAddress();
    if (initial && size) {
        const uint8_t* bytes = static_cast<const uint8_t*>(initial);
        std::lock_guard<std::mutex> lock(pendingLock_);
        pending_.emplace_back(out, std::vector<uint8_t>(bytes, bytes + size));
    }
    return out;
}

// A buffer of vertices that programs write: zeros at first.
BufferRef D3D12Device::createStorage(uint32_t size)
{
    if (!computes() || !size) return nullptr;
    auto out = std::make_shared<D3D12Buffer>();
    out->graveyard = graveyard_;
    out->size = size;
    out->storage = true;
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = size;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    out->resource = committed(D3D12_HEAP_TYPE_DEFAULT, d, D3D12_RESOURCE_STATE_COMMON, "storage");
    if (!out->resource) return nullptr;
    out->gpu = out->resource->GetGPUVirtualAddress();
    {
        std::lock_guard<std::mutex> guard(graveyard_->lock);
        out->view = graveyard_->views.take();
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC v = {};
    v.Format = DXGI_FORMAT_R32_TYPELESS;
    v.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    v.Buffer.NumElements = size / 4;
    v.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    if (out->view) device_->CreateShaderResourceView(out->resource.Get(), &v, graveyard_->views.at(out->view));
    return out;
}

ComputeRef D3D12Device::createCompute(const void* bytecode, size_t size)
{
    if (!computes() || !bytecode || !size) return nullptr;
    auto out = std::make_shared<D3D12Compute>();
    D3D12_COMPUTE_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = computeRoot_.Get();
    d.CS = { bytecode, size };
    if (!check(device_->CreateComputePipelineState(&d, IID_PPV_ARGS(&out->state)), "CreateComputePipelineState")) return nullptr;
    out->graveyard = graveyard_;
    return out;
}

TextureRef D3D12Device::createTexture(const TextureDesc& desc)
{
    const FormatInfo f = formatInfo(desc.format);
    if (f.resource == DXGI_FORMAT_UNKNOWN) {
        check(E_INVALIDARG, "texture format");
        return nullptr;
    }
    auto out = std::make_shared<D3D12Texture>();
    out->graveyard = graveyard_;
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
    const bool volume = desc.depth > 1;
    const uint32_t faces = desc.cube ? 6 : 1;
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = volume ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = desc.width;
    d.Height = desc.height;
    d.DepthOrArraySize = static_cast<UINT16>(volume ? desc.depth : faces);
    d.MipLevels = static_cast<UINT16>(desc.levels);
    // [CHOSEN, not recovered] The drivers of Direct3D 9 put the samples of 8 bits together in the light that they stand for: half white and half black is
    // 188 of 255, not 127 (measured on an RTX 4070 Ti; every share of 2, 4 and 8 samples comes out the same). A resolve does so when it is told the sRGB
    // format, and that may be told only of two images that have no format of their own. So the samples are put together in `light`, which is then copied.
    const bool light = desc.light && samples > 1 && desc.format == Format::BGRA8;
    d.Format = light ? DXGI_FORMAT_B8G8R8A8_TYPELESS : f.resource;
    d.SampleDesc.Count = samples;
    if (desc.usage & UsageRenderTarget) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (desc.usage & UsageDepthStencil) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    // [CHOSEN, not recovered] The value a card clears to without touching the memory: the renderer clears the depth to 1 and the colour to 0
    // (BF2Render.cpp). Another colour still works, more slowly.
    D3D12_CLEAR_VALUE clear = {};
    if (desc.usage & UsageDepthStencil) {
        clear.Format = f.depth;
        clear.DepthStencil.Depth = depthClearFor(1.0f, desc.format);
    } else {
        clear.Format = f.view;
        clear.Color[3] = desc.opaque ? 1.0f : 0.0f;
    }
    // [CHOSEN, not recovered] No shader reads a multisampled target, so it stays one: every write to a static buffer ends the pass, and with a
    // change to a readable state the card expanded the whole compressed picture each time (3440x1440 with 8 samples: 316 MB with its depth).
    if (samples > 1) {
        out->rest = desc.usage & UsageDepthStencil ? D3D12_RESOURCE_STATE_DEPTH_WRITE : D3D12_RESOURCE_STATE_RENDER_TARGET;
        if (desc.usage & UsageDepthStencil) d.Flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
    }
    out->resource = committed(D3D12_HEAP_TYPE_DEFAULT, d, out->rest, "texture",
                              desc.usage & (UsageRenderTarget | UsageDepthStencil) ? &clear : nullptr);
    if (!out->resource) return nullptr;
    if (light) {
        D3D12_RESOURCE_DESC one = d;
        one.SampleDesc.Count = 1;
        one.Alignment = 0;
        one.Flags = D3D12_RESOURCE_FLAG_NONE;
        out->light = committed(D3D12_HEAP_TYPE_DEFAULT, one, D3D12_RESOURCE_STATE_RESOLVE_DEST, "samples put together");
        if (!out->light) return nullptr;
    }

    if (samples == 1) {                 // no shader reads the others
        std::lock_guard<std::mutex> guard(graveyard_->lock);
        out->place = graveyard_->views.take();
        static bool full = false;
        if (!out->place && !full) { full = true; std::fprintf(stderr, "bf2rhi: D3D12: %u textures at once, the next ones stay black\n", ViewHeapSize); }
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC v = {};
    v.Format = f.view;
    // [CHOSEN, not recovered] A target without an alpha is kept with one, so that it can be copied from the screen. Whatever such a copy brings along, a shader
    // reads 1 there, as in Direct3D 9.
    v.Shader4ComponentMapping = desc.opaque ? D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 1, 2, D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1)
                                            : D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    if (volume) {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
        v.Texture3D.MipLevels = desc.levels;
    } else if (desc.cube) {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        v.TextureCube.MipLevels = desc.levels;
    } else {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        v.Texture2D.MipLevels = desc.levels;
    }
    if (out->place) device_->CreateShaderResourceView(out->resource.Get(), &v, graveyard_->views.at(out->place));

    for (uint32_t face = 0; face < faces; ++face) {
        for (uint32_t level = 0; level < desc.levels; ++level) {
            if (desc.usage & UsageRenderTarget) {
                D3D12_RENDER_TARGET_VIEW_DESC r = {};
                r.Format = f.view;
                if (desc.cube) {
                    r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
                    r.Texture2DArray.MipSlice = level;
                    r.Texture2DArray.FirstArraySlice = face;
                    r.Texture2DArray.ArraySize = 1;
                } else if (samples > 1) {
                    r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS;
                } else {
                    r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
                    r.Texture2D.MipSlice = level;
                }
                out->targetViews = targetViews_;
                out->targets.push_back(targetViews_->take());
                device_->CreateRenderTargetView(out->resource.Get(), &r, out->targets.back());
            }
            if (desc.usage & UsageDepthStencil) {
                D3D12_DEPTH_STENCIL_VIEW_DESC s = {};
                s.Format = f.depth;
                if (desc.cube) {
                    s.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
                    s.Texture2DArray.MipSlice = level;
                    s.Texture2DArray.FirstArraySlice = face;
                    s.Texture2DArray.ArraySize = 1;
                } else if (samples > 1) {
                    s.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMS;
                } else {
                    s.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
                    s.Texture2D.MipSlice = level;
                }
                out->depthViews = depthViews_;
                out->depths.push_back(depthViews_->take());
                device_->CreateDepthStencilView(out->resource.Get(), &s, out->depths.back());
                if (!desc.cube && samples <= 1 && (desc.usage & UsageSampled)) {
                    s.Flags = static_cast<D3D12_DSV_FLAGS>(D3D12_DSV_FLAG_READ_ONLY_DEPTH |
                                                           (f.depth == DXGI_FORMAT_D24_UNORM_S8_UINT || f.depth == DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? D3D12_DSV_FLAG_READ_ONLY_STENCIL : 0));
                    out->depthsReadOnly.push_back(depthViews_->take());
                    device_->CreateDepthStencilView(out->resource.Get(), &s, out->depthsReadOnly.back());
                }
            }
        }
    }
    return out;
}

ShaderRef D3D12Device::createShader(Stage stage, const void* bytecode, size_t size)
{
    if (!bytecode || !size) return nullptr;
    auto out = std::make_shared<D3D12Shader>();
    out->stage = stage;
    const uint8_t* bytes = static_cast<const uint8_t*>(bytecode);
    out->code.assign(bytes, bytes + size);
    contentOf(bytes, size, out->content);
    out->bindings = reflectBindings(bytecode, size);
    return out;
}

PipelineRef D3D12Device::createPipeline(const PipelineDesc& desc)
{
    const std::shared_ptr<D3D12Pipeline> out = pipelineOf(desc);
    return out && makePipeline(*out, desc) ? out : nullptr;
}

PipelineRef D3D12Device::createPipelineSoon(const PipelineDesc& desc)
{
    static const bool now = std::getenv("BF2_DX_PIPELINESNOW") != nullptr;      // as before, to compare
    if (now) return createPipeline(desc);
    const std::shared_ptr<D3D12Pipeline> out = pipelineOf(desc);
    if (!out) return nullptr;
    struct Kept { PipelineDesc desc; std::vector<std::string> names; };         // the names belong to whoever asks
    const auto kept = std::make_shared<Kept>();
    kept->desc = desc;
    for (const VertexElement& e : desc.elements) kept->names.push_back(e.semantic);
    for (size_t i = 0; i < kept->names.size(); ++i) kept->desc.elements[i].semantic = kept->names[i].c_str();
    makers_.add(out, [this, out, kept] {
        static const bool timed = std::getenv("BF2_DX_LINKLOG") != nullptr;
        static std::atomic<int> told{ 0 };
        const auto start = std::chrono::steady_clock::now();
        const bool made = makePipeline(*out, kept->desc);
        if (timed) std::fprintf(stderr, "bf2dx12: pipeline made in %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        if (made) return;
        out->refused.store(true, std::memory_order_relaxed);
        if (told.fetch_add(1) < 8) std::fprintf(stderr, "bf2dx12: the card refuses a pipeline, its draws are left out: %s\n", lastError().c_str());
    });
    return out;
}

// What a list has to know of a pipeline, without the state that the card's driver makes of it.
std::shared_ptr<D3D12Pipeline> D3D12Device::pipelineOf(const PipelineDesc& desc)
{
    auto vertex = std::static_pointer_cast<D3D12Shader>(desc.vertex);
    auto pixel = std::static_pointer_cast<D3D12Shader>(desc.pixel);
    if (!vertex) return nullptr;
    auto out = std::make_shared<D3D12Pipeline>();
    out->graveyard = graveyard_;
    out->vertexBindings = vertex->bindings;
    if (pixel) out->pixelBindings = pixel->bindings;
    std::memcpy(out->colorFormats, desc.colorFormats, sizeof out->colorFormats);
    out->depthFormat = desc.depthFormat;
    out->samples = std::max(1u, desc.samples);
    out->scissor = desc.raster.scissor;
    out->shift = depthShiftOf(desc.raster.depthBias, desc.depthFormat);
    out->topology = desc.topology == Topology::PointList ? D3D_PRIMITIVE_TOPOLOGY_POINTLIST
                  : desc.topology == Topology::LineList ? D3D_PRIMITIVE_TOPOLOGY_LINELIST
                  : desc.topology == Topology::LineStrip ? D3D_PRIMITIVE_TOPOLOGY_LINESTRIP
                  : desc.topology == Topology::TriangleStrip ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    return out;
}

// The driver's part: 5 to 150 ms.
bool D3D12Device::makePipeline(D3D12Pipeline& out, const PipelineDesc& desc)
{
    auto vertex = std::static_pointer_cast<D3D12Shader>(desc.vertex);
    auto pixel = std::static_pointer_cast<D3D12Shader>(desc.pixel);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {};
    p.pRootSignature = root_.Get();
    p.VS = { vertex->code.data(), vertex->code.size() };
    if (pixel) p.PS = { pixel->code.data(), pixel->code.size() };

    std::vector<D3D12_INPUT_ELEMENT_DESC> elements;
    for (const VertexElement& e : desc.elements)
        elements.push_back({ e.semantic, e.semanticIndex, vertexFormat(e.format), e.stream, e.offset,
                             e.instanceStep ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
                             e.instanceStep });
    p.InputLayout = { elements.data(), static_cast<UINT>(elements.size()) };

    p.RasterizerState.FillMode = desc.raster.fill == Fill::Solid ? D3D12_FILL_MODE_SOLID : D3D12_FILL_MODE_WIREFRAME;
    p.RasterizerState.CullMode = desc.raster.cull == Cull::None ? D3D12_CULL_MODE_NONE
                               : desc.raster.cull == Cull::Front ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_BACK;
    p.RasterizerState.DepthClipEnable = TRUE;
    p.RasterizerState.DepthBias = depthBiasSteps(rasterBiasOf(desc.raster.depthBias, desc.depthFormat), desc.depthFormat == Format::D16, formatIsFloatDepth(desc.depthFormat));
    p.RasterizerState.SlopeScaledDepthBias = desc.raster.slopeBias * depthBiasSign(desc.depthFormat);

    auto compare = [](Compare c) { return static_cast<D3D12_COMPARISON_FUNC>(static_cast<int>(c) + 1); };
    auto stencil = [](StencilOp op) { return static_cast<D3D12_STENCIL_OP>(static_cast<int>(op) + 1); };
    D3D12_DEPTH_STENCIL_DESC& d = p.DepthStencilState;
    d.DepthEnable = desc.depth.test;
    d.DepthWriteMask = desc.depth.write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = compare(depthCompareFor(desc.depth.compare, desc.depthFormat));
    d.StencilEnable = desc.depth.stencil;
    d.StencilReadMask = desc.depth.readMask;
    d.StencilWriteMask = desc.depth.writeMask;
    d.FrontFace = { stencil(desc.depth.front.fail), stencil(desc.depth.front.depthFail),
                    stencil(desc.depth.front.pass), compare(desc.depth.front.compare) };
    d.BackFace = { stencil(desc.depth.back.fail), stencil(desc.depth.back.depthFail), stencil(desc.depth.back.pass),
                   compare(desc.depth.back.compare) };

    static const D3D12_BLEND kBlend[] = {
        D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_SRC_ALPHA,
        D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_DEST_ALPHA, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_DEST_COLOR,
        D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_SRC_ALPHA_SAT, D3D12_BLEND_BLEND_FACTOR,
        D3D12_BLEND_INV_BLEND_FACTOR };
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
    p.BlendState.IndependentBlendEnable = TRUE;
    for (uint32_t i = 0; i < 8; ++i) {
        D3D12_RENDER_TARGET_BLEND_DESC& t = p.BlendState.RenderTarget[i];
        t.BlendEnable = desc.blend.enable;
        t.SrcBlend = kBlend[static_cast<int>(desc.blend.src)];
        t.DestBlend = kBlend[static_cast<int>(desc.blend.dst)];
        t.SrcBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.srcAlpha))];
        t.DestBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.dstAlpha))];
        t.BlendOp = static_cast<D3D12_BLEND_OP>(static_cast<int>(desc.blend.op) + 1);
        t.BlendOpAlpha = static_cast<D3D12_BLEND_OP>(static_cast<int>(desc.blend.opAlpha) + 1);
        t.LogicOp = D3D12_LOGIC_OP_NOOP;
        t.RenderTargetWriteMask = desc.blend.writeMask[i < MaxTargets ? i : 0];
    }
    p.SampleMask = desc.sampleMask;
    p.SampleDesc.Count = std::max(1u, desc.samples);
    p.BlendState.AlphaToCoverageEnable = desc.blend.alphaToCoverage;
    p.RasterizerState.MultisampleEnable = TRUE;
    p.RasterizerState.ForcedSampleCount = desc.raster.pixelCentre ? 1 : 0;

    p.PrimitiveTopologyType = desc.topology == Topology::PointList ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT
                            : desc.topology == Topology::LineList || desc.topology == Topology::LineStrip ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE
                            : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    // D3D11 cuts strips at the highest index by itself
    if (desc.topology == Topology::TriangleStrip || desc.topology == Topology::LineStrip)
        p.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF;

    for (uint32_t i = 0; i < MaxTargets; ++i) {
        if (desc.colorFormats[i] == Format::Unknown) continue;
        p.RTVFormats[i] = formatInfo(desc.colorFormats[i]).view;
        p.NumRenderTargets = i + 1;
    }
    if (desc.depthFormat != Format::Unknown) p.DSVFormat = formatInfo(desc.depthFormat).depth;
    if (desc.depthFormat == Format::Unknown) {
        d.DepthEnable = FALSE;
        d.StencilEnable = FALSE;
    }
    return check(device_->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&out.state)), "CreateGraphicsPipelineState");
}

SamplerRef D3D12Device::createSampler(const SamplerState& s)
{
    D3D12_SAMPLER_DESC d = {};
    const bool anisotropic = s.min == Filter::Anisotropic || s.mag == Filter::Anisotropic;
    if (anisotropic) d.Filter = D3D12_FILTER_ANISOTROPIC;
    else d.Filter = static_cast<D3D12_FILTER>((s.min == Filter::Linear ? 0x10 : 0) |
                                              (s.mag == Filter::Linear ? 0x04 : 0) |
                                              (s.mip == Filter::Linear ? 0x01 : 0));
    auto address = [](Address a) { return static_cast<D3D12_TEXTURE_ADDRESS_MODE>(static_cast<int>(a) + 1); };
    d.AddressU = address(s.u);
    d.AddressV = address(s.v);
    d.AddressW = address(s.w);
    d.MipLODBias = s.lodBias;
    d.MaxAnisotropy = std::max<uint32_t>(1, std::min<uint32_t>(16, s.anisotropy));
    if (s.compare) d.Filter = static_cast<D3D12_FILTER>(d.Filter | 0x80); // D3D12_FILTER_COMPARISON_*
    d.ComparisonFunc = s.compare ? D3D12_COMPARISON_FUNC_LESS_EQUAL : D3D12_COMPARISON_FUNC_NEVER;
    std::memcpy(d.BorderColor, s.border, sizeof d.BorderColor);
    d.MinLOD = s.minLod;
    d.MaxLOD = s.noMips ? s.minLod : D3D12_FLOAT32_MAX;
    auto out = std::make_shared<D3D12Sampler>();
    out->pool = samplers_;
    out->handle = samplers_->take();
    if (!out->handle.ptr) return nullptr;
    device_->CreateSampler(&d, out->handle);
    return out;
}

bool D3D12Device::newSamplerHeap()
{
    if (samplerHeap_) frames_[frameNumber_ % FramesInFlight].retiredHeaps.push_back(samplerHeap_);
    const D3D12_DESCRIPTOR_HEAP_DESC d = { D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, SamplerHeapSize,
                                           D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
    samplerHeap_.Reset();
    samplerUsed_ = 0;
    samplerTables_.clear();
    ++samplersMade_;
    heapsChanged_ = true;
    return check(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&samplerHeap_)), "sampler heap");
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::samplerTable(Sampler* const* samplers)
{
    uint64_t ids[TableSize];
    Placed& placed = placedAs(samplersPlaced_, samplers, TableSize, ids);
    if (placed.made == samplersMade_ && !std::memcmp(placed.ids, ids, sizeof ids)) return placed.at;
    std::array<uint64_t, MaxTextures> key = {};
    static_assert(TableSize == MaxTextures, "the sampler table key holds one id per slot");
    std::copy(ids, ids + TableSize, key.begin());
    auto found = samplerTables_.find(key);
    uint32_t at;
    if (found != samplerTables_.end()) {
        at = found->second;
    } else {
        at = samplerUsed_;
        D3D12_CPU_DESCRIPTOR_HANDLE to = samplerHeap_->GetCPUDescriptorHandleForHeapStart();
        to.ptr += static_cast<SIZE_T>(at) * samplerStep_;
        for (uint32_t i = 0; i < TableSize; ++i, to.ptr += samplerStep_) {
            D3D12Sampler* s = static_cast<D3D12Sampler*>(samplers[i]);
            device_->CopyDescriptorsSimple(1, to, s ? s->handle : nullSampler_, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        }
        samplerUsed_ += TableSize;
        samplerTables_.emplace(std::move(key), at);
    }
    D3D12_GPU_DESCRIPTOR_HANDLE out = samplerHeap_->GetGPUDescriptorHandleForHeapStart();
    out.ptr += static_cast<UINT64>(at) * samplerStep_;
    std::memcpy(placed.ids, ids, sizeof ids);
    placed.made = samplersMade_;
    placed.at = out;
    return out;
}

// ---- parallel recording support ----

void D3D12Device::Pool::start(uint32_t workers)
{
    for (uint32_t i = 0; i < workers; ++i)
        threads.emplace_back([this] {
            uint64_t seen = 0;
            for (;;) {
                {
                    std::unique_lock<std::mutex> l(lock);
                    wake.wait(l, [&] { return stop || generation != seen; });
                    if (stop) return;
                    seen = generation;
                }
                size_t i;
                while (claim(i)) {
                    job(i);
                    std::lock_guard<std::mutex> l(lock);
                    if (++finished == count) done.notify_all();
                }
            }
        });
}

bool D3D12Device::Pool::claim(size_t& index)
{
    std::lock_guard<std::mutex> l(lock);
    if (next >= count) return false;
    index = next++;
    return true;
}

// Runs fn(0..tasks-1) on the pool threads and on the caller; returns when every task is done.
void D3D12Device::Pool::run(size_t tasks, const std::function<void(size_t)>& fn)
{
    {
        std::lock_guard<std::mutex> l(lock);
        job = fn;
        count = tasks;
        finished = 0;
        next = 0;
        ++generation;
    }
    wake.notify_all();
    size_t i;
    while (claim(i)) {
        fn(i);
        std::lock_guard<std::mutex> l(lock);
        if (++finished == count) done.notify_all();
    }
    std::unique_lock<std::mutex> l(lock);
    done.wait(l, [&] { return finished == count; });
}

void D3D12Device::Pool::shutdown()
{
    {
        std::lock_guard<std::mutex> l(lock);
        stop = true;
    }
    wake.notify_all();
    for (std::thread& t : threads) t.join();
    threads.clear();
}

ID3D12DescriptorHeap* D3D12Device::samplerHeapShared()
{
    std::lock_guard<std::mutex> shared(resourceLock_);
    return samplerHeap_.Get();
}

// The same table as samplerTable(), taken while other lists record: the slice is reserved under the lock, and the heap it
// lives in is returned (a full heap is left for a new one; a list that holds the old heap rebinds).
D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::samplerTableShared(Sampler* const* samplers, ID3D12DescriptorHeap*& heap)
{
    std::lock_guard<std::mutex> shared(resourceLock_);
    if (!samplerHeap_ || samplerUsed_ + TableSize > SamplerHeapSize) newSamplerHeap();
    heap = samplerHeap_.Get();
    if (!heap) return {};
    return samplerTable(samplers);
}

// The dynamic buffer branch of updateBuffer: renames the buffer on a discard, then copies the data. True when the buffer
// got a new address. Used by the serial replay and by the pre-pass of a parallel batch (same code, so the same result).
bool D3D12Device::updateDynamic(D3D12Buffer& b, uint32_t offset, const void* data, uint32_t size, bool discard)
{
    bool renamed = false;
    if (discard) {
        const uint64_t done = fence_->GetCompletedValue();
        Upload next;
        for (size_t i = 0; i < b.retired.size(); ++i) {
            if (b.retired[i].fence > done) continue;
            next = b.retired[i];
            b.retired.erase(b.retired.begin() + i);
            break;
        }
        if (!next.map) {
            next = uploadBuffer(b.size);
            // fresh upload memory counts like an allocation, so submit() waits and recycles in time
            frames_[frameNumber_ % FramesInFlight].uploaded += b.size;
        }
        if (!next.map) return false;
        // [CHOSEN, not recovered] keep a few spare buffers; finished surplus ones are released
        for (size_t i = 0; i < b.retired.size() && b.retired.size() > 4;)
            if (b.retired[i].fence <= done) b.retired.erase(b.retired.begin() + i); else ++i;
        b.current.fence = signalled_ + 1; // the open list may still read it
        b.retired.push_back(b.current);
        b.current = next;
        renamed = true;
    }
    std::memcpy(b.current.map + offset, data, size);
    return renamed;
}

bool D3D12Device::ensureRecorders(size_t count)
{
    while (recorders_.size() < count) {
        Recorder r;
        for (auto& a : r.allocator)
            if (!check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "recorder allocator"))
                return false;
        if (!check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, r.allocator[0].Get(), nullptr,
                                              IID_PPV_ARGS(&r.list)), "recorder list"))
            return false;
        r.list->Close();
        recorders_.push_back(std::move(r));
    }
    return true;
}

// What the serial pre-pass of a batch found out for one list, in command order, so that a worker can record the list
// without touching state that other lists change: dynamic buffer addresses (bind, rename) and upload memory (static
// buffer updates, texture updates). The worker repeats the same tests in the same order and takes the next entry.
struct ListPlan {
    enum : uint64_t { kNone = ~0ull };   // an enum, so that no definition outside the class is needed
    std::vector<uint64_t> addresses;
    std::vector<Allocation> staged;
};

struct TextureStage { uint32_t width, height, columns, rows, depthSlices, pitch, bytes; };

TextureStage stageOf(const D3D12Texture& t, const Region& r)
{
    const FormatInfo f = formatInfo(t.format);
    TextureStage s;
    s.width = f.block ? align(r.width, 4) : r.width;
    s.height = f.block ? align(r.height, 4) : r.height;
    s.columns = f.block ? s.width / 4 : s.width;
    s.rows = f.block ? s.height / 4 : s.height;
    s.depthSlices = std::max(1u, r.depth);
    s.pitch = align(s.columns * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    s.bytes = s.pitch * s.rows * s.depthSlices;
    return s;
}

// True if a list uses queries (those lists are recorded one at a time, in order).
struct QueryScan final : CommandSink {
    bool found = false;
    uint32_t draws = 0;   // draw calls of the list (BF2_DX12_PARALLEL_MIN)
    void beginPass(const PassTargets&) override {}
    void endPass() override {}
    void viewport(const Viewport&) override {}
    void scissor(const Rect&) override {}
    void clear(uint32_t, const float[4], float, uint8_t) override {}
    void pipeline(Pipeline*) override {}
    void stencilReference(uint8_t) override {}
    void blendFactor(const float[4]) override {}
    void vertexBuffer(uint32_t, Buffer*, uint32_t, uint32_t) override {}
    void indexBuffer(Buffer*, bool, uint32_t) override {}
    void constants(Stage, uint32_t, const void*, uint32_t) override {}
    void texture(Stage, uint32_t, Texture*) override {}
    void sampler(Stage, uint32_t, Sampler*) override {}
    void draw(uint32_t, uint32_t) override { ++draws; }
    void drawIndexed(uint32_t, uint32_t, int32_t, uint32_t) override { ++draws; }
    void updateBuffer(Buffer*, uint32_t, const void*, uint32_t, bool) override {}
    void updateTexture(Texture*, const Region&, const void*, uint32_t, uint32_t) override {}
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override {}
    void beginQuery(Query*) override { found = true; }
    void endQuery(Query*) override { found = true; }
    void dispatch(Compute*, Buffer* const*, Texture* const*, const void*, uint32_t, const uint32_t*) override { found = true; }      // Replayer::dispatch is for one list at a time
    void share(Buffer* const*, Texture* const*) override { found = true; }                                                        // and so are these two
    void copyStorage(Texture*, const Region&, Buffer*, uint32_t, uint32_t) override { found = true; }
};

// The serial pre-pass: runs the commands that change shared state (buffer renames, upload memory) in list order and
// records what the workers need. It records nothing into a command list.
struct PreSink final : CommandSink {
    D3D12Device& device;
    ListPlan& plan;
    PreSink(D3D12Device& d, ListPlan& p) : device(d), plan(p) {}
    static uint64_t addressOf(D3D12Buffer* b) { return b->current.resource ? b->current.resource->GetGPUVirtualAddress() : 0; }
    void beginPass(const PassTargets&) override {}
    void endPass() override {}
    void viewport(const Viewport&) override {}
    void scissor(const Rect&) override {}
    void clear(uint32_t, const float[4], float, uint8_t) override {}
    void pipeline(Pipeline*) override {}
    void stencilReference(uint8_t) override {}
    void blendFactor(const float[4]) override {}
    void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t, uint32_t) override
    {
        if (stream > MaxStreams) return;
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (b && b->dynamic) plan.addresses.push_back(addressOf(b));
    }
    void indexBuffer(Buffer* buffer, bool, uint32_t) override
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (b && b->dynamic) plan.addresses.push_back(addressOf(b));
    }
    void constants(Stage, uint32_t, const void*, uint32_t) override {}
    void texture(Stage, uint32_t, Texture*) override {}
    void sampler(Stage, uint32_t, Sampler*) override {}
    void draw(uint32_t, uint32_t) override {}
    void drawIndexed(uint32_t, uint32_t, int32_t, uint32_t) override {}
    void updateBuffer(Buffer* buffer, uint32_t offset, const void* data, uint32_t size, bool discard) override
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b || !size || offset + size > b->size) return;
        if (b->dynamic) {
            const bool renamed = device.updateDynamic(*b, offset, data, size, discard);
            plan.addresses.push_back(renamed ? addressOf(b) : ListPlan::kNone);
            return;
        }
        const Allocation a = device.allocate(size, 16);
        if (a.cpu) std::memcpy(a.cpu, data, size);
        plan.staged.push_back(a);
    }
    void updateTexture(Texture* texture, const Region& r, const void* data, uint32_t rowPitch, uint32_t slicePitch) override
    {
        D3D12Texture* t = static_cast<D3D12Texture*>(texture);
        if (!t) return;
        const FormatInfo f = formatInfo(t->format);
        const TextureStage st = stageOf(*t, r);
        const Allocation a = device.allocate(st.bytes, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (a.cpu)
            for (uint32_t z = 0; z < st.depthSlices; ++z)
                for (uint32_t y = 0; y < st.rows; ++y)
                    std::memcpy(a.cpu + static_cast<size_t>(z * st.rows + y) * st.pitch,
                                static_cast<const uint8_t*>(data) + static_cast<size_t>(z) * slicePitch +
                                    static_cast<size_t>(y) * rowPitch, st.columns * f.bytes);
        plan.staged.push_back(a);
    }
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override {}
    void beginQuery(Query*) override {}
    void endQuery(Query*) override {}
};

// Records the commands of one bf2rhi list. State is applied just before a draw.
// [TEMP] BF2_DX_SKIPDRAWS=1 (FPS test only, no picture): the replay does all its work but the draw calls themselves. RETIRE-WHEN the GPU-versus-CPU question is answered.
static bool skipDraws() { static const bool on = std::getenv("BF2_DX_SKIPDRAWS") != nullptr; return on; }

struct Replayer final : CommandSink {
    D3D12Device& device;
    ID3D12GraphicsCommandList* c;

    PassTargets pass = {};
    D3D12_CPU_DESCRIPTOR_HANDLE targets[MaxTargets] = {}, depth = {};
    bool inPass = false;
    bool depthReadOnlyNow = false;   // the open pass uses the read-only depth view

    const D3D12Pipeline* bound = nullptr;
    struct { Buffer* buffer; uint32_t offset, stride; } streams[MaxStreams + 1] = {};
    Buffer* indices = nullptr;
    bool wide = false;
    uint32_t indexOffset = 0;
    struct { const uint8_t* data; uint32_t size, placed; } constant[2][MaxConstantSlots] = {};
    Texture* textures[2][TableSize] = {};
    Sampler* samplers[2][TableSize] = {};
    D3D12_VIEWPORT view = {};
    D3D12_RECT scissorRect = {};
    UINT stencil = 0;
    float factor[4] = { 1, 1, 1, 1 };
    bool pipelineDirty = true, buffersDirty = true, viewDirty = false, scissorDirty = true, factorDirty = true,
         stencilDirty = true;
    // What the command list has: at first nobody knows, lists before this one may have left theirs.
    D3D12_VERTEX_BUFFER_VIEW streamsSet[MaxStreams + 1] = {};
    D3D12_INDEX_BUFFER_VIEW indicesSet = {};
    bool streamsKnown = false;
    D3D12_PRIMITIVE_TOPOLOGY topologySet = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
    D3D12_RECT scissorSet = { -1, -1, -1, -1 };
    // False when the card has refused it: its draws are left out.
    bool setPipeline()
    {
        if (bound->underWay.load(std::memory_order_acquire)) device.makers_.wait(*bound);
        if (!bound->state) return false;
        c->SetPipelineState(bound->state.Get());
        if (bound->topology != topologySet) c->IASetPrimitiveTopology(topologySet = bound->topology);
        return true;
    }
    void setScissor()                           // D3D12 always scissors
    {
        const D3D12_RECT all = { 0, 0, 16384, 16384 }, wanted = bound->scissor ? scissorRect : all;
        if (!std::memcmp(&wanted, &scissorSet, sizeof wanted)) return;
        scissorSet = wanted;
        c->RSSetScissorRects(1, &wanted);
    }
    void setBuffers()
    {
        uint32_t first = MaxStreams + 1, last = 0;
        for (uint32_t i = 0; i <= MaxStreams; ++i) {
            Buffer* b = streams[i].buffer;
            D3D12_VERTEX_BUFFER_VIEW v = {};
            if (b && streams[i].offset < b->size) v = { address(b) + streams[i].offset, b->size - streams[i].offset, streams[i].stride };
            D3D12_VERTEX_BUFFER_VIEW& set = streamsSet[i];
            if (streamsKnown && set.BufferLocation == v.BufferLocation && set.SizeInBytes == v.SizeInBytes && set.StrideInBytes == v.StrideInBytes) continue;
            set = v;
            first = std::min(first, i);
            last = i;
        }
        streamsKnown = true;
        if (first <= last) c->IASetVertexBuffers(first, last - first + 1, streamsSet + first);
        if (indices && indexOffset < indices->size) {
            const D3D12_INDEX_BUFFER_VIEW v = { address(indices) + indexOffset, indices->size - indexOffset,
                                                wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT };
            if (v.BufferLocation != indicesSet.BufferLocation || v.SizeInBytes != indicesSet.SizeInBytes || v.Format != indicesSet.Format) c->IASetIndexBuffer(&v);
            indicesSet = v;
        }
    }
    bool samplersDirty[2] = { true, true };
    uint32_t texturesSet[2] = {};             // a bit for each slot whose texture the command list has (texturePlaces)
    uint32_t texturePlaces[2][TableSize] = {};

    explicit Replayer(D3D12Device& d, ID3D12GraphicsCommandList* list) : device(d), c(list) {}

    // Parallel recording (plan set): the shared state is not read or changed here; the pre-pass found out what this list needs.
    ListPlan* plan = nullptr;
    size_t addressAt = 0, stagedAt = 0;
    std::unordered_map<Buffer*, uint64_t> dynamicAddress;     // dynamic buffers: the address as of this point of the list
    std::map<ID3D12Resource*, D3D12_RESOURCE_STATES> localStates;
    ID3D12DescriptorHeap* boundSamplerHeap = nullptr;
    uint32_t draws = 0;

    void barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after,
                 UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
    {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER b = {};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = resource;
        b.Transition.Subresource = subresource;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
        c->ResourceBarrier(1, &b);
    }
    // End of a list recorded in parallel: buffers go back to the common state, so the next list starts from a known one.
    void finish()
    {
        for (const auto& s : localStates) barrier(s.first, s.second, D3D12_RESOURCE_STATE_COMMON);
        localStates.clear();
    }

    static D3D12Texture* native(Texture* t) { return static_cast<D3D12Texture*>(t); }
    static UINT subresource(const D3D12Texture& t, uint32_t face, uint32_t level) { return face * t.levels + level; }

    // A texture into `state` for one use, and out of it again.
    void enter(D3D12Texture* t, D3D12_RESOURCE_STATES state, UINT sub = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
    {
        barrier(t->resource.Get(), t->rest, state, sub);
    }
    void leave(D3D12Texture* t, D3D12_RESOURCE_STATES state, UINT sub = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
    {
        barrier(t->resource.Get(), state, t->rest, sub);
    }
    // The heaps and the root signature, in a list that has neither. That drops every argument; a card of the first binding tier wants one for every table.
    void setRoot(ID3D12DescriptorHeap* samplerHeap)
    {
        ID3D12DescriptorHeap* heaps[] = { device.graveyard_->views.heap.Get(), samplerHeap };
        c->SetDescriptorHeaps(2, heaps);
        c->SetGraphicsRootSignature(device.root_.Get());
        for (uint32_t i = RootPixelViews; i < RootVertexSamplers; ++i) c->SetGraphicsRootDescriptorTable(i, device.viewsAt_);
        setShared();
        std::memset(texturePlaces, 0, sizeof texturePlaces);
        texturesSet[0] = texturesSet[1] = 0;
        samplersDirty[0] = samplersDirty[1] = true;
        for (auto& stage : constant)
            for (auto& k : stage) k.placed = 0;
    }
    // What the draws share, in a list that has just got the root signature or in the one that says it.
    void setShared()
    {
        const uint32_t nothing = device.nothing_ ? device.nothing_->view : 0;
        for (uint32_t i = 0; i < MaxSharedBuffers; ++i)
            c->SetGraphicsRootDescriptorTable(RootSharedBuffers + i, { device.viewsAt_.ptr + static_cast<UINT64>(device.sharedBuffers_[i] ? device.sharedBuffers_[i] : nothing) * device.viewStep_ });
        for (uint32_t i = 0; i < MaxSharedTextures; ++i)
            c->SetGraphicsRootDescriptorTable(RootSharedTextures + i, { device.viewsAt_.ptr + static_cast<UINT64>(device.sharedTextures_[i]) * device.viewStep_ });
    }
    void share(Buffer* const* buffers, Texture* const* textures) override
    {
        if (plan) return;                       // QueryScan: such a list is not recorded beside others
        for (uint32_t i = 0; i < MaxSharedBuffers; ++i) {
            D3D12Buffer* const b = static_cast<D3D12Buffer*>(buffers[i]);
            device.sharedBuffers_[i] = b && b->storage ? b->view : 0;
            if (!device.sharedBuffers_[i]) continue;
            // written in this list: the draws wait for it. In the lists after it, it is in the common state and leaves that by itself.
            if (b->usedIn == device.openList_) barrier(b->resource.Get(), b->state, kShaderRead);
            b->usedIn = device.openList_;
            b->state = kShaderRead;
        }
        for (uint32_t i = 0; i < MaxSharedTextures; ++i) device.sharedTextures_[i] = textures[i] ? native(textures[i])->place : 0;
        device.heapsChanged_ = true;            // the next draw sets the root signature, and this with it
        device.worked_ = true;
    }
    void copyStorage(Texture* destination, const Region& to, Buffer* from, uint32_t offset, uint32_t rowPitch) override
    {
        D3D12Texture* const t = native(destination);
        D3D12Buffer* const b = static_cast<D3D12Buffer*>(from);
        if (plan || !t || !b || !b->storage || t->samples > 1) return;
        if (b->usedIn == device.openList_) barrier(b->resource.Get(), b->state, D3D12_RESOURCE_STATE_COPY_SOURCE);
        b->usedIn = device.openList_;
        b->state = D3D12_RESOURCE_STATE_COPY_SOURCE;
        const UINT sub = subresource(*t, to.face, to.level);
        enter(t, D3D12_RESOURCE_STATE_COPY_DEST, sub);
        D3D12_TEXTURE_COPY_LOCATION a = {}, s = {};
        a.pResource = t->resource.Get();
        a.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        a.SubresourceIndex = sub;
        s.pResource = b->resource.Get();
        s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        s.PlacedFootprint.Offset = offset;
        s.PlacedFootprint.Footprint.Format = formatInfo(t->format).resource;
        s.PlacedFootprint.Footprint.Width = to.width;
        s.PlacedFootprint.Footprint.Height = to.height;
        s.PlacedFootprint.Footprint.Depth = std::max(1u, to.depth);
        s.PlacedFootprint.Footprint.RowPitch = rowPitch;
        c->CopyTextureRegion(&a, to.x, to.y, to.z, &s, nullptr);
        leave(t, D3D12_RESOURCE_STATE_COPY_DEST, sub);
        device.worked_ = true;
        buffersDirty = true;
    }
    // The textures of a stage among those its shader reads.
    void setTextures(uint32_t stage, uint32_t read)
    {
        const uint32_t slots = stage ? static_cast<uint32_t>(TableSize) : static_cast<uint32_t>(VertexTextures);
        read &= (1u << slots) - 1u;
        for (uint32_t left = read & ~texturesSet[stage]; left; left &= left - 1) {
            unsigned long slot;
            _BitScanForward(&slot, left);
            D3D12Texture* t = native(textures[stage][slot]);
            const uint32_t place = t ? t->place : 0;
            if (texturePlaces[stage][slot] == place) continue;
            texturePlaces[stage][slot] = place;
            c->SetGraphicsRootDescriptorTable((stage ? RootPixelViews : RootVertexViews) + slot, { device.viewsAt_.ptr + static_cast<UINT64>(place) * device.viewStep_ });
        }
        texturesSet[stage] |= read;
    }

    // The target of one colour attachment, or all of a depth texture, from its rest state into `state` or back.
    void transitionPass(bool begin)
    {
        for (uint32_t i = 0; i < pass.colorCount; ++i) {
            D3D12Texture* t = native(pass.color[i].texture);
            if (!t) continue;
            const UINT sub = subresource(*t, pass.color[i].face, pass.color[i].level);
            if (begin) enter(t, D3D12_RESOURCE_STATE_RENDER_TARGET, sub);
            else leave(t, D3D12_RESOURCE_STATE_RENDER_TARGET, sub);
        }
        if (D3D12Texture* d = native(pass.depth)) {
            // a read-only pass keeps the texture readable by shaders: DEPTH_READ together with the shader-read states
            const D3D12_RESOURCE_STATES during = depthReadOnlyNow ? static_cast<D3D12_RESOURCE_STATES>(D3D12_RESOURCE_STATE_DEPTH_READ | kShaderRead)
                                                                  : D3D12_RESOURCE_STATE_DEPTH_WRITE;
            if (begin) enter(d, during);
            else leave(d, during);
        }
    }

    void beginPass(const PassTargets& p) override
    {
        endPass();
        pass = p;
        inPass = true;
        {   // decided before the barriers: a read-only view exists only for a sampled, single-sample, non-cube depth texture
            const D3D12Texture* dt = native(p.depth);
            depthReadOnlyNow = p.depthReadOnly && dt && !dt->depthsReadOnly.empty();
        }
        for (auto& stage : textures)
            for (Texture*& t : stage) t = nullptr;
        texturesSet[0] = texturesSet[1] = 0;
        // [CHOSEN, not recovered] The pipeline is set again after the targets, also when it is the same one. NVIDIA's driver draws an antialiased picture tile by
        // tile, in the card's fast memory, only from a pipeline that was set after them: without, a draw over the whole screen takes five times as long.
        pipelineDirty = true;
        if (view.Width > 0.0f) viewDirty = true;            // the range of depths goes with the depth buffer
        transitionPass(true);
        uint32_t count = 0;
        for (uint32_t i = 0; i < MaxTargets; ++i) {
            targets[i] = {};
            D3D12Texture* t = i < p.colorCount ? native(p.color[i].texture) : nullptr;
            if (!t) continue;
            const size_t at = subresource(*t, p.color[i].face, p.color[i].level);
            if (at >= t->targets.size()) {
                static bool logged = false;
                if (!logged) {
                    logged = true;
                    std::fprintf(stderr, "bf2rhi: D3D12 pass color target %u refused: view %zu of %zu (the texture was not created as a target)\n",
                                 i, at, t->targets.size());
                }
                continue;
            }
            targets[i] = t->targets[at];
            count = i + 1;
        }
        D3D12Texture* d = native(p.depth);
        depth = d && depthReadOnlyNow ? d->depthsReadOnly[0] : d && !d->depths.empty() ? d->depths[0] : D3D12_CPU_DESCRIPTOR_HANDLE{};
        // holes need a descriptor too: a null target view would be required, the layer never leaves one
        uint32_t packed = 0;
        while (packed < count && targets[packed].ptr) ++packed;
        c->OMSetRenderTargets(packed, targets, FALSE, depth.ptr ? &depth : nullptr);
        for (uint32_t i = 0; i < count; ++i)
            if (targets[i].ptr && p.color[i].load == LoadOp::Clear)
                c->ClearRenderTargetView(targets[i], p.color[i].clear, 0, nullptr);
        if (depth.ptr && !depthReadOnlyNow && p.depthLoad == LoadOp::Clear)
            c->ClearDepthStencilView(depth, depthFlags(ClearDepth | ClearStencil), depthClearFor(p.clearDepth, p.depth ? p.depth->format : Format::Unknown), p.clearStencil, 0, nullptr);
    }
    void endPass() override
    {
        if (!inPass) return;
        transitionPass(false);
        inPass = false;
    }

    D3D12_CLEAR_FLAGS depthFlags(uint32_t flags) const
    {
        UINT out = 0;
        if (flags & ClearDepth) out |= D3D12_CLEAR_FLAG_DEPTH;
        if ((flags & ClearStencil) && pass.depth && formatHasStencil(pass.depth->format)) out |= D3D12_CLEAR_FLAG_STENCIL;
        return static_cast<D3D12_CLEAR_FLAGS>(out);
    }

    void viewport(const Viewport& v) override
    {
        view = { v.x, v.y, v.width, v.height, v.minDepth, v.maxDepth };
        viewDirty = true;
    }
    void scissor(const Rect& r) override
    {
        scissorRect = { r.left, r.top, r.right, r.bottom };
        scissorDirty = true;
    }
    void clear(uint32_t flags, const float rgba[4], float z, uint8_t s) override
    {
        device.worked_ = true;
        if (flags & ClearColor)
            for (uint32_t i = 0; i < MaxTargets; ++i)
                if (targets[i].ptr && inPass) c->ClearRenderTargetView(targets[i], rgba, 0, nullptr);
        const D3D12_CLEAR_FLAGS what = depthFlags(flags);
        if (what && depth.ptr && inPass && !depthReadOnlyNow) c->ClearDepthStencilView(depth, what, depthClearFor(z, pass.depth ? pass.depth->format : Format::Unknown), s, 0, nullptr);
    }
    void pipeline(Pipeline* p) override
    {
        const float before = bound ? bound->shift : 0.0f;
        bound = static_cast<D3D12Pipeline*>(p);
        pipelineDirty = scissorDirty = true;
        if (bound && bound->shift != before && view.Width > 0.0f) viewDirty = true;
    }
    void setView()
    {
        D3D12_VIEWPORT v = view;
        depthRangeFor(v.MinDepth, v.MaxDepth, pass.depth ? pass.depth->format : Format::Unknown, bound ? bound->shift : 0.0f);
        c->RSSetViewports(1, &v);
    }
    void stencilReference(uint8_t value) override
    {
        stencil = value;
        stencilDirty = true;
    }
    void blendFactor(const float rgba[4]) override
    {
        std::memcpy(factor, rgba, sizeof factor);
        factorDirty = true;
    }
    void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t offset, uint32_t stride) override
    {
        if (stream > MaxStreams) return;
        streams[stream] = { buffer, offset, stride };
        if (plan && buffer && static_cast<D3D12Buffer*>(buffer)->dynamic) dynamicAddress[buffer] = plan->addresses[addressAt++];
        buffersDirty = true;
    }
    void indexBuffer(Buffer* buffer, bool is32, uint32_t offset) override
    {
        indices = buffer;
        wide = is32;
        indexOffset = offset;
        if (plan && buffer && static_cast<D3D12Buffer*>(buffer)->dynamic) dynamicAddress[buffer] = plan->addresses[addressAt++];
        buffersDirty = true;
    }
    void constants(Stage stage, uint32_t slot, const void* data, uint32_t size) override
    {
        if (slot >= MaxConstantSlots) return;
        constant[static_cast<int>(stage)][slot] = { static_cast<const uint8_t*>(data), size, 0 };
    }
    void texture(Stage stage, uint32_t slot, Texture* t) override
    {
        if (slot >= TableSize || textures[static_cast<int>(stage)][slot] == t) return;
        textures[static_cast<int>(stage)][slot] = t;
        texturesSet[static_cast<int>(stage)] &= ~(1u << slot);
    }
    void sampler(Stage stage, uint32_t slot, Sampler* s) override
    {
        if (slot >= TableSize || samplers[static_cast<int>(stage)][slot] == s) return;
        samplers[static_cast<int>(stage)][slot] = s;
        samplersDirty[static_cast<int>(stage)] = true;
    }

    // The address a buffer has now: a dynamic buffer moves when it is discarded.
    D3D12_GPU_VIRTUAL_ADDRESS address(Buffer* buffer)
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b) return 0;
        if (b->dynamic) {
            if (plan) {
                auto at = dynamicAddress.find(buffer);
                return at == dynamicAddress.end() ? 0 : at->second;
            }
            return b->current.gpu;
        }
        if (!b->resource) return 0; // creation failed earlier (logged there): the draw reads nothing
        if (plan) {
            // always an explicit state: a later copy in the same list needs a barrier from a known one
            auto found = localStates.emplace(b->resource.Get(), D3D12_RESOURCE_STATE_COMMON).first;
            if (found->second != kVertexRead) {
                barrier(b->resource.Get(), found->second, kVertexRead);
                found->second = kVertexRead;
            }
            return b->gpu;
        }
        const D3D12_RESOURCE_STATES read = b->readState();
        if (b->usedIn == device.openList_) barrier(b->resource.Get(), b->state, read);
        b->usedIn = device.openList_;
        b->state = read;
        return b->gpu;
    }

    // prepare() for a list recorded in parallel: the same state calls, but descriptor tables and constants come from the
    // shared transient data under the device's resource lock, and the heaps this list has bound are its own.
    bool prepareParallel()
    {
        if (!bound || !inPass) return false;
        D3D12_GPU_DESCRIPTOR_HANDLE samplerTables[2] = {};
        for (;;) {
            ID3D12DescriptorHeap* last = nullptr;
            bool consistent = boundSamplerHeap != nullptr;
            for (uint32_t stage = 0; stage < 2; ++stage) {
                if (!samplersDirty[stage]) continue;
                ID3D12DescriptorHeap* h = nullptr;
                samplerTables[stage] = device.samplerTableShared(samplers[stage], h);
                if (!h) return false;
                consistent = consistent && h == boundSamplerHeap;
                last = h;
            }
            if (consistent) break;
            if (!last) last = device.samplerHeapShared();
            if (!last) return false;
            setRoot(last);                  // the tables are taken again, the constants placed again
            boundSamplerHeap = last;
        }
        if (pipelineDirty) {
            if (!setPipeline()) return false;
            pipelineDirty = false;
        }
        if (stencilDirty) {
            c->OMSetStencilRef(stencil);
            stencilDirty = false;
        }
        if (factorDirty) {
            c->OMSetBlendFactor(factor);
            factorDirty = false;
        }
        if (viewDirty) {
            setView();
            viewDirty = false;
        }
        if (scissorDirty) {
            setScissor();
            scissorDirty = false;
        }
        if (buffersDirty) {
            setBuffers();
            buffersDirty = false;
        }
        for (uint32_t stage = 0; stage < 2; ++stage) {
            const ShaderBindings& b = stage ? bound->pixelBindings : bound->vertexBindings;
            for (uint32_t slot = 0; slot < MaxConstantSlots; ++slot) {
                if (!(b.constants & (1u << slot))) continue;
                auto& k = constant[stage][slot];
                const uint32_t need = align(std::max(std::max(k.size, b.constantSize[slot]), 16u), 256);
                if (k.placed >= need) continue;
                const Allocation a = device.allocate(need, 256);
                if (!a.cpu) return false;
                if (k.size) std::memcpy(a.cpu, k.data, k.size);  // this memory is slow to write: each byte once
                std::memset(a.cpu + k.size, 0, need - k.size);
                k.placed = need;
                c->SetGraphicsRootConstantBufferView((stage ? RootPixelConstants : RootVertexConstants) + slot, a.gpu);
            }
            setTextures(stage, b.textures);
            if (samplersDirty[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelSamplers : RootVertexSamplers, samplerTables[stage]);
                samplersDirty[stage] = false;
            }
        }
        ++draws;
        return true;
    }

    bool prepare()
    {
        if (plan) return prepareParallel();
        if (!bound || !inPass) return false;
        if (device.samplerUsed_ + 2 * TableSize > SamplerHeapSize) device.newSamplerHeap();
        if (device.heapsChanged_) {
            if (!device.samplerHeap_) return false;
            setRoot(device.samplerHeap_.Get());
            device.heapsChanged_ = false;
        }
        if (pipelineDirty) {
            if (!setPipeline()) return false;
            pipelineDirty = false;
        }
        if (stencilDirty) {
            c->OMSetStencilRef(stencil);
            stencilDirty = false;
        }
        if (factorDirty) {
            c->OMSetBlendFactor(factor);
            factorDirty = false;
        }
        if (viewDirty) {
            setView();
            viewDirty = false;
        }
        if (scissorDirty) {
            setScissor();
            scissorDirty = false;
        }
        if (buffersDirty) {
            setBuffers();
            buffersDirty = false;
        }
        for (uint32_t stage = 0; stage < 2; ++stage) {
            const ShaderBindings& b = stage ? bound->pixelBindings : bound->vertexBindings;
            for (uint32_t slot = 0; slot < MaxConstantSlots; ++slot) {
                if (!(b.constants & (1u << slot))) continue;
                auto& k = constant[stage][slot];
                // at least what the shader declares; the rest reads as zero, as a bound range does on D3D11
                // [TEMP dx pad] RETIRE-WHEN RW-undergrowth-dx11: test if an out of range array read in a vertex shader hangs the GPU
                static const bool pad = std::getenv("BF2_DX12_PADCB") != nullptr;
                const uint32_t need = (pad && stage == 0) ? 65536u : align(std::max(std::max(k.size, b.constantSize[slot]), 16u), 256);
                if (k.placed >= need) continue;
                const Allocation a = device.allocate(need, 256);
                if (!a.cpu) return false;
                if (k.size) std::memcpy(a.cpu, k.data, k.size);  // this memory is slow to write: each byte once
                std::memset(a.cpu + k.size, 0, need - k.size);
                k.placed = need;
                c->SetGraphicsRootConstantBufferView((stage ? RootPixelConstants : RootVertexConstants) + slot, a.gpu);
            }
            setTextures(stage, b.textures);
            if (samplersDirty[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelSamplers : RootVertexSamplers,
                                                  device.samplerTable(samplers[stage]));
                samplersDirty[stage] = false;
            }
        }
        ++device.draws_;
        device.worked_ = true;
        return true;
    }

    void draw(uint32_t vertices, uint32_t firstVertex) override
    {
        if (prepare() && !skipDraws()) c->DrawInstanced(vertices, 1, firstVertex, 0);
    }
    void drawIndexed(uint32_t count, uint32_t firstIndex, int32_t baseVertex, uint32_t instances) override
    {
        if (indices && prepare() && !skipDraws()) c->DrawIndexedInstanced(count, instances, firstIndex, baseVertex, 0);
    }

    void updateBuffer(Buffer* buffer, uint32_t offset, const void* data, uint32_t size, bool discard) override
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b || !size || offset + size > b->size) return;
        if (b->dynamic) {
            if (plan) {   // the pre-pass renamed the buffer and copied the data
                const uint64_t at = plan->addresses[addressAt++];
                if (at != ListPlan::kNone) {
                    dynamicAddress[buffer] = at;
                    buffersDirty = true;
                }
                return;
            }
            if (device.updateDynamic(*b, offset, data, size, discard)) buffersDirty = true;
            return;
        }
        const Allocation a = plan ? plan->staged[stagedAt++] : device.allocate(size, 16);
        if (!a.cpu) return;
        if (!plan) std::memcpy(a.cpu, data, size);
        // buffers leave the common state by themselves; only a way back from reading needs a barrier
        if (plan) {
            auto state = localStates.find(b->resource.Get());
            if (state != localStates.end())
                barrier(b->resource.Get(), state->second, D3D12_RESOURCE_STATE_COPY_DEST);
            localStates[b->resource.Get()] = D3D12_RESOURCE_STATE_COPY_DEST;
        } else {
            if (b->usedIn == device.openList_) barrier(b->resource.Get(), b->state, D3D12_RESOURCE_STATE_COPY_DEST);
            b->usedIn = device.openList_;
            b->state = D3D12_RESOURCE_STATE_COPY_DEST;
        }
        c->CopyBufferRegion(b->resource.Get(), offset, a.resource, a.offset, size);
        buffersDirty = true;
    }

    void dispatch(Compute* program, Buffer* const* writes, Texture* const* reads, const void* constants, uint32_t size, const uint32_t* groups) override
    {
        const D3D12Compute* const p = static_cast<const D3D12Compute*>(program);
        if (plan || !p || !p->state || !device.samplerHeap_) return;
        D3D12_GPU_VIRTUAL_ADDRESS at[MaxComputeWrites] = {};
        for (uint32_t i = 0; i < MaxComputeWrites; ++i) {
            D3D12Buffer* const b = static_cast<D3D12Buffer*>(writes[i]);
            if (b && b->storage) at[i] = b->gpu;
        }
        if (!at[0]) return;
        const uint32_t room = align(std::max(size, 16u), 256);
        const Allocation a = device.allocate(room, 256);
        if (!a.cpu) return;
        if (size) std::memcpy(a.cpu, constants, size);
        std::memset(a.cpu + size, 0, room - size);
        if (device.heapsChanged_) {
            setRoot(device.samplerHeap_.Get());
            device.heapsChanged_ = false;
        }
        for (uint32_t i = 0; i < MaxComputeWrites; ++i) {
            if (!at[i]) continue;
            D3D12Buffer* const b = static_cast<D3D12Buffer*>(writes[i]);
            if (b->usedIn == device.openList_ && b->state == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {      // written by the dispatch before
                D3D12_RESOURCE_BARRIER u = {};
                u.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                u.UAV.pResource = b->resource.Get();
                c->ResourceBarrier(1, &u);
            } else if (b->usedIn == device.openList_) {
                barrier(b->resource.Get(), b->state, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            }
            b->usedIn = device.openList_;
            b->state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        }
        c->SetComputeRootSignature(device.computeRoot_.Get());
        c->SetPipelineState(p->state.Get());
        c->SetComputeRootConstantBufferView(0, a.gpu);
        for (uint32_t i = 0; i < MaxComputeWrites; ++i) c->SetComputeRootUnorderedAccessView(1 + i, at[i] ? at[i] : at[0]);
        for (uint32_t i = 0; i < MaxComputeReads; ++i) {
            const D3D12Texture* const t = native(reads[i]);
            c->SetComputeRootDescriptorTable(1 + MaxComputeWrites + i, { device.viewsAt_.ptr + static_cast<UINT64>(t ? t->place : 0) * device.viewStep_ });
        }
        c->Dispatch(groups[0], groups[1], groups[2]);
        device.worked_ = true;
        pipelineDirty = buffersDirty = true;        // address() makes vertices of them again
    }

    void updateTexture(Texture* texture, const Region& r, const void* data, uint32_t rowPitch,
                       uint32_t slicePitch) override
    {
        device.worked_ = true;
        D3D12Texture* t = native(texture);
        if (!t) return;
        const FormatInfo f = formatInfo(t->format);
        const uint32_t width = f.block ? align(r.width, 4) : r.width, height = f.block ? align(r.height, 4) : r.height;
        const uint32_t columns = f.block ? width / 4 : width, rows = f.block ? height / 4 : height;
        const uint32_t depthSlices = std::max(1u, r.depth);
        const uint32_t pitch = align(columns * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
        const Allocation a = plan ? plan->staged[stagedAt++] : device.allocate(pitch * rows * depthSlices, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (!a.cpu) return;
        if (!plan)
        for (uint32_t z = 0; z < depthSlices; ++z)
            for (uint32_t y = 0; y < rows; ++y)
                std::memcpy(a.cpu + static_cast<size_t>(z * rows + y) * pitch,
                            static_cast<const uint8_t*>(data) + static_cast<size_t>(z) * slicePitch +
                                static_cast<size_t>(y) * rowPitch, columns * f.bytes);
        D3D12_TEXTURE_COPY_LOCATION to = {}, from = {};
        to.pResource = t->resource.Get();
        to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        to.SubresourceIndex = subresource(*t, r.face, r.level);
        from.pResource = a.resource;
        from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        from.PlacedFootprint.Offset = a.offset;
        from.PlacedFootprint.Footprint = { f.resource, width, height, depthSlices, pitch };
        enter(t, D3D12_RESOURCE_STATE_COPY_DEST, to.SubresourceIndex);
        c->CopyTextureRegion(&to, r.x, r.y, r.z, &from, nullptr);
        leave(t, D3D12_RESOURCE_STATE_COPY_DEST, to.SubresourceIndex);
    }

    void copyTexture(Texture* destination, const Region& to, Texture* source, const Region& from) override
    {
        device.worked_ = true;
        D3D12Texture* out = native(destination);
        D3D12Texture* in = native(source);
        if (!out || !in) return;
        // Windows has taken the window out of full screen since the last picture. A buffer of the swap chain may not be written any more: the device
        // would be removed (DXGI_ERROR_ACCESS_DENIED). The rest of the list still counts.
        if (out->swap && device.leftFullscreen()) return;
        const bool depthCopy = formatInfo(in->format).depth != DXGI_FORMAT_UNKNOWN;
        const UINT planes = formatHasStencil(in->format) ? 2 : 1;
        const UINT all = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        const UINT inSub = subresource(*in, from.face, from.level), outSub = subresource(*out, to.face, to.level);
        if (out == in && (inSub == outSub || depthCopy)) return;
        if (in->samples > 1 && depthCopy) { // [CHOSEN, not recovered] the depth alone, of the nearest sample; the stencil stays behind
            ComPtr<ID3D12GraphicsCommandList1> list1;
            if (out->samples != 1 || out->width != in->width || out->height != in->height || out->format != in->format ||
                FAILED(c->QueryInterface(IID_PPV_ARGS(&list1)))) {
                device.check(E_INVALIDARG, "copyTexture from a multisampled depth buffer");
                return;
            }
            enter(in, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, 0);
            enter(out, D3D12_RESOURCE_STATE_RESOLVE_DEST, 0);
            list1->ResolveSubresourceRegion(out->resource.Get(), 0, 0, 0, in->resource.Get(), 0, nullptr, formatInfo(in->format).view,
                                            formatIsReversedDepth(in->format) ? D3D12_RESOLVE_MODE_MAX : D3D12_RESOLVE_MODE_MIN);
            leave(in, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, 0);
            leave(out, D3D12_RESOURCE_STATE_RESOLVE_DEST, 0);
            return;
        }
        if (in->samples > 1) { // multisampled source: resolve the whole surface into an equal-sized single-sample target
            const bool wholeSource = !from.width || (!from.x && !from.y && from.width == in->width && from.height == in->height && !to.x && !to.y);
            if (out->samples != 1 || !wholeSource || out->width != in->width || out->height != in->height || depthCopy ||
                out->format != in->format) {
                {
                char why[200];
                std::snprintf(why, sizeof why, "copyTexture from multisampled %ux%u fmt %d: out %ux%u fmt %d samples %u, region width %u, depth %d",
                              in->width, in->height, static_cast<int>(in->format), out->width, out->height,
                              static_cast<int>(out->format), out->samples, from.width, depthCopy ? 1 : 0);
                device.check(E_INVALIDARG, why);
            }
                return;
            }
            if (in->light) {
                enter(in, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, inSub);
                c->ResolveSubresource(in->light.Get(), 0, in->resource.Get(), inSub, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
                leave(in, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, inSub);
                barrier(in->light.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE, 0);
                enter(out, D3D12_RESOURCE_STATE_COPY_DEST, outSub);
                D3D12_TEXTURE_COPY_LOCATION whole = {}, target = {};
                whole.pResource = in->light.Get();
                target.pResource = out->resource.Get();
                whole.Type = target.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                target.SubresourceIndex = outSub;
                c->CopyTextureRegion(&target, 0, 0, 0, &whole, nullptr);
                leave(out, D3D12_RESOURCE_STATE_COPY_DEST, outSub);
                barrier(in->light.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST, 0);
                return;
            }
            enter(in, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, inSub);
            enter(out, D3D12_RESOURCE_STATE_RESOLVE_DEST, outSub);
            c->ResolveSubresource(out->resource.Get(), outSub, in->resource.Get(), inSub, formatInfo(in->format).view);
            leave(in, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, inSub);
            leave(out, D3D12_RESOURCE_STATE_RESOLVE_DEST, outSub);
            return;
        }
        if (out->samples > 1) return; // into a multisampled target: not supported
        enter(in, D3D12_RESOURCE_STATE_COPY_SOURCE, depthCopy ? all : inSub);
        enter(out, D3D12_RESOURCE_STATE_COPY_DEST, depthCopy ? all : outSub);
        for (UINT plane = 0; plane < planes; ++plane) {
            D3D12_TEXTURE_COPY_LOCATION a = {}, b = {};
            a.pResource = out->resource.Get();
            b.pResource = in->resource.Get();
            a.Type = b.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            a.SubresourceIndex = outSub + plane * out->levels * (out->cube ? 6 : 1);
            b.SubresourceIndex = inSub + plane * in->levels * (in->cube ? 6 : 1);
            if (!from.width) {
                c->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr);
            } else {
                const bool block = formatInfo(in->format).block;
                const D3D12_BOX box = { from.x, from.y, from.z,
                                        block ? align(from.x + from.width, 4) : from.x + from.width,
                                        block ? align(from.y + from.height, 4) : from.y + from.height,
                                        from.z + std::max(1u, from.depth) };
                c->CopyTextureRegion(&a, to.x, to.y, to.z, &b, &box);
            }
        }
        leave(in, D3D12_RESOURCE_STATE_COPY_SOURCE, depthCopy ? all : inSub);
        leave(out, D3D12_RESOURCE_STATE_COPY_DEST, depthCopy ? all : outSub);
    }

    std::shared_ptr<Object> keep(const CommandList& list, const Object* object) const
    {
        for (const auto& o : list.objects())
            if (o.get() == object) return o;
        return nullptr;
    }
    const CommandList* source = nullptr;

    void beginQuery(Query* query) override
    {
        D3D12Query* q = static_cast<D3D12Query*>(query);
        if (!q || q->kind != QueryKind::Occlusion || q->running) return;
        q->ended = false;
        q->fence = 0;
        q->slots.clear();
        device.beginSegment(*q);
        device.running_.push_back(keep(*source, q));
    }
    void endQuery(Query* query) override
    {
        D3D12Query* q = static_cast<D3D12Query*>(query);
        if (!q) return;
        q->fence = 0;
        q->ended = true;
        if (q->kind == QueryKind::Occlusion) {
            device.endSegment(*q);
            auto& running = device.running_;
            running.erase(std::remove_if(running.begin(), running.end(),
                                         [q](const std::shared_ptr<Object>& o) { return o.get() == q; }),
                          running.end());
        } else if (q->kind == QueryKind::Event) {
            // [CHOSEN, not recovered] The end of a frame, asked behind its last draw, comes first in the next list. Its answer waited for the draws of that list
            // too, and the engine for the answer: the card has come to it as soon as the part before is done.
            if (!device.worked_ && device.parts_[1]) { q->fence = device.parts_[1]; return; }
            device.eventWaits_ = true;
        } else if (q->kind == QueryKind::Timestamp) {
            const uint32_t slot = device.timestampNext_++ % QueryHeapSize;
            q->slots.assign(1, slot);
            c->EndQuery(device.timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot);
            device.timestampsEnded_.push_back(slot);
        }
        device.unexecuted_.push_back(keep(*source, q));
    }
};

void D3D12Device::submit(const CommandList& list)
{
    if (validate_) validate(list, invalid_);
    Frame* frame = &frames_[frameNumber_ % FramesInFlight];
    // Without a present (loading, tools) transient data would grow without limit. The lists of a level come in pieces of some megabytes and are on their way
    // at once (Device::sendUploads of the d9 layer), so that there is little left to wait for.
    if (frame->uploaded > (64ull << 20)) {
        waitIdle();
        reclaim(*frame);
    }
    open();
    if (!open_) return;
    heapsChanged_ = true; // each bf2rhi list starts from the default state

    std::vector<std::pair<std::shared_ptr<D3D12Buffer>, std::vector<uint8_t>>> pending;
    {
        std::lock_guard<std::mutex> lock(pendingLock_);
        pending.swap(pending_);
    }
    Replayer replayer(*this, list_.Get());
    replayer.source = &list;
    for (const auto& p : pending) {
        replayer.updateBuffer(p.first.get(), 0, p.second.data(), static_cast<uint32_t>(p.second.size()), false);
        frame->retained.push_back(p.first);
    }
    if (!replay(list, replayer)) check(E_FAIL, "unknown command");
    list.keepObjects(frame->retained);
    if (draws_ >= DrawsPerExecute) execute();
    {   // [TEMP dx sync] RETIRE-WHEN RW-undergrowth-dx11: run every list to its end so a hang is blamed on the right list
        static const bool sync = std::getenv("BF2_DX12_SYNC") != nullptr;
        if (sync) {
            execute();
            waitIdle();
            const HRESULT r = device_ ? device_->GetDeviceRemovedReason() : S_OK;
            if (FAILED(r)) std::fprintf(stderr, "[TEMP dx sync] device removed (0x%08lx) by the list just run\n", static_cast<unsigned long>(r));
        }
    }
}

// Lists in order. With BF2_DX12_PARALLEL a run of lists without queries is recorded at the same time (see recordParallel);
// everything else, and every batch of one list, takes the serial path. The result is the same either way.
void D3D12Device::submitBatch(const CommandList* const* lists, size_t count)
{
    if (!parallelWorkers_ || count < 2) {
        for (size_t i = 0; i < count; ++i) submit(*lists[i]);
        return;
    }
    // [CHOSEN, not recovered] BF2_DX12_PARALLEL_MIN=<n> (default 0 = every list is its own command list): a command list is only worth its recording and
    // submit cost with enough draws. Consecutive lists are grouped until a group has n draw calls; each group is one command list (its lists replayed in order
    // by one worker), all groups of a run go to one ExecuteCommandLists. A run that makes one group is recorded by the submit thread as before. Barriers are
    // still only at list borders (each list ends its passes and leaves its resources at rest).
    static const uint32_t minDraws = [] { const char* e = std::getenv("BF2_DX12_PARALLEL_MIN"); return e ? static_cast<uint32_t>(std::max(0, std::atoi(e))) : 0u; }();
    std::vector<char> queries(count);
    std::vector<uint32_t> drawsOf(count, 0);
    for (size_t i = 0; i < count; ++i) {
        QueryScan scan;
        replay(*lists[i], scan);
        queries[i] = scan.found;
        drawsOf[i] = scan.draws;
    }
    size_t i = 0;
    while (i < count) {
        size_t j = i;
        while (j < count && !queries[j]) ++j;
        std::vector<size_t> groupStart;   // index of the first list of each group, relative to i
        if (j - i >= 2) {
            uint32_t sum = 0;
            for (size_t k = i; k < j; ++k) {
                if (groupStart.empty() || sum >= minDraws) { groupStart.push_back(k - i); sum = 0; }
                sum += drawsOf[k];
            }
            if (groupStart.size() >= 2 && sum < minDraws) groupStart.pop_back();   // a short last group joins the one before it
        }
        if (groupStart.size() >= 2) {
            recordParallel(lists + i, j - i, groupStart);
            i = j;
        } else if (j - i >= 2) {
            for (; i < j; ++i) submit(*lists[i]);
        } else {
            submit(*lists[i]);
            ++i;
        }
    }
}

// [CHOSEN, not recovered] Records `count` lists (no queries) into their own command lists at once and executes them in
// order with one ExecuteCommandLists. Everything the lists share goes through a serial pre-pass first (buffer renames,
// upload memory) or through the resource lock (descriptor tables, constants). A list leaves textures at rest (replay()
// ends its passes) and buffers common (finish()), so the lists need no state hand-over.
void D3D12Device::recordParallel(const CommandList* const* lists, size_t count, const std::vector<size_t>& groupStart)
{
    if (validate_)
        for (size_t i = 0; i < count; ++i) validate(*lists[i], invalid_);
    Frame* frame = &frames_[frameNumber_ % FramesInFlight];
    if (frame->uploaded > (256ull << 20)) {
        waitIdle();
        reclaim(*frame);
    }
    // work already recorded in the open list goes first, then the initial data of static buffers
    execute();
    {
        std::vector<std::pair<std::shared_ptr<D3D12Buffer>, std::vector<uint8_t>>> pending;
        {
            std::lock_guard<std::mutex> lock(pendingLock_);
            pending.swap(pending_);
        }
        if (!pending.empty()) {
            open();
            if (!open_) return;
            Replayer init(*this, list_.Get());
            for (const auto& p : pending) {
                init.updateBuffer(p.first.get(), 0, p.second.data(), static_cast<uint32_t>(p.second.size()), false);
                frame->retained.push_back(p.first);
            }
            execute();
        }
    }
    const size_t groups = groupStart.size();
    if (!ensureRecorders(groups)) return;
    const size_t slot = frameNumber_ % FramesInFlight;
    std::vector<ListPlan> plans(count);
    parallelActive_ = true;
    for (size_t i = 0; i < count; ++i) {   // serial, in list order
        PreSink pre(*this, plans[i]);
        replay(*lists[i], pre);
    }
    std::vector<uint32_t> drawCounts(count, 0);
    pool_.run(groups, [&](size_t g) {
        Recorder& r = recorders_[g];
        if (!check(r.list->Reset(r.allocator[slot].Get(), nullptr), "recorder Reset")) return;
        const size_t first = groupStart[g], end = g + 1 < groups ? groupStart[g + 1] : count;
        for (size_t i = first; i < end; ++i) {   // the lists of a group in order, one Replayer each (it sets the heaps and root signature again)
            Replayer rep(*this, r.list.Get());
            rep.plan = &plans[i];
            rep.source = lists[i];
            if (!replay(*lists[i], rep)) check(E_FAIL, "unknown command");
            rep.finish();
            drawCounts[i] = rep.draws;
        }
        check(r.list->Close(), "recorder Close");
    });
    parallelActive_ = false;
    std::vector<ID3D12CommandList*> all;
    for (size_t g = 0; g < groups; ++g) all.push_back(recorders_[g].list.Get());
    queue_->ExecuteCommandLists(static_cast<UINT>(all.size()), all.data());
    signal();
    for (size_t i = 0; i < count; ++i) {
        lists[i]->keepObjects(frame->retained);
        draws_ += drawCounts[i];
    }
    heapsChanged_ = true;
}

QueryRef D3D12Device::createQuery(QueryKind kind)
{
    auto out = std::make_shared<D3D12Query>();
    out->kind = kind;
    return out;
}

// [CHOSEN, not recovered] ID3D12Fence::GetCompletedValue may be called from any thread; the query numbers are atomics.
int D3D12Device::queryPoll(const QueryRef& query)
{
    const D3D12Query* q = static_cast<const D3D12Query*>(query.get());
    if (!q || q->kind != QueryKind::Event) return -1;
    if (!q->ended.load(std::memory_order_acquire)) return -1;      // not recorded yet: the slow path decides
    const uint64_t number = q->fence.load(std::memory_order_acquire);
    if (!number) return -1;                                      // in the open list: only queryData may send it
    return fence_->GetCompletedValue() >= number ? 1 : 0;
}

void D3D12Device::queryWait(const QueryRef& query, uint32_t milliseconds)
{
    const D3D12Query* q = static_cast<const D3D12Query*>(query.get());
    if (!q || q->kind != QueryKind::Event) return;
    const uint64_t number = q->fence.load(std::memory_order_acquire);
    if (!number || fence_->GetCompletedValue() >= number) return;
    // an event of the waiting thread: device.event_ belongs to the submit thread's wait()
    static thread_local HANDLE own = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (own && SUCCEEDED(fence_->SetEventOnCompletion(number, own))) WaitForSingleObject(own, milliseconds);
}

bool D3D12Device::queryData(const QueryRef& query, void* out, uint32_t size, bool flush)
{
    auto q = std::static_pointer_cast<D3D12Query>(query);
    if (!q || !q->ended) return false;
    if (!q->fence && !flush) return false;        // still in the open list, which goes with the frame at the latest
    if (!q->fence) execute();
    return queryAnswer(query, out, size);
}

// [CHOSEN, not recovered] From any thread, once the list with the end of the query has been replayed: whoever asks does not wait for the submit thread, which
// may be in the middle of a later list.
bool D3D12Device::queryAnswer(const QueryRef& query, void* out, uint32_t size)
{
    const D3D12Query* q = static_cast<const D3D12Query*>(query.get());
    if (!q || !q->ended.load(std::memory_order_acquire)) return false;
    const uint64_t number = q->fence.load(std::memory_order_acquire);
    if (!number || fence_->GetCompletedValue() < number) return false;
    struct { uint64_t value; BOOL disjoint; } data = {};
    uint32_t have = sizeof(uint64_t);
    const auto sum = [](const uint64_t* from, const std::vector<uint32_t>& slots) {
        uint64_t total = 0;
        for (uint32_t slot : slots) total += from[slot];
        return total;
    };
    switch (q->kind) {
    case QueryKind::Occlusion: data.value = sum(occlusionsAt_, q->slots); break;
    case QueryKind::Timestamp: data.value = sum(timestampsAt_, q->slots); break;
    case QueryKind::Event: data.value = 1; have = sizeof(BOOL); break;
    case QueryKind::TimestampDisjoint:
        check(queue_->GetTimestampFrequency(&data.value), "GetTimestampFrequency");
        have = sizeof data;
        break;
    }
    if (out && size) std::memcpy(out, &data, std::min(size, have));
    return true;
}

bool D3D12Device::readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out)
{
    auto t = std::static_pointer_cast<D3D12Texture>(texture);
    if (!t || t->depth > 1) return false;
    ID3D12Resource* source = t->swap ? t->buffers[chain_->GetCurrentBackBufferIndex()].Get() : t->resource.Get();
    D3D12_RESOURCE_STATES sourceRest = t->rest;
    ComPtr<ID3D12Resource> resolved;
    if (t->samples > 1) { // resolve into a single-sample copy first
        D3D12_RESOURCE_DESC rd = t->resource->GetDesc();
        rd.SampleDesc.Count = 1;
        rd.Alignment = 0;                     // the description has the 4 MB of a multisampled texture, refused without samples
        rd.Flags = D3D12_RESOURCE_FLAG_NONE;
        resolved = committed(D3D12_HEAP_TYPE_DEFAULT, rd, D3D12_RESOURCE_STATE_RESOLVE_DEST, "resolve for readback");
        if (!resolved) return false;
        open();
        barrier(source, t->rest, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, 0);
        list_->ResolveSubresource(resolved.Get(), 0, source, 0, t->light ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : formatInfo(t->format).view);
        barrier(source, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, t->rest, 0);
        barrier(resolved.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE, 0);
        source = resolved.Get();
        sourceRest = D3D12_RESOURCE_STATE_COPY_SOURCE;
    }
    const FormatInfo f = formatInfo(t->format);
    const uint32_t width = std::max(1u, t->width >> level), height = std::max(1u, t->height >> level);
    const uint32_t columns = f.block ? (width + 3) / 4 : width, rows = f.block ? (height + 3) / 4 : height;
    const uint32_t pitch = align(columns * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = static_cast<UINT64>(pitch) * rows;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> staging = committed(D3D12_HEAP_TYPE_READBACK, d, D3D12_RESOURCE_STATE_COPY_DEST, "readback");
    if (!staging) return false;
    open();
    const UINT sub = face * t->levels + level;
    D3D12_TEXTURE_COPY_LOCATION to = {}, from = {};
    to.pResource = staging.Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = { f.resource, f.block ? align(width, 4) : width,
                                     f.block ? align(height, 4) : height, 1, pitch };
    from.pResource = source;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.SubresourceIndex = sub;
    if (sourceRest != D3D12_RESOURCE_STATE_COPY_SOURCE) barrier(source, sourceRest, D3D12_RESOURCE_STATE_COPY_SOURCE, sub);
    list_->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    if (sourceRest != D3D12_RESOURCE_STATE_COPY_SOURCE) barrier(source, D3D12_RESOURCE_STATE_COPY_SOURCE, sourceRest, sub);
    waitIdle();
    uint8_t* map = nullptr;
    if (!check(staging->Map(0, nullptr, reinterpret_cast<void**>(&map)), "Map readback")) return false;
    out.resize(static_cast<size_t>(columns) * f.bytes * rows);
    for (uint32_t y = 0; y < rows; ++y)
        std::memcpy(&out[static_cast<size_t>(y) * columns * f.bytes], map + static_cast<size_t>(y) * pitch,
                    columns * f.bytes);
    const D3D12_RANGE none = { 0, 0 };
    staging->Unmap(0, &none);
    return true;
}

bool D3D12Device::readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out)
{
    auto b = std::static_pointer_cast<D3D12Buffer>(buffer);
    if (!b) return false;
    if (b->dynamic) {
        out.assign(b->current.map, b->current.map + b->size);
        return true;
    }
    D3D12_RESOURCE_DESC d = b->resource->GetDesc();
    d.Flags = D3D12_RESOURCE_FLAG_NONE;         // createStorage
    ComPtr<ID3D12Resource> staging = committed(D3D12_HEAP_TYPE_READBACK, d, D3D12_RESOURCE_STATE_COPY_DEST, "readback");
    if (!staging) return false;
    open();
    if (b->usedIn == openList_) barrier(b->resource.Get(), b->state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list_->CopyBufferRegion(staging.Get(), 0, b->resource.Get(), 0, b->size);
    waitIdle();
    uint8_t* map = nullptr;
    if (!check(staging->Map(0, nullptr, reinterpret_cast<void**>(&map)), "Map readback")) return false;
    out.assign(map, map + b->size);
    const D3D12_RANGE none = { 0, 0 };
    staging->Unmap(0, &none);
    return true;
}

void D3D12Device::releaseChain()
{
    if (chain_) chain_->SetFullscreenState(FALSE, nullptr);      // DXGI ends the program when a swap chain is released in full screen
    fullscreen_ = false;
    left_.store(false, std::memory_order_release);
    if (back_) { // the caller has dropped its reference; drop the buffers of ours
        for (auto& b : back_->buffers) b.Reset();
        back_->resource.Reset();
        back_.reset();
    }
    chain_.Reset();
    if (latency_) CloseHandle(latency_);
    latency_ = nullptr;
}

TextureRef D3D12Device::createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen)
{
    waitIdle();
    for (Frame& f : frames_) f.retained.clear();
    releaseChain();
    window_ = static_cast<HWND>(window);
    {
        const char* buffers = std::getenv("BF2_DX12_BUFFERS");
        const char* latency = std::getenv("BF2_DX12_LATENCY");
        swapBuffers_ = buffers ? std::min<uint32_t>(MaxSwapBuffers, std::max<uint32_t>(2, static_cast<uint32_t>(std::atoi(buffers)))) : SwapBuffers;
        maxLatency_ = latency ? std::min<uint32_t>(4, std::max<uint32_t>(1, static_cast<uint32_t>(std::atoi(latency)))) : FramesInFlight;
    }
    ComPtr<IDXGIFactory5> factory5;
    BOOL tearing = FALSE;
    if (SUCCEEDED(factory_.As(&factory5)) &&
        FAILED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing))) tearing = FALSE;
    // waiting for the swap chain and tearing exist in windowed mode only
    tearing_ = !fullscreen && tearing;
    chainFlags_ = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    if (!fullscreen) chainFlags_ |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (tearing_) chainFlags_ |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    DXGI_SWAP_CHAIN_DESC1 d = {};
    d.Width = width;
    d.Height = height;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; // no sRGB conversion, as D3D9
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = swapBuffers_;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Flags = chainFlags_;
    ComPtr<IDXGISwapChain1> chain;
    if (!check(factory_->CreateSwapChainForHwnd(queue_.Get(), window_, &d, nullptr, nullptr, &chain),
               "CreateSwapChainForHwnd") || !check(chain.As(&chain_), "IDXGISwapChain3")) return nullptr;
    factory_->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    if (chainFlags_ & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) {
        chain_->SetMaximumFrameLatency(maxLatency_);
        latency_ = chain_->GetFrameLatencyWaitableObject();
    }
    return resizeSwapChain(width, height, fullscreen);
}

TextureRef D3D12Device::resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen)
{
    if (!chain_) return nullptr;
    // another mode needs other creation flags
    if (fullscreen == !!(chainFlags_ & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT))
        return createSwapChain(window_, width, height, fullscreen);
    waitIdle();
    for (Frame& f : frames_) f.retained.clear();
    if (back_) {
        for (auto& b : back_->buffers) b.Reset();
        back_->resource.Reset();
        back_.reset();
    }
    if (fullscreen != fullscreen_) {
        fullscreen_ = fullscreen ? enterFullscreen(chain_.Get()) : FAILED(chain_->SetFullscreenState(FALSE, nullptr));
    }
    if (!check(chain_->ResizeBuffers(swapBuffers_, width, height, DXGI_FORMAT_UNKNOWN, chainFlags_),
               "ResizeBuffers (is an old back buffer still referenced?)")) return nullptr;
    auto out = std::make_shared<D3D12Texture>();
    out->width = width;
    out->height = height;
    out->format = Format::BGRA8;
    out->usage = UsageRenderTarget | UsagePresent;
    out->rest = D3D12_RESOURCE_STATE_PRESENT;
    out->swap = true;
    out->targetViews = targetViews_;
    out->bufferCount = swapBuffers_;
    for (uint32_t i = 0; i < swapBuffers_; ++i) {
        if (!check(chain_->GetBuffer(i, IID_PPV_ARGS(&out->buffers[i])), "GetBuffer")) return nullptr;
        out->bufferViews[i] = targetViews_->take();
        device_->CreateRenderTargetView(out->buffers[i].Get(), nullptr, out->bufferViews[i]);
    }
    const UINT current = chain_->GetCurrentBackBufferIndex();
    out->resource = out->buffers[current];
    out->targets.assign(1, out->bufferViews[current]);
    back_ = out;
    return out;
}

bool D3D12Device::present(uint32_t interval)
{
    if (!chain_ || !back_) return false;
    execute();
    if (left_.load(std::memory_order_relaxed)) return false;
    const UINT flags = !interval && tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0;
    const HRESULT shown = chain_->Present(interval, flags);
    if (fullscreen_) {
        BOOL still = TRUE;
        if (shown == DXGI_STATUS_OCCLUDED || (SUCCEEDED(chain_->GetFullscreenState(&still, nullptr)) && !still)) left_.store(true, std::memory_order_release);
    }
    if (left_.load(std::memory_order_relaxed)) return false;     // its buffers are gone, nothing more to say
    if (!check(shown, "Present")) return false;
    signal();
    // the frame slot moves on; wait until the GPU is done with what it last held
    ++frameNumber_;
    Frame& next = frames_[frameNumber_ % FramesInFlight];
    wait(next.fence);
    reclaim(next);
    if (latency_) WaitForSingleObjectEx(latency_, 1000, TRUE);
    const UINT current = chain_->GetCurrentBackBufferIndex();
    back_->resource = back_->buffers[current];
    back_->targets.assign(1, back_->bufferViews[current]);
    return true;
}

std::vector<std::string> D3D12Device::debugMessages()
{
    std::vector<std::string> out;
    out.swap(invalid_);
    if (!messages_) return out;
    const UINT64 count = messages_->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T size = 0;
        messages_->GetMessage(i, nullptr, &size);
        std::vector<uint8_t> storage(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
        if (SUCCEEDED(messages_->GetMessage(i, m, &size)) && m->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
            out.emplace_back(m->pDescription);
    }
    messages_->ClearStoredMessages();
    return out;
}

} // namespace

std::unique_ptr<Device> createD3D12Device(const DeviceDesc& desc, std::string& error)
{
    std::unique_ptr<D3D12Device> device(new D3D12Device);
    if (!device->init(desc, error)) return nullptr;
    return std::move(device);
}

} // namespace bf2rhi
