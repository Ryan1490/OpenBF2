// [CHOSEN, not recovered] DX11 renderer: the render hardware interface between the D3D9-shaped layer (and later the
// render passes themselves) and the graphics API. D3D11 implements it now, D3D12 later.
//
// Rules that keep multithreading and D3D12 possible (notes: META dx12-readiness.md):
//  - A CommandList is plain recorded data. It can be filled on any thread, one thread per list, and holds no API
//    object. Constants are copied into the list when they are set.
//  - All state a draw needs is in the list or in an immutable object. A list starts from the default state, so lists
//    can be recorded independently and submitted in any chosen order.
//  - Draws and clears happen inside a pass. Copies and texture updates happen outside; recording one ends the pass.
//  - Every texture rests in the shader-read state (the back buffer in the present state) between passes and copies,
//    so a backend derives all barriers from one list alone, in any submission order.
//  - Only Device::submit and Device::present touch the immediate context. One thread calls them.
//  - Creating resources and state objects is allowed from any thread.
#pragma once
#include <iterator>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace bf2rhi {

enum class Format : uint8_t {
    Unknown, RGBA8, BGRA8, BGRX8, B5G6R5, BGR5A1, BGRA4, R8, RG8, A8, R16, RG16, RGBA16, R16F, RG16F, RGBA16F,
    R32F, RG32F, RGBA32F, RG8Snorm, RGBA8Snorm, BC1, BC2, BC3, D16, D24S8, D32F,
    // vertex attribute formats
    Float1, Float2, Float3, Float4, UByte4, UByte4N, Short2, Short4, Short2N, Short4N, BGRA8Vertex, Half2, Half4, UShort2N, UShort4N,
    // the depth of the world when it is reversed (Core/DepthMode.h), without a stencil and with one; last, for the archives of pipelines keep these numbers
    ReversedDepth, ReversedDepthStencil
};

enum class Stage : uint8_t { Vertex, Pixel };
enum class BufferKind : uint8_t { Vertex, Index, Constant };
enum class Topology : uint8_t { PointList, LineList, LineStrip, TriangleList, TriangleStrip };
enum class Compare : uint8_t { Never, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };
enum class StencilOp : uint8_t { Keep, Zero, Replace, IncrSat, DecrSat, Invert, Incr, Decr };
enum class Blend : uint8_t {
    Zero, One, SrcColor, InvSrcColor, SrcAlpha, InvSrcAlpha, DestAlpha, InvDestAlpha, DestColor, InvDestColor,
    SrcAlphaSat, Factor, InvFactor
};
enum class BlendOp : uint8_t { Add, Subtract, RevSubtract, Min, Max };
enum class Cull : uint8_t { None, Front, Back };
enum class Fill : uint8_t { Wireframe, Solid };
enum class Filter : uint8_t { Point, Linear, Anisotropic };
enum class Address : uint8_t { Wrap, Mirror, Clamp, Border, MirrorOnce };

struct RasterState {
    Cull cull = Cull::Back;          // clockwise triangles are front facing, as in D3D9's default
    Fill fill = Fill::Solid;
    bool scissor = false;
    // D3DRS_MULTISAMPLEANTIALIAS FALSE on a multisampled target: the pixel centre decides for every sample. Only in a pass without depth.
    bool pixelCentre = false;
    float depthBias = 0.0f, slopeBias = 0.0f; // D3D9 units: fraction of the depth range
};
struct StencilFace {
    StencilOp fail = StencilOp::Keep, depthFail = StencilOp::Keep, pass = StencilOp::Keep;
    Compare compare = Compare::Always;
};
struct DepthState {
    bool test = true, write = true;
    Compare compare = Compare::LessEqual;
    bool stencil = false;
    uint8_t readMask = 0xFF, writeMask = 0xFF;
    StencilFace front, back;
};
struct BlendState {
    bool enable = false;
    Blend src = Blend::One, dst = Blend::Zero, srcAlpha = Blend::One, dstAlpha = Blend::Zero;
    BlendOp op = BlendOp::Add, opAlpha = BlendOp::Add;
    uint8_t writeMask[4] = { 0xF, 0xF, 0xF, 0xF }; // bit 0 red .. bit 3 alpha, per render target
    bool alphaToCoverage = false;                  // coverage from the pixel shader's alpha (only meaningful on a multisampled target)
};
struct SamplerState {
    Filter min = Filter::Point, mag = Filter::Point, mip = Filter::Point;
    Address u = Address::Wrap, v = Address::Wrap, w = Address::Wrap;
    bool noMips = false;       // D3D9 MIPFILTER none
    bool compare = false;      // a comparison sampler: 1 where the reference is less than or equal to the texel
    uint8_t anisotropy = 1;
    float lodBias = 0.0f, minLod = 0.0f;
    float border[4] = { 0, 0, 0, 0 };
};

// Objects behind opaque, reference counted handles. Release by dropping the last reference; a command list keeps what
// it uses alive (a D3D12 backend additionally keeps them until the GPU fence of the frame passes).
// `id` is never reused, so caches can key on it.
struct Object {
    Object();
    virtual ~Object() = default;
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;
    const uint64_t id;
};
struct Buffer : Object { uint32_t size = 0; BufferKind kind = BufferKind::Vertex; bool dynamic = false; bool storage = false; };     // storage: Device::createStorage
// What a texture is for, declared at creation. Copying from and to it is always allowed.
enum : uint32_t { UsageSampled = 1, UsageRenderTarget = 2, UsageDepthStencil = 4, UsagePresent = 8 };

inline bool formatHasStencil(Format f) { return f == Format::D24S8 || f == Format::ReversedDepthStencil; }
inline bool formatIsReversedDepth(Format f) { return f == Format::ReversedDepth || f == Format::ReversedDepthStencil; }     // 1 at the eye
inline bool formatIsFloatDepth(Format f) { return f == Format::D32F || formatIsReversedDepth(f); }
// What the layer turns round for a pass or pipeline whose depth format is reversed, so that the game goes on giving the depths of Direct3D 9. Stencil
// compares are not depth compares: they stay.
inline Compare reverseDepthCompare(Compare c)
{
    switch (c) {
    case Compare::Less: return Compare::Greater;
    case Compare::LessEqual: return Compare::GreaterEqual;
    case Compare::Greater: return Compare::Less;
    case Compare::GreaterEqual: return Compare::LessEqual;
    default: return c;   // Never, Equal, NotEqual, Always
    }
}
inline Compare depthCompareFor(Compare c, Format depthFormat) { return formatIsReversedDepth(depthFormat) ? reverseDepthCompare(c) : c; }
inline float depthBiasSign(Format depthFormat) { return formatIsReversedDepth(depthFormat) ? -1.0f : 1.0f; }
inline float depthClearFor(float z, Format depthFormat) { return formatIsReversedDepth(depthFormat) ? 1.0f - z : z; }
// The constant bias of a reversed buffer. The one of the rasterizer counts in steps of the number it meets, in a buffer of floating point: next to nothing
// far away, where the depths are small and Direct3D 9 moves a road by metres. The range of the viewport moves every depth by the same amount instead:
// `shift` is what a bias towards the eye adds. A bias away from it, which no draw of the world has, is left to the rasterizer.
inline float depthShiftOf(float bias, Format depthFormat) { return formatIsReversedDepth(depthFormat) && bias < 0.0f ? (bias > -1.0f ? -bias : 1.0f) : 0.0f; }
inline float rasterBiasOf(float bias, Format depthFormat) { return depthShiftOf(bias, depthFormat) > 0.0f ? 0.0f : bias * depthBiasSign(depthFormat); }
inline void depthRangeFor(float& least, float& most, Format depthFormat, float shift)
{
    if (!formatIsReversedDepth(depthFormat)) return;
    const float low = 1.0f - most + shift, high = 1.0f - least + shift;
    least = low < 1.0f ? low : 1.0f;
    most = high < 1.0f ? high : 1.0f;
}

// D3D9 depth bias is a fraction of the depth range; D3D10+ counts the smallest step of the buffer: 2^16 (D16), 2^24 (D24), and for
// float depth 2^23 (the largest mantissa step below 1.0). [CHOSEN, not recovered] matches the D3D9 reference for fixed-point buffers.
inline float depthBiasScale(int depthFormatIsD16, int depthFormatIsFloat)
{
    return depthFormatIsD16 ? 65536.0f : depthFormatIsFloat ? 8388608.0f : 16777216.0f;
}
// Integer steps for the rasterizer state. A non-zero D3D9 bias never rounds to zero (the engine's -1e-5 on a 16-bit shadow map is
// less than one step; D3D9 hardware still applies a fraction, so round away from zero).
inline int depthBiasSteps(float bias, int isD16, int isFloat)
{
    const float steps = bias * depthBiasScale(isD16, isFloat);
    return static_cast<int>(steps < 0.0f ? -static_cast<int>(-steps + 0.999f) : static_cast<int>(steps + 0.999f));
}
struct Texture : Object {
    uint32_t width = 0, height = 0, depth = 1, levels = 1;
    Format format = Format::Unknown;
    bool cube = false;
    uint32_t usage = UsageSampled;
    uint32_t samples = 1; // multisampled render target or depth buffer (no mips, not sampled); copyTexture from it resolves
};
// The registers a shader reads, one bit per slot. A D3D12 backend builds its descriptor tables from this.
struct ShaderBindings {
    uint32_t constants = 0, textures = 0, samplers = 0;
    uint32_t constantSize[4] = { 0, 0, 0, 0 }; // bytes each constant buffer declares
};
struct Shader : Object {
    Stage stage = Stage::Vertex;
    ShaderBindings bindings;
    // Of a backend that makes whole pipelines (makesWholePipelines): the byte code, and a number for it that is the same in every session.
    std::vector<uint8_t> code;
    uint64_t content[2] = { 0, 0 };
};
using BufferRef = std::shared_ptr<Buffer>;
using TextureRef = std::shared_ptr<Texture>;
using ShaderRef = std::shared_ptr<Shader>;

struct VertexElement {
    const char* semantic;
    uint32_t semanticIndex, stream, offset;
    Format format;
    uint32_t instanceStep = 0;        // 0: one per vertex; n: the next one after n instances
};
struct PipelineDesc {
    ShaderRef vertex, pixel;          // pixel may be empty (depth only)
    std::vector<VertexElement> elements;
    RasterState raster;
    DepthState depth;
    BlendState blend;
    Topology topology = Topology::TriangleList;
    // formats of the pass the pipeline draws into
    Format colorFormats[4] = { Format::Unknown, Format::Unknown, Format::Unknown, Format::Unknown };
    Format depthFormat = Format::Unknown;
    uint32_t samples = 1;             // sample count of the pass the pipeline draws into
    uint32_t sampleMask = 0xFFFFFFFF; // which samples a draw writes
};
struct Pipeline : Object {
    Format colorFormats[4] = { Format::Unknown, Format::Unknown, Format::Unknown, Format::Unknown };
    Format depthFormat = Format::Unknown;
    uint32_t samples = 1;
    ShaderBindings vertexBindings, pixelBindings;
    std::atomic<bool> refused{ false };     // by the card, after createPipelineSoon: its draws are left out
};
enum class QueryKind : uint8_t { Occlusion, Event, Timestamp, TimestampDisjoint };
struct Query : Object { QueryKind kind = QueryKind::Event; };
using QueryRef = std::shared_ptr<Query>;
struct Sampler : Object {};
// [CHOSEN, not recovered] A program that the card runs without drawing (Direct3D 12): Device::createCompute, CommandList::dispatch. It reads one block of constants (b0) and textures (t0 to t3,
// with s0, the nearest texel, and s1, a mean of four, both clamped), and it reads and writes buffers of createStorage (u0 to u7, as RWByteAddressBuffer or RWStructuredBuffer).
struct Compute : Object {};
using PipelineRef = std::shared_ptr<Pipeline>;
using SamplerRef = std::shared_ptr<Sampler>;
using ComputeRef = std::shared_ptr<Compute>;
enum : uint32_t { MaxComputeWrites = 8, MaxComputeReads = 4 };
// What every shader of every draw may read beside its own textures (Direct3D 12, CommandList::share): buffers from t16 on, textures after them. Nothing of it is set for a draw.
enum : uint32_t { FirstShared = 16, MaxSharedBuffers = 3, MaxSharedTextures = 3 };

struct TextureDesc {
    uint32_t width = 1, height = 1, depth = 1, levels = 1;
    Format format = Format::RGBA8;
    bool cube = false;
    uint32_t usage = UsageSampled;
    uint32_t samples = 1; // 2..8: multisampled render target / depth buffer; a backend that cannot do it ignores this (see supportedSamples)
    bool light = false;   // BGRA8 with samples: copyTexture and readTexture put them together in the light that the numbers stand for (sRGB), not as numbers
    bool opaque = false;  // a target whose alpha is 1 whatever is drawn; it is cleared to 1 as well
};
struct Region { uint32_t level = 0, face = 0, x = 0, y = 0, z = 0, width = 0, height = 0, depth = 1; };
struct Viewport { float x = 0, y = 0, width = 0, height = 0, minDepth = 0, maxDepth = 1; };
struct Rect { int32_t left = 0, top = 0, right = 0, bottom = 0; };

enum : uint32_t { FramesInFlight = 2 };
enum : uint32_t { MaxTargets = 4, MaxStreams = 9, MaxTextures = 16, MaxConstantSlots = 4 };
enum : uint32_t { ClearColor = 1, ClearDepth = 2, ClearStencil = 4 };

enum class LoadOp : uint8_t { Load, Clear, DontCare };
enum class StoreOp : uint8_t { Store, DontCare };

struct PassColor {
    TextureRef texture; // may be empty
    uint32_t face = 0, level = 0;
    LoadOp load = LoadOp::Load;
    StoreOp store = StoreOp::Store;
    float clear[4] = { 0, 0, 0, 0 };
};
struct PassDesc {
    PassColor color[MaxTargets];
    uint32_t colorCount = 0;
    TextureRef depth; // may be empty
    LoadOp depthLoad = LoadOp::Load;
    StoreOp depthStore = StoreOp::Store;
    float clearDepth = 1.0f;
    uint8_t clearStencil = 0;
    // [CHOSEN, not recovered] Depth test only: the pass binds a read-only view of the depth texture (DX11 D3D11_DSV_READ_ONLY_DEPTH/STENCIL, DX12 DEPTH_READ state with a
    // read-only view), so the same texture may be read by a shader in this pass (soft particles). No depth/stencil writes, no depth clear. Only for a
    // single-sample depth texture created with both UsageDepthStencil and UsageSampled; a backend that cannot ignores it (the texture then reads as zero).
    bool depthReadOnly = false;
};

// The bytes of a command list. They grow without being filled first: a frame writes megabytes of them.
class CommandBytes {
public:
    CommandBytes() = default;
    CommandBytes(CommandBytes&& other) noexcept { swap(other); }
    CommandBytes& operator=(CommandBytes&& other) noexcept { swap(other); return *this; }
    size_t size() const { return size_; }
    bool empty() const { return !size_; }
    const uint8_t* data() const { return bytes_.get(); }
    const uint8_t& operator[](size_t i) const { return bytes_[i]; }
    size_t room() const { return room_; }
    // A frame writes a megabyte or two in several lists; one that has carried the textures of a level does not keep their place for long.
    void clear()
    {
        most_ = std::max(most_, size_);
        if (room_ > (16u << 20) || (++clears_ >= 64 && room_ > (1u << 20) && most_ < room_ / 4)) { bytes_.reset(); room_ = 0; }
        if (clears_ >= 64) { clears_ = 0; most_ = 0; }
        size_ = 0;
    }
    void swap(CommandBytes& other) noexcept
    {
        bytes_.swap(other.bytes_);
        std::swap(size_, other.size_);
        std::swap(room_, other.room_);
        std::swap(most_, other.most_);
        std::swap(clears_, other.clears_);
    }
    uint8_t* grow(size_t more)
    {
        if (size_ + more > room_) {
            const size_t room = std::max<size_t>(std::max<size_t>(2 * room_, size_ + more), 1u << 16);
            std::unique_ptr<uint8_t[]> larger(new uint8_t[room]);
            if (size_) std::memcpy(larger.get(), bytes_.get(), size_);
            bytes_.swap(larger);
            room_ = room;
        }
        uint8_t* const out = bytes_.get() + size_;
        size_ += more;
        return out;
    }
private:
    std::unique_ptr<uint8_t[]> bytes_;
    size_t size_ = 0, room_ = 0;
    size_t most_ = 0;           // the largest of the last lists,
    uint32_t clears_ = 0;       // and how many those are
};

class CommandList {
public:
    CommandList() = default;
    CommandList(const CommandList&) = delete;
    CommandList& operator=(const CommandList&) = delete;

    void reset();
    bool empty() const { return data_.empty(); }
    // Hands the recorded commands to another list in O(1) (the d9 layer's submit thread takes a frame this way).
    void swap(CommandList& other) { data_.swap(other.data_); objects_.swap(other.objects_); std::swap(inPass_, other.inPass_); std::swap(lastUse_, other.lastUse_); }
    // [CHOSEN, not recovered] A list that is submitted once: its references move to whoever keeps them until the card is done. Copies counted each of them up,
    // and down twice, on the thread that submits, while the one that records counts the same objects.
    void setLastUse(bool last) { lastUse_ = last; }
    bool lastUse() const { return lastUse_; }
    void keepObjects(std::vector<std::shared_ptr<Object>>& in) const
    {
        if (!lastUse_) { in.insert(in.end(), objects_.begin(), objects_.end()); return; }
        in.insert(in.end(), std::make_move_iterator(objects_.begin()), std::make_move_iterator(objects_.end()));
        objects_.clear();
    }

    // A pass binds its targets and ends an open pass. It clears the texture bindings; pipeline, buffers, samplers and
    // constants survive it.
    void beginPass(const PassDesc& pass);
    void endPass();
    bool inPass() const { return inPass_; }
    // [CHOSEN, not recovered] Splicing support for the d9 layer's deferred draws (BF2_DX_DEFER): the submit thread builds the final list from raw
    // byte ranges of the draw thread's list plus commands it records itself. The objects of the source list move over first, so every
    // object index in the copied bytes stays valid; the pass flag is set by the caller to what the draw thread recorded at that point.
    void takeObjects(CommandList& source) { objects_.swap(source.objects_); }
    // A list that continues another one in the same frame (BF2_DX_PARALLELX) shares its objects, so raw bytes copied from the draw thread's list stay valid.
    void copyObjects(const CommandList& source) { objects_ = source.objects_; }
    void appendBytes(const uint8_t* bytes, size_t size) { if (size) std::memcpy(data_.grow(size), bytes, size); }
    void setInPass(bool open) { inPass_ = open; }
    void setViewport(const Viewport& viewport);
    void setScissor(const Rect& rect);
    // Clears the targets of the pass completely, restricted by nothing.
    void clear(uint32_t flags, const float rgba[4], float depth, uint8_t stencil);
    void setPipeline(const PipelineRef& pipeline);
    void setStencilReference(uint8_t value);
    void setBlendFactor(const float rgba[4]);
    void setVertexBuffer(uint32_t stream, const BufferRef& buffer, uint32_t offset, uint32_t stride);
    void setIndexBuffer(const BufferRef& buffer, bool wide, uint32_t offset);
    void setConstants(Stage stage, uint32_t slot, const void* data, uint32_t size);
    void setTexture(Stage stage, uint32_t slot, const TextureRef& texture);
    void setSampler(Stage stage, uint32_t slot, const SamplerRef& sampler);
    void draw(uint32_t vertices, uint32_t firstVertex);
    void drawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex, uint32_t instances = 1);
    void updateBuffer(const BufferRef& buffer, uint32_t offset, const void* data, uint32_t size, bool discard);
    // The same, for data the caller makes: the place to write `size` bytes to, before the next command.
    uint8_t* updateBuffer(const BufferRef& buffer, uint32_t offset, uint32_t size, bool discard);
    void updateTexture(const TextureRef& texture, const Region& region, const void* data, uint32_t rowPitch,
                       uint32_t slicePitch, uint32_t size);
    uint8_t* updateTexture(const TextureRef& texture, const Region& region, uint32_t rowPitch, uint32_t slicePitch, uint32_t size);
    void copyTexture(const TextureRef& destination, const Region& to, const TextureRef& source, const Region& from);
    // Runs a program in groups. Outside a pass: it ends an open one. What comes after it sees what it has written. An empty texture reads as 0.
    void dispatch(const ComputeRef& program, const BufferRef (&writes)[MaxComputeWrites], const TextureRef (&reads)[MaxComputeReads], const void* constants, uint32_t size, const uint32_t (&groups)[3]);
    // From here on, in the lists that follow as well, until the next one. The caller keeps them alive; none is a buffer of zeros or a black texture. Outside a pass.
    void share(const BufferRef (&buffers)[MaxSharedBuffers], const TextureRef (&textures)[MaxSharedTextures]);
    // What a program has written becomes texels, row after row, `rowPitch` bytes apart (a multiple of 256; `offset` one of 512). Outside a pass. Not for Direct3D 11.
    void copyStorage(const TextureRef& destination, const Region& to, const BufferRef& source, uint32_t offset, uint32_t rowPitch);
    void beginQuery(const QueryRef& query); // not for Event and Timestamp
    void endQuery(const QueryRef& query);

    // Backend access.
    const CommandBytes& data() const { return data_; }
    const std::vector<std::shared_ptr<Object>>& objects() const { return objects_; }

private:
    template<class T> uint8_t* put(uint8_t op, const T& arguments, const void* payload = nullptr, uint32_t size = 0);     // where the payload lies
    int32_t keep(const std::shared_ptr<Object>& object);
    CommandBytes data_;
    mutable std::vector<std::shared_ptr<Object>> objects_;
    bool lastUse_ = false;
    bool inPass_ = false;
};

struct DeviceDesc {
    bool debugLayer = false;
    bool software = false; // WARP
    bool gpuValidation = false; // D3D12, with debugLayer
};

class Device {
public:
    virtual ~Device() = default;

    virtual BufferRef createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial) = 0;
    virtual TextureRef createTexture(const TextureDesc& desc) = 0;
    // Presented frames so far. A backend keeps FramesInFlight frames of transient data apart.
    virtual uint64_t frameNumber() const = 0;
    // The sample count a back buffer of `format` can really use: `requested` or the next lower supported one, 1 = none.
    virtual uint32_t supportedSamples(Format format, uint32_t requested) { (void)format; (void)requested; return 1; }
    virtual ShaderRef createShader(Stage stage, const void* bytecode, size_t size) = 0;
    virtual PipelineRef createPipeline(const PipelineDesc& desc) = 0;
    // The same, but the card's part of it may still be under way on another thread. Whoever replays a draw with it waits for it then, and leaves the draw out if
    // the card refuses it.
    virtual PipelineRef createPipelineSoon(const PipelineDesc& desc) { return createPipeline(desc); }
    virtual SamplerRef createSampler(const SamplerState& state) = 0;
    // Compute, and buffers of vertices that it writes. Nothing where the backend has none (Direct3D 11): the caller does without.
    virtual bool computes() const { return false; }
    virtual ComputeRef createCompute(const void* bytecode, size_t size) { (void)bytecode; (void)size; return nullptr; }
    virtual BufferRef createStorage(uint32_t size) { (void)size; return nullptr; }

    virtual void submit(const CommandList& list) = 0;
    // Several lists in order. A backend that records lists in parallel overrides it; the result is the same as submit() one by one.
    virtual void submitBatch(const CommandList* const* lists, size_t count) { for (size_t i = 0; i < count; ++i) submit(*lists[i]); }
    // The graphics card starts on what was submitted, without waiting for the end of the frame.
    // Not `now`: only when it would soon have nothing to do.
    virtual void start(bool now = true) { (void)now; }
    // submit() costs the thread that calls it all the work of the driver. The drivers of Direct3D 11 have a thread of their own for it.
    virtual bool worksInSubmit() const { return false; }
    // createPipeline compiles for the card, 5 to 150 ms the first time: worth making ahead (PipelineCache::open).
    virtual bool makesWholePipelines() const { return false; }
    // Lists the backend can record at the same time (0 = none): the caller sends batches only when this is above 0.
    virtual uint32_t parallelWorkers() const { return 0; }
    virtual QueryRef createQuery(QueryKind kind) = 0;
    // False while the result is not ready. Occlusion: uint64 samples. Event: int32 1. Timestamp: uint64.
    // TimestampDisjoint: { uint64 frequency; int32 disjoint; }. `flush` sends queued work to the GPU first.
    virtual bool queryData(const QueryRef& query, void* out, uint32_t size, bool flush) = 0;
    // [CHOSEN, not recovered] Lock-free answer for an Event query that the backend can give from an atomic number alone:
    // 1 = done, 0 = not done yet, -1 = this call cannot tell (use queryData). Callable from any thread.
    virtual int queryPoll(const QueryRef& query) { (void)query; return -1; }
    // The answer of queryData where it can be had from any thread and without waiting. False says nothing: ask queryData.
    virtual bool queryAnswer(const QueryRef& query, void* out, uint32_t size) { (void)query; (void)out; (void)size; return false; }
    // Blocks up to `milliseconds` until the Event query is done (an OS wait, no spinning). Callable from any thread; returns at once where unsupported.
    virtual void queryWait(const QueryRef& query, uint32_t milliseconds) { (void)query; (void)milliseconds; }
    // Waits for the GPU. `out` receives tightly packed rows.
    virtual bool readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out) = 0;
    virtual bool readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out) = 0;

    // The window's back buffer. resize() invalidates the returned texture.
    virtual TextureRef createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen) = 0;
    virtual TextureRef resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen) = 0;
    virtual bool present(uint32_t interval) = 0;
    // The swap chain was put into full screen and Windows has taken it out again: another program has the focus. Until it is created anew.
    virtual bool leftFullscreen() const { return false; }

    virtual const std::string& adapterName() const = 0;
    // [CHOSEN, not recovered] copyTexture can turn a multisampled depth buffer into one with a sample per pixel, the nearest.
    virtual bool resolvesDepth() const { return false; }
    // A shader reads the alpha of a TextureDesc::opaque image as 1, whatever lies in it. False: it has to be written there.
    virtual bool readsOpaque() const { return false; }
    // Bytes of the memory that carries data to the card. For the lines of a measure, between two submits.
    virtual size_t uploadMemory() const { return 0; }
    virtual std::string lastError() const = 0;
    // Messages of the debug layer since the last call (errors and warnings only).
    virtual std::vector<std::string> debugMessages() = 0;
};

std::unique_ptr<Device> createD3D11Device(const DeviceDesc& desc, std::string& error);
std::unique_ptr<Device> createD3D12Device(const DeviceDesc& desc, std::string& error);

} // namespace bf2rhi
