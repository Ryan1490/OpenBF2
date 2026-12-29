// [CHOSEN, not recovered] DX11 renderer: IDirect3D9 and IDirect3DDevice9 of the D3D9 shaped layer.
#pragma once
#include "D9Internal.h"
#include "../fx/Sm5Compiler.h"
#include "../rhi/RhiPipelineCache.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace bf2gfx11 { void closeLinksAhead(); }        // D9Effect.cpp: its threads end, before the device does

namespace bf2d9 {

// ------------------------------------------------------------------------------------------------ shaders

// `integer`: the vertex shader declares this input as int/uint (the nametag's int4 BLENDINDICES): D3D9 UBYTE4 data must then reach it as
// integers, not converted to floats.
struct InputElement { std::string semantic; uint32_t index; bool integer = false; };

// GetFunction of the shader interfaces: the D3D11 byte code.
inline HRESULT functionBytes(const bf2fx::Bytes& code, void* out, UINT* size)
{
    if (!size) return D3DERR_INVALIDCALL;
    if (!out) {
        *size = static_cast<UINT>(code.size());
        return D3D_OK;
    }
    if (*size < code.size()) return D3DERR_INVALIDCALL;
    std::memcpy(out, code.data(), code.size());
    return D3D_OK;
}

// Unique per object for the life of the process (a pointer can be reused after a delete, a serial never is).
inline uint64_t nextSerial() { static std::atomic<uint64_t> n{ 0 }; return ++n; }

// [CHOSEN, not recovered] BF2_DX_FRAMEMEM=1 (deferred draws only, off by default): effect constant blocks are packed into per-job memory and the draw packets point at
// them, instead of vector -> shader vector -> packet vector copies. See META/notes/graphics/dx12/frame-memory-design-2026-12-23.md for the lifetime rules.
// A FrameBlock lives in the arena of one job; `epoch` names that arena (Device::frameEpoch_ at the time it was written).
struct FrameBlock {
    const uint8_t* data = nullptr;
    uint32_t size = 0;                        // 0: no block (the shader's vector is the source)
    uint64_t epoch = 0;
};
// Bump memory in pages that never move: a pointer stays valid until reset(). Written by the draw thread only; read by the thread that consumes the job.
class FrameArena {
public:
    uint8_t* alloc(size_t bytes)
    {
        const size_t need = (bytes + 63) & ~size_t(63);
        while (cursor_ < pages_.size()) {
            Page& p = pages_[cursor_];
            if (p.size - p.used >= need) { uint8_t* r = p.base + p.used; p.used += need; return r; }
            ++cursor_;
        }
        Page p;
        p.size = need > kPage ? need : kPage;
        p.mem.reset(new uint8_t[p.size + 64]);
        p.base = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(p.mem.get()) + 63) & ~uintptr_t(63));
        p.used = need;
        pages_.push_back(std::move(p));
        cursor_ = pages_.size() - 1;
        return pages_.back().base;
    }
    // All pointers handed out so far become invalid. BF2_DX_FRAMEMEM_POISON=1 fills the memory with 0xDD first, so a late reader shows itself.
    void reset(bool poison)
    {
        for (Page& p : pages_) { if (poison) std::memset(p.base, 0xDD, p.used); p.used = 0; }
        cursor_ = 0;
    }
private:
    static const size_t kPage = size_t(256) * 1024;
    struct Page { std::unique_ptr<uint8_t[]> mem; uint8_t* base = nullptr; size_t size = 0, used = 0; };
    std::vector<Page> pages_;
    size_t cursor_ = 0;
};

class VertexShader final : public Com<Stub_IDirect3DVertexShader9, IDirect3DVertexShader9> {
public:
    const uint64_t serial = nextSerial();
    FrameBlock frameBlock;                    // BF2_DX_FRAMEMEM: the block the effect packed last (size 0: use `constants`)
    bf2fx::Bytes code;                        // DXBC
    bf2rhi::ShaderRef shader;
    std::vector<bf2gfx11::Varying> outputs;
    std::vector<InputElement> inputs;
    std::string layout;                       // identifies the output signature for pixel shader linking
    // Constant buffer filled by an effect. Without one the device registers are the buffer (register(cN) source).
    bool effectConstants = false;
    std::vector<uint8_t> constants;
    uint64_t constantsWritten = 0;            // nextSerial() of the last write to `constants`: the same number, the same bytes
    const void* directBy = nullptr;           // the plan of the pass whose parameters the engine writes into `constants` itself (EffectPlan.inc)
    std::vector<uint32_t> resultsMadeOf;      // the inputs of the preshader whose results stand in `constants`
    uint32_t constantSize = 0;
    HRESULT STDMETHODCALLTYPE GetFunction(void* out, UINT* size) override { return functionBytes(code, out, size); }
};

class PixelShader final : public Com<Stub_IDirect3DPixelShader9, IDirect3DPixelShader9> {
public:
    // The largest constant buffer of any link of this shader, 0 = not linked yet (written by the translating thread, read by the capturing thread).
    // captureDraw copies only that many device registers for a shader without an effect block. [CHOSEN, not recovered]
    std::atomic<uint32_t> linkedConstantMax{ 0 };
    FrameBlock frameBlock;                    // BF2_DX_FRAMEMEM: see VertexShader
    bf2fx::Bytes code;                        // DXBC as compiled
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    bool effectConstants = false;
    std::vector<uint8_t> constants;
    uint64_t constantsWritten = 0;            // nextSerial() of the last write to `constants`: the same number, the same bytes
    const void* directBy = nullptr;           // see VertexShader, both
    std::vector<uint32_t> resultsMadeOf;

    struct Linked {
        bf2rhi::ShaderRef shader;
        std::vector<std::pair<uint32_t, uint32_t>> slots; // (D3D9 stage, texture register)
        std::vector<bf2gfx11::StageSampler> samplers;     // by name, without those that compare
        uint32_t compareStages = 0;           // stages whose sampler compares a depth texture
        uint32_t constantSize = 0;
        bool usesDeviceRegisters = false;     // asm block: cbuffer bf2_c is c0..c7
        std::vector<uint32_t> usedRows;       // [CHOSEN, not recovered] rows of cb0 the pixel shader reads (bit per 16 bytes); filled with BF2_DX_ROWMASK=1
        bool rowsDynamic = false;             // a read with a run time index: all rows count
        bool writesDepth = false;
    };
    std::map<std::string, Linked> linked;     // vertex layout + post process
    // Last successful lookup of linked: the same vertex layout + alpha test + fog again costs one string compare, no key and no map search.
    std::string lastLayout;
    uint64_t lastVertex = 0;                 // serial of a vertex shader with that layout
    unsigned lastAlpha = 0, lastFog = 0, lastDepth = 0;
    bool lastTurned = false;
    // [CHOSEN, not recovered] The samplers of `code`, read once (samplersRead). Only the stages among them can ask for a version that compares.
    std::vector<bf2gfx11::StageSampler> samplers;
    uint32_t samplerStages = 0;
    bool samplersRead = false;
    bool writesDepth = false;                // read with them
    Linked* lastLinked = nullptr;
    HRESULT STDMETHODCALLTYPE GetFunction(void* out, UINT* size) override { return functionBytes(code, out, size); }
};
// Q1: the key of a device shader in the per-context constant blocks (the address of the shader object itself, the same where the effect packs and where D9Draw reads).
inline const void* shaderKey(IUnknown* object, bool vertex)
{
    return vertex ? static_cast<const void*>(static_cast<VertexShader*>(static_cast<IDirect3DVertexShader9*>(object)))
                  : static_cast<const void*>(static_cast<PixelShader*>(static_cast<IDirect3DPixelShader9*>(object)));
}

class VertexDeclaration final : public Com<Stub_IDirect3DVertexDeclaration9, IDirect3DVertexDeclaration9> {
public:
    const uint64_t serial = nextSerial();
    std::vector<D3DVERTEXELEMENT9> elements;  // without the end marker
    HRESULT STDMETHODCALLTYPE GetDeclaration(D3DVERTEXELEMENT9* out, UINT* count) override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    Device* device = nullptr;
};

class Query final : public Com<Stub_IDirect3DQuery9, IDirect3DQuery9> {
public:
    D3DQUERYTYPE type = D3DQUERYTYPE_EVENT;
    bf2rhi::QueryRef query;
    Device* device = nullptr;
    bool flushed = false;
    bool issued = false;      // once at least: a new one has its answer, nothing
    uint64_t endedIn = 0;     // Device::sentLists() at its end
    unsigned asked = 0;       // times it was asked for without D3DGETDATA_FLUSH and not answered
    unsigned polls = 0;   // of the last wait for an Event
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    D3DQUERYTYPE STDMETHODCALLTYPE GetType() override { return type; }
    DWORD STDMETHODCALLTYPE GetDataSize() override;
    HRESULT STDMETHODCALLTYPE Issue(DWORD flags) override;
    HRESULT STDMETHODCALLTYPE GetData(void* out, DWORD size, DWORD flags) override;
};

// ------------------------------------------------------------------------------------------------ state

enum : uint32_t { kStages = 20, kVertexStage0 = 16, kStreams = 8 };

struct State {
    DWORD render[256] = {};
    DWORD sampler[kStages][14] = {};          // [stage][0] is no D3DSAMP: 1 while the texture of the stage is a depth texture
    DWORD stage[8][33] = {};
    IDirect3DBaseTexture9* textures[kStages] = {};
    VertexBuffer* streams[kStreams] = {};
    UINT streamOffset[kStreams] = {}, streamStride[kStreams] = {};
    UINT streamFrequency[kStreams] = {};      // SetStreamSourceFreq; 0 stands for the default, 1
    IndexBuffer* indices = nullptr;
    VertexDeclaration* declaration = nullptr;
    DWORD fvf = 0;
    VertexShader* vertexShader = nullptr;
    PixelShader* pixelShader = nullptr;
    float vertexF[256][4] = {};
    float pixelF[224][4] = {};
    int vertexI[16][4] = {}, pixelI[16][4] = {};
    BOOL vertexB[16] = {}, pixelB[16] = {};
    D3DVIEWPORT9 viewport = {};
    RECT scissor = {};
    float clipPlane[6][4] = {};
    D3DMATERIAL9 material = {};
    std::map<DWORD, D3DMATRIX> transforms;
    std::map<DWORD, D3DLIGHT9> lights;
    std::map<DWORD, BOOL> lightEnabled;
};

// A state block holds either the whole state (D3DSBT_ALL) or the values set between Begin and EndStateBlock. The
// mask then has one byte for every byte of State; the three maps at its end are taken as whole objects.
class StateBlock final : public Com<Stub_IDirect3DStateBlock9, IDirect3DStateBlock9> {
public:
    StateBlock(Device* device);
    ~StateBlock() override;
    HRESULT STDMETHODCALLTYPE Capture() override;
    HRESULT STDMETHODCALLTYPE Apply() override;
    void record(State values, std::vector<uint8_t> mask);

private:
    void take(State& to, const State& from) const;

    Device* device_;
    State state_;
    std::vector<uint8_t> mask_; // empty: everything
};

// ------------------------------------------------------------------------------------------------ device

// Shaders the layer's D3DXCompileShader produced. CreateVertexShader/CreatePixelShader receive the same bytes.
void registerCompiled(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source);
bool findCompiled(const DWORD* function, bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource>& source);

class Direct3D final : public Com<Stub_IDirect3D9, IDirect3D9> {
public:
    UINT STDMETHODCALLTYPE GetAdapterCount() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER9* out) override;
    UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT adapter, D3DFORMAT format) override;
    HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* out) override;
    HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* out) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, BOOL) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE type,
                                                D3DFORMAT format) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE type,
                                                         DWORD* quality) override;
    HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) override;
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS9* out) override;
    HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT) override;
    HRESULT STDMETHODCALLTYPE CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD behavior,
                                           D3DPRESENT_PARAMETERS* parameters, IDirect3DDevice9** out) override;
    bool debugLayer = false, d3d12 = false, gpuValidation = false;
};

class SwapChain;

// [CHOSEN, not recovered] Deferred draws (BF2_DX_DEFER=1, needs and switches on the submit thread). The draw thread records a draw as a
// DrawPacket: a copy of everything the translation reads (render states, samplers, textures, constant blocks, vertex layout) plus the
// pointers of the two shaders, which it holds until the frame is done. The submit thread does the rest (pixel shader link, pipeline lookup,
// state, constants, textures) while it builds the list: the draw thread's own list holds only what depends on live data (vertex and index
// buffer binds, the draws themselves, buffer and texture updates, queries, copies). Items say where in that list the submit thread inserts
// what; see Device::expand.
struct DrawPacket {
    VertexShader* vs = nullptr;
    PixelShader* ps = nullptr;
    D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST;
    bf2gfx11::PostProcess post;
    uint32_t missing = 0;
    uint8_t x8Mask = 0;                       // bit i: colour target i is an X8R8G8B8 image
    std::vector<bf2rhi::VertexElement> elements;
    DWORD render[256];
    DWORD sampler[kStages][14];
    bf2rhi::TextureRef texture[kStages];      // empty when the stage has no GPU texture
    bool vertexStageBound[4] = {};            // vertex texture stages that have a texture bound at all
    D3DVIEWPORT9 viewport = {};
    RECT scissor = {};
    std::vector<uint8_t> vertexData;          // what goes to vertex constant slot 0
    std::vector<uint8_t> pixelEffect;         // the pixel shader's effect block (when it has one)
    const uint8_t* vertexBlock = nullptr;     // BF2_DX_FRAMEMEM: when set, the constants live in the job's arena and vertexData is not used
    uint32_t vertexBlockSize = 0;
    const uint8_t* pixelBlock = nullptr;      // likewise for pixelEffect
    uint32_t pixelBlockSize = 0;
    std::vector<uint8_t> pixelRegisters;      // the device registers c0.. the pixel shader may read
    bool pixelEffectBlock = false;
    // what the draw call bound and drew
    struct Stream { bf2rhi::BufferRef buffer; uint32_t offset = 0, stride = 0; bool set = false; };
    Stream stream[kStreams];
    bf2rhi::BufferRef indexBuffer;
    bool indexSet = false, indexWide = false, indexed = false;
    uint32_t indexOffset = 0, count = 0, first = 0;
    int32_t base = 0;
    uint32_t instances = 1;
    uint64_t layout = 0;                      // Device::ElementPlan::serial
    UINT frequency[kStreams] = {};
};
struct DeferredItem {
    enum Kind : uint8_t { Draw, Pass, Invalidate } kind = Draw;
    bool passOpenBefore = false;              // the draw thread's list had an open pass at this point
    bool inQuery = false;                     // a Begin/End query was open at this draw: BF2_DX_PARALLELX never splits it from its End (a query cannot cross lists)
    uint32_t offset = 0;                      // byte position in the draw thread's list
    uint32_t index = 0;                       // DrawPacket (Draw) or PassDesc (Pass)
};

class Device final : public Com<Stub_IDirect3DDevice9, IDirect3DDevice9> {
public:
    Device(Direct3D* parent, std::unique_ptr<bf2rhi::Device> gpu);
    // [CHOSEN, not recovered] M12c recording context (alternative B): a second Device that shares the owner's GPU backend, resources and D3D9 objects but
    // owns its own state, targets, list, items, packets and elision state. It records one engine list on a worker thread (beginChildFrame ... play ...
    // endChildFrame); the owner joins the finished recordings in slot order (joinChildren) and translates and submits them like any other job. It never
    // submits itself. Nothing creates one until the engine hook exists (BF2_DX_CONTEXTS, off by default); see META/notes/graphics/dx12/m12c-*.md.
    Device(Device& owner, uint32_t slot);
    ~Device() override;
    bool init(HWND window, D3DPRESENT_PARAMETERS& parameters);

    bf2rhi::Device& gpu() { return *gpuRef_; }
    // BF2_DX_FRAMEMEM: true when effect constants of this device are packed into the job's arena (deferred draws, not a recording context, switch on).
    bool frameMemOn() const { return frameMem_; }
    uint64_t frameEpoch() const { return frameEpoch_; }
    uint8_t* frameAlloc(size_t bytes) { return arena_->alloc(bytes); }
    // A block the effect may keep using at the next apply: written in this chunk or the one before.
    bool frameBlockFresh(const FrameBlock& b) const { return b.size != 0 && b.epoch + 1 >= frameEpoch_; }
    bool frameTakeBlock(const FrameBlock& b, const uint8_t*& ptr, uint32_t& size);
    // Submit thread (BF2_DX_ASYNCSUBMIT=1 turns it on): flush()/Present() hand the recorded list to it, so the draw thread does not
    // wait for the D3D11 replay and the swap chain present. Every use of the context from another thread goes through syncGpu()
    // (wait until the queue is empty) or gpuMutex() (one list at a time).
    void syncGpu();
    std::mutex& gpuMutex() { return gpuMutex_; }
    std::unique_lock<std::mutex> lockGpu();      // gpuMutex(), for the thread of the window: answers its messages while it waits
    bf2rhi::CommandList& commands() { return list_; }
    uint64_t sentLists() const { return sentLists_; }    // lists handed to the graphics card so far (draw thread)
    std::atomic<uint64_t> timestampRate{ 0 };            // how fast the card's clock runs, as of the last disjoint query that was answered
    // Whether the submit thread has come to the end of that list: before, an answer to a question in it belongs to an earlier one.
    bool deferredDraws() const { return deferred_; }
    bool listReplayed(uint64_t list) const { return !async_ || deferred_ || replayedLists_.load(std::memory_order_acquire) > list; }
    void sendEvent();
    void sendUploads();                          // after a texture was written into the list
    // The device whose list the calling thread records into: the context bound to this thread when it belongs to this device, else this device.
    // Resource objects (queries, buffer and texture uploads) hold the owner and write through active().
#if BF2_DX_CONTEXTS
    static Device* boundContext() { return t_context_; }
    ContextConstants* constantSlot(const void* shader) { return &constantSlots_[shader]; }
    ContextLocal* localSlot(const void* key) { return &locals_[key]; }
    uint64_t epoch() const { return epoch_; }
#else
    static Device* boundContext() { return nullptr; }
#endif
    // The effect block a draw of this device reads for a shader: a context's own, else the one inside the shader object (null: none, the device registers are the source).
    const std::vector<uint8_t>* effectBlock(const void* shader, bool held, const std::vector<uint8_t>& own) const {
#if BF2_DX_CONTEXTS
        if (owner_) { const auto it = constantSlots_.find(shader); if (it != constantSlots_.end() && it->second.held) return &it->second.bytes; }
#else
        (void)shader;
#endif
        return held ? &own : nullptr;
    }
    static void refuseInContext(const char* what);
    Device* ownerDevice() const { return owner_; }
    Device* home() { return owner_ ? owner_ : this; }   // what the objects a context creates call their device
#if !BF2_DX_CONTEXTS
    Device& active() { return *this; }
    uint32_t activeChildren() const { return 0; }
    void joinPending() {}
#else
    Device& active() { return (t_context_ && t_context_->owner_ == this) ? *t_context_ : *this; }
    static void bindContext(Device* context);   // this thread records into `context` (null: back to the main device)
    Device* context(uint32_t slot);             // the recording context of a slot, created at first use (owner thread)
    void beginChildFrame(bool ordered = false);                     // owner thread: the context starts from a copy of the owner's state and targets
    void endChildFrame();                       // worker thread: the recording becomes a job waiting for joinChildren
    // Owner thread, never under a device lock: waits for every active context (slot order = the order of the engine's play sites) and queues their jobs
    // for translation and submission. flushOwnerFirst: what the owner has recorded so far goes first (a list that plays in the middle of the owner's
    // draws, such as sky or decals); false: the contexts come before the owner's draws of this chunk (shadows, which play first). The owner's next
    // draws open a new pass (the chunk hand-off of BF2_DX_CHUNK does the same). Returns the number of jobs queued.
    uint32_t joinChildren(bool flushOwnerFirst);
    // Owner thread: how many contexts have started and are not joined yet. While it is above 0 the owner hands nothing to the submit thread (no chunk
    // hand-off); flush, syncGpu, Present and Reset join first, outside every device lock. ownerIdle(): the owner has recorded nothing since its last hand-off.
    uint32_t activeChildren() const { return activeChildren_.load(std::memory_order_acquire); }
    void joinPending();
    bool ownerIdle();
    // Owner thread, before a context opens while the owner has recorded draws: the contexts that are still open go first, then what the owner has recorded so
    // goes to the submit thread as a job of its own. False when the owner has no submit thread (a context only works with one).
    bool sealForContext();
    void releaseForReset();                     // context (owner thread, no worker active): drop targets, bound objects and the recording, so a reset can free the back buffer (audit G)
#endif
    bool resetting() const { return resetting_.load(std::memory_order_acquire); }   // owner: a Reset is running, no context may open
    uint32_t recordedPackets() const { return packetCount_; }   // [TEMP] counter for the per-list log
    void flush(); // sends the recorded commands to the GPU

    // For the effect layer: bind shaders and their constant blocks. Whoever writes to it says so to noteAll(), or to the bit of what it writes (changed_).
    State state;
    void noteAll()
    {
        changed_ = ChangedAll;
        changedTextures_ = changedStreams_ = ~0u;
        dynamicStreams_ = 0;
        for (uint32_t i = 0; i < kStreams; ++i) if (state.streams[i] && state.streams[i]->data.dynamic()) dynamicStreams_ |= 1u << i;
    }

    // Setters call this so that a state block being recorded knows what it holds.
    template<class T> void touch(const T& field)
    {
        if (recording_.empty()) return;
        const size_t at = reinterpret_cast<const uint8_t*>(&field) - reinterpret_cast<const uint8_t*>(&state);
        std::memset(recording_.data() + at, 1, sizeof field);
    }
    HRESULT STDMETHODCALLTYPE BeginStateBlock() override;
    HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9** out) override;

    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override;
    UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return 0xFFF00000u; }
    HRESULT STDMETHODCALLTYPE EvictManagedResources() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9** out) override;
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9* out) override { return parent_->GetDeviceCaps(0, D3DDEVTYPE_HAL, out); }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT, D3DDISPLAYMODE* out) override;
    HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out) override;
    HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT, UINT, IDirect3DSurface9*) override { return D3D_OK; }
    void STDMETHODCALLTYPE SetCursorPosition(int, int, DWORD) override {}
    BOOL STDMETHODCALLTYPE ShowCursor(BOOL show) override;
    HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain9**) override;
    HRESULT STDMETHODCALLTYPE GetSwapChain(UINT index, IDirect3DSwapChain9** out) override;
    UINT STDMETHODCALLTYPE GetNumberOfSwapChains() override { return 1; }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* parameters) override;
    HRESULT STDMETHODCALLTYPE Present(const RECT*, const RECT*, HWND, const RGNDATA*) override;
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out) override;
    HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT, D3DRASTER_STATUS* out) override;
    void STDMETHODCALLTYPE SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP*) override;
    void STDMETHODCALLTYPE GetGammaRamp(UINT, D3DGAMMARAMP* out) override;

    HRESULT STDMETHODCALLTYPE CreateTexture(UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT, UINT, D3DFORMAT, D3DPOOL, IDirect3DSurface9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const POINT*) override;
    HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9*, IDirect3DBaseTexture9*) override;
    HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9*, IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT, IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const RECT*, D3DTEXTUREFILTERTYPE) override;
    HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9*, const RECT*, D3DCOLOR) override;

    HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD, IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD, IDirect3DSurface9**) override;
    HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9**) override;
    HRESULT STDMETHODCALLTYPE BeginScene() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE EndScene() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE Clear(DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD) override;
    HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX*) override;
    HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE, D3DMATRIX*) override;
    HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9*) override;
    HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9*) override;
    HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9* m) override { if (m) { touch(state.material); state.material = *m; } return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9* m) override { if (m) *m = state.material; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetLight(DWORD i, const D3DLIGHT9* l) override { if (l) { touch(state.lights); state.lights[i] = *l; } return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetLight(DWORD i, D3DLIGHT9* l) override { if (l) *l = state.lights[i]; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE LightEnable(DWORD i, BOOL on) override { touch(state.lightEnabled); state.lightEnabled[i] = on; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD i, BOOL* on) override { if (on) *on = state.lightEnabled[i]; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD, const float*) override;
    HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD, float*) override;
    HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE, DWORD) override;
    HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE, DWORD*) override;
    HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE, IDirect3DStateBlock9**) override;
    HRESULT STDMETHODCALLTYPE GetTexture(DWORD, IDirect3DBaseTexture9**) override;
    HRESULT STDMETHODCALLTYPE SetTexture(DWORD, IDirect3DBaseTexture9*) override;
    HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD*) override;
    HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) override;
    HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD*) override;
    HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD) override;
    HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD* passes) override { if (passes) *passes = 1; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT*) override;
    HRESULT STDMETHODCALLTYPE GetScissorRect(RECT*) override;
    HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL) override { return D3D_OK; }
    BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override { return FALSE; }
    HRESULT STDMETHODCALLTYPE SetNPatchMode(float) override { return D3D_OK; }
    float STDMETHODCALLTYPE GetNPatchMode() override { return 0.0f; }
    HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT) override;
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT) override;
    HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE, UINT, const void*, UINT) override;
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT) override;
    HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(const D3DVERTEXELEMENT9*, IDirect3DVertexDeclaration9**) override;
    HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9*) override;
    HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9**) override;
    HRESULT STDMETHODCALLTYPE SetFVF(DWORD) override;
    HRESULT STDMETHODCALLTYPE GetFVF(DWORD* out) override { if (out) *out = state.fvf; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD*, IDirect3DVertexShader9**) override;
    HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9*) override;
    HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9**) override;
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT, const float*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT, float*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT, const int*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT, int*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT, const BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT, BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetStreamSource(UINT, IDirect3DVertexBuffer9*, UINT, UINT) override;
    HRESULT STDMETHODCALLTYPE GetStreamSource(UINT, IDirect3DVertexBuffer9**, UINT*, UINT*) override;
    HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT, UINT setting) override;
    HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT, UINT* setting) override;
    HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9*) override;
    HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9**) override;
    HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD*, IDirect3DPixelShader9**) override;
    HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9*) override;
    HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9**) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT, const float*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT, float*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT, const int*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT, int*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT, const BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT, BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE, IDirect3DQuery9**) override;

    // Shaders from DXBC the layer's compiler made. `source` is needed for pixel shaders to be linked.
    VertexShader* createVertex(const bf2fx::Bytes& code);
    PixelShader* createPixel(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source);

private:
    Device* owner_ = nullptr;                   // set on a recording context
    uint32_t slot_ = 0;
#if BF2_DX_CONTEXTS
    static thread_local Device* t_context_;     // the context this thread records into
#endif
    std::vector<std::unique_ptr<Device>> contexts_;   // by slot (owner)
    DeviceLock lock_;                           // the lock of this context's thread (see deviceMutex)
    std::mutex childMutex_;                     // context: guards finished_/childDone_/childActive_
    std::condition_variable childCv_;
    bool childActive_ = false, childDone_ = false;
    std::atomic<uint32_t> activeChildren_{ 0 };   // owner: contexts started and not yet joined
    std::atomic<bool> resetting_{ false };
    struct Job;
    std::unordered_map<const void*, ContextConstants> constantSlots_;   // context: the effect constant blocks of this recording (Q1)
    std::unordered_map<const void*, ContextLocal> locals_;   // context: effect state instances of this recording (Q1 step 3)
    uint64_t epoch_ = 0;   // context: the epoch number of its open (set on the owner thread)
    Job* placeholder_ = nullptr;                // context, ordered: its reserved job in the owner's queue_
    unsigned pendingJobs_ = 0;                  // owner: reserved jobs not filled yet (queueMutex_); they do not count against the queue limit
    bool ordered_ = false;                      // owner: the open contexts reserve their place (the seal does not wait for them)
    uint32_t creatingSamples_ = 1;   // sample count for the render target / depth images created now
    struct Target { ImageRef image; uint32_t face = 0, level = 0; Surface* surface = nullptr; };
    Surface* standaloneSurface(UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool);
    Surface* sampledSurface(UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DMULTISAMPLE_TYPE type);
    ImageRef createImage(UINT width, UINT height, UINT depth, UINT faces, UINT levels, DWORD usage, D3DFORMAT format,
                         D3DPOOL pool);
    void setTarget(Target& target, IDirect3DSurface9* surface);
    void defaults();
    bool prepareDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, DWORD fvf);
    // [CHOSEN, not recovered] What has changed since prepareDraw last worked out a whole draw. Most draws of a frame differ from the one before by constants,
    // textures and buffers alone: with no bit of changed_ set, the shaders, the pass, the pipeline and the layout of the vertices still stand, and only
    // the textures, samplers and streams of the masks are looked at. Every setter that changes a value notes it here; whatever writes state into the list behind
    // the draws goes through resetEmitted(), which notes everything. BF2_DX_NOKEPT=1 works out every draw as before.
    enum : uint32_t { ChangedStates = 1, ChangedShaders = 2, ChangedInput = 4, ChangedTargets = 8, ChangedView = 16, ChangedList = 32, ChangedAll = 63 };
    uint32_t changed_ = ChangedAll;
    uint32_t changedTextures_ = ~0u;                    // by stage: the texture or a state of its sampler
    uint32_t changedStreams_ = ~0u;                     // by stream
    struct Kept {
        VertexShader* vs = nullptr;                     // those of the draw, the ones the layer makes for a missing one included
        PixelShader* ps = nullptr;
        PixelShader::Linked* linked = nullptr;
        VertexDeclaration* declaration = nullptr;
        D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST;
        bool passReadsTextures = false;                 // whether the pass is read-only for its depth hangs on the textures (drawPass)
        uint32_t converted = 0;                         // streams with elements the layer converts: looked at in every draw
    } kept_;
    void emitDrawConstants(VertexShader* vs, PixelShader* ps, const PixelShader::Linked* linked);
    void emitVertexTarget(const VertexShader& vs, const bf2rhi::PassDesc& pass);
    void emitDrawTextures(const PixelShader::Linked* linked, uint32_t stages, const bf2rhi::PassDesc& pass);
    void bindStreams();
    // Before a draw: the written bytes it reads of its dynamic buffers go into the list. `first` and `count`: its vertices, `count` 0 for all of them.
    void sendStreams(uint32_t first, uint32_t count);
    void sendIndices(uint32_t first, uint32_t count);
    void sendWritten(BufferData& data, size_t from, size_t to);
public:
    // [CHOSEN, not recovered] A buffer that is not dynamic: what is written to it goes to the card before the draws of the list being recorded, together with
    // what was written to the others. In the list itself the copy ended the pass, and Direct3D 12 draws nothing outside a pass: a mesh was missing from the
    // image in which its vertices were converted. When a draw of this list has read the buffer already, the copy stays in the list, and in the middle of a
    // draw (`inDraw`) the buffer is replaced by another one.
    void sendEarly(BufferData& data, uint32_t from, uint32_t size, bool inDraw);
    void streamsWritten() { changedStreams_ = ~0u; }
private:
    const bf2rhi::BufferRef& readyBuffer(BufferData& data);     // for the next draw of this list
    bf2rhi::CommandList early_;
    bf2rhi::CommandList& beforeDraws();                         // early_, or the list itself with BF2_DX_NOEARLY=1
    void sendEarlyList();                                       // when it is long: a view that jumps writes tens of megabytes of grass and trees
    uint32_t dynamicStreams_ = 0;                       // a bit per stream with a dynamic buffer
    bool msaaMismatch(const char* what);   // a colour target and the depth buffer with different sample counts (D3D9 refuses the draw/clear)
    VertexDeclaration* declarationForFvf(DWORD fvf);
    const bf2rhi::SamplerRef& samplerFor(const DWORD (&s)[14]);
    PixelShader::Linked* linkPixel(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post);
    VertexShader* fixedVertex(const VertexDeclaration& declaration);
    PixelShader* fixedPixel();
    bf2rhi::BufferRef scratch(bf2rhi::BufferKind kind, const void* data, uint32_t size, uint32_t& offset);
    bf2rhi::BufferRef scratch(bf2rhi::BufferKind kind, uint32_t size, uint32_t& offset, uint8_t*& to);      // `to`: where the caller writes them
    // integer vertex elements of the draw being prepared: where they are read and where the float copy goes
    struct ConvertedElement { uint32_t source, target; BYTE type; };
    const std::vector<ConvertedElement>* converted_ = nothingConverted_;    // kStreams of them: those of the plan of the draw
    uint32_t convertedStride_[kStreams] = {};
    uint64_t planSerial_ = 0;                // of the plan of the draw being prepared
    // The vertex input layout of a draw depends only on the vertex shader, the declaration and the stream strides: built once.
    struct ElementPlan {
        uint64_t serial = nextSerial();       // follows the plan when it is moved into elementPlans_
        std::vector<bf2rhi::VertexElement> elements;
        uint32_t missing = 0;
        uint32_t extra[kStreams] = {};
        std::vector<ConvertedElement> converted[kStreams];
        uint32_t convertedStreams = 0;        // a bit per stream that has some
    };
    std::unordered_map<std::string, ElementPlan> elementPlans_;
    struct PlanKey { uint64_t vertex, declaration; UINT stride[kStreams]; };
    PlanKey lastPlanKey_ = {};            // planFor: the last hit (draw thread only); lastPlan_ = null after elementPlans_.clear()
    const ElementPlan* lastPlan_ = nullptr;
    std::vector<ConvertedElement> nothingConverted_[kStreams];
    void bindVertexStream(uint32_t stream);
    bool bindRangedStream(uint32_t firstVertex, uint32_t vertexCount, uint32_t& shift);
    void convertStream(uint32_t stream, size_t first, size_t count, uint8_t* out);
    bool blit(const ImageRef& from, uint32_t fromSub, const RECT& fromRect, Target& to, const RECT& toRect, bool linear);

    std::vector<uint8_t> recording_; // empty: no state block is being recorded
    std::unique_ptr<State> beforeRecording_;
    Direct3D* parent_;
    std::unique_ptr<bf2rhi::Device> gpu_;   // owned by the main device only
    bf2rhi::Device* gpuRef_ = nullptr;      // the GPU backend: gpu_.get() on the main device, the owner's on a recording context
    bf2rhi::CommandList list_;
    // [CHOSEN, not recovered] What prepareDraw has already put into list_ since the list started. A list starts from the default state; a pass
    // keeps pipeline, constants, samplers and the rest and clears only the texture bindings (rhi/Rhi.h). A draw therefore emits only what
    // differs from the last one, which shortens the recording on the draw thread and the replay on the submit thread. BF2_DX_NOELIDE=1 emits
    // everything for every draw as before. Every place that starts a list or writes state into list_ itself calls resetEmitted().
    struct Emitted {
        bool pipeline = false, stencil = false, blendFactor = false, viewport = false, scissor = false;
        bf2rhi::PipelineRef pipelineRef;
        uint8_t stencilRef = 0;
        float factor[4] = {};
        bf2rhi::Viewport viewportValue;
        bf2rhi::Rect scissorValue;
        std::vector<uint8_t> constants[2][bf2rhi::MaxConstantSlots];
        bool constantsSet[2][bf2rhi::MaxConstantSlots] = {};
        // The buffers that are bound: kStreams, the one for missing elements after them. The list keeps them alive, so an address stands for one buffer.
        struct Bound { const bf2rhi::Buffer* buffer = nullptr; uint32_t offset = 0, stride = 0; bool set = false; };
        Bound streams[kStreams + 1], indices;
        uint64_t constantsWritten[2] = {};       // slot 0: the block of an effect that was sent last (0: other bytes), whose bytes are not kept here
        bf2rhi::TextureRef textures[2][bf2rhi::MaxTextures];
        bool texturesSet[2][bf2rhi::MaxTextures] = {};
        bf2rhi::SamplerRef samplers[2][bf2rhi::MaxTextures];
        bool samplersSet[2][bf2rhi::MaxTextures] = {};
    } emitted_;
    void resetEmitted();          // the list is new or something else wrote state into it
    void resetEmittedTextures();  // a pass began: the texture bindings are gone
    bool elide_ = true;
    void emitPipeline(const bf2rhi::PipelineRef& pipeline);
    void emitStencilReference(uint8_t value);
    void emitBlendFactor(const float rgba[4]);
    void emitViewport(const bf2rhi::Viewport& viewport);
    void emitScissor(const bf2rhi::Rect& rect);
    void emitConstants(bf2rhi::Stage stage, uint32_t slot, const void* data, uint32_t size);
    void emitEffectBlock(bf2rhi::Stage stage, const std::vector<uint8_t>& block, uint64_t written);
    void emitTexture(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::TextureRef& texture);
    void emitSampler(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::SamplerRef& sampler);
    struct Job {
        bool pending = false;                 // ordered contexts: the place of a context recording that has not ended; nothing behind it is taken until it is filled (queueMutex_)
        bool expandedDone = false;            // Q9: the recording thread of a context translated the job already (job.expanded is final); expand() leaves it alone
        bf2rhi::CommandList early;            // buffers written, before the draws
        bf2rhi::CommandList list;             // what the draw thread recorded
        bool present = false;
        bool now = true;
        bool draws = false;                   // a list of its own number (sentLists_), not only buffers
        uint32_t interval = 0;
        // deferred draws
        std::vector<DeferredItem> items;
        std::vector<bf2rhi::PassDesc> passes;
        std::unique_ptr<FrameArena> arena;    // BF2_DX_FRAMEMEM: the constant blocks the packets of this job point at
        std::vector<DrawPacket> packets;      // the first packetCount are in use; the elements are reused
        size_t packetCount = 0;
        std::vector<Held*> held;              // dropped by the draw thread once the job is done
        bf2rhi::CommandList expanded;         // list + translation, built by the submit thread
        std::vector<std::unique_ptr<bf2rhi::CommandList>> parts;   // BF2_DX_PARALLELX: lists that follow `expanded`, replayed in order
    };
    // Deferred draw state. The draw thread owns items_/passes_/packets_/held_ until enqueue() hands them to a job. emitted_, xlPass_,
    // pipelines_ and samplers_ belong to whoever translates: the submit thread when deferred_, else the draw thread.
    bool deferred_ = false;
    // [CHOSEN, not recovered] BF2_DX_SPLIT=1 (implies BF2_DX_DEFER): two submit stages. The translate thread expands a job (queue_ -> ready_), the
    // submit thread records it into the graphics API and presents (ready_ -> GPU). ready_ holds at most two jobs; the frame-ahead limit still
    // counts frames over both stages, so the delay is the same as with one thread.
    bool split_ = false;
    bool translateBusy_ = false, translateDone_ = false;   // translateDone_: the translate thread has left; the submit thread may then leave once ready_ is empty
    std::deque<std::unique_ptr<Job>> ready_;
    std::thread translateThread_;
    void translateMain();
    std::atomic<unsigned long long> translateTicks_{ 0 };   // time the translate thread spent expanding since the last perf line
    std::vector<DeferredItem> items_;
    std::vector<bf2rhi::PassDesc> passes_;
    std::vector<DrawPacket> packets_;
    size_t packetCount_ = 0;
    std::vector<Held*> held_;
    std::unique_ptr<Job> finished_;            // context: the finished recording, taken by joinChildren
    bf2rhi::PassDesc xlPass_;                 // pass of the translated list
    bf2rhi::CommandList* emitList_ = &list_;  // where emit*() writes
    // BF2_DX_PARALLELX: a worker translating a range of draws uses its own emitted state, pass and list (thread-local override).
    struct TranslateScope { Emitted* emitted; bf2rhi::PassDesc* pass; bf2rhi::CommandList* list; };
    static thread_local TranslateScope* scope_;
    static bool scopes_;                      // one was set in this run: without, the variable of the thread is not looked up for every state
    // The look at the variable of the thread is a call of its own: with it in them the two were not inlined, a dozen times for each draw.
    Emitted& em() { return scopes_ ? scopedEmitted() : emitted_; }
    bf2rhi::CommandList& el() { return scopes_ ? scopedList() : *emitList_; }
    Emitted& scopedEmitted();
    bf2rhi::CommandList& scopedList();
    bf2rhi::PassDesc& xp() { return scopes_ && scope_ ? *scope_->pass : xlPass_; }
    uint32_t queriesOpen_ = 0;                // draw thread: Begin issued without End
  public:
    void noteQuery(bool begin) { if (begin) ++queriesOpen_; else if (queriesOpen_) --queriesOpen_; }
  private:
    uint32_t xWorkers_ = 0, xMinDraws_ = 128;   // BF2_DX_PARALLELX=<2..4>, BF2_DX_PARALLELX_MIN=<draws per worker>
    std::atomic<bool> xActive_{ false };
    bool xAlways_ = false;   // Q9: xActive_ stays true
    std::mutex translateMutex_;
    bf2rhi::SamplerRef samplerShared(uint32_t stage, const DWORD (&s)[14]);
    bf2rhi::CommandList* translateRun(Job& job, size_t first, size_t last, bf2rhi::CommandList* out);
    std::mutex pipelineMutex_;                // pipelines_ is used by the translation and by blit()
    bool captureDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, VertexShader* vs, PixelShader* ps, const bf2gfx11::PostProcess& post);
    bool translateDraw(const DrawPacket& packet, bf2rhi::CommandList& out);
    void expand(Job& job, bool standalone = false);
    // [CHOSEN, not recovered] Q9 (BF2_DX_CTXEXPAND=1): called on the thread that recorded a context, as owner_->expandStandalone(job): translates the job into job.expanded with an own emitted state, pass and
    // list (the TranslateScope of the PARALLELX workers), starting from a full state as every expand() does. The owner and the translate thread then only play it. Needs xActive_ (the shared caches lock).
    void expandStandalone(Job& job);
    void setEmitList(bf2rhi::CommandList* list) { if (scope_) scope_->list = list; else emitList_ = list; }
    void invalidateEmitted();                 // raw commands changed state behind the translation's back
    DrawPacket* pending_ = nullptr;           // the packet prepareDraw has filled and finishDraw has not queued yet (draw thread)
    void bindStreamBuffer(uint32_t stream, const bf2rhi::BufferRef& buffer, uint32_t offset, uint32_t stride);
    void bindIndexBuffer(const bf2rhi::BufferRef& buffer, bool wide, uint32_t offset);
    void drawArrays(uint32_t vertices, uint32_t first);
    void drawIndexedList(uint32_t indices, uint32_t first, int32_t base, uint32_t instances = 1);
    uint32_t instanceCount() const;
    // [CHOSEN, not recovered] Everything the pipeline of a draw is made from, without gaps between the members. Draws with the same bytes
    // here take the pipeline from pipelineSlots_, without the full description that a search in pipelines_ needs.
    struct PipelineInputs {
        uint64_t vertex, pixel, layout;       // ids and serials, never given to another object
        UINT frequency[kStreams];
        DWORD render[36];                     // those of kPipelineStates (D9Draw.cpp)
        uint32_t color[4], depth, samples, type, x8Mask;
    };
    static_assert(sizeof(PipelineInputs) == 3 * 8 + (kStreams + 36 + 8) * 4, "compared as bytes");
    struct PipelineSlot { PipelineInputs in; bf2rhi::PipelineRef pipeline; };
    const bf2rhi::PipelineRef& drawPipeline(const DWORD (&rs)[256], const bf2rhi::PassDesc& pass, D3DPRIMITIVETYPE type, const VertexShader& vs,
                                            const PixelShader::Linked& linked, uint64_t layout, const std::vector<bf2rhi::VertexElement>& elements,
                                            const UINT (&frequency)[kStreams], uint32_t x8Mask);
    uint32_t targetsWithoutAlpha() const;     // a bit per X8R8G8B8 target
    static bool alphaCovers(const DWORD (&rs)[256], const bf2rhi::PassDesc& pass);     // the alpha test of this draw is made into coverage
    void finishDraw();
    void pixelProbe();
    const ElementPlan& planFor(VertexShader& vs, const VertexDeclaration& declaration);
    ElementPlan scratchPlan_;
    struct SamplerSlot;
    bf2rhi::SamplerRef samplerCached(uint32_t stage, const DWORD (&s)[14]);
    const bf2rhi::SamplerRef& samplerBuild(const DWORD (&s)[14], SamplerSlot* slotCache);
    PixelShader::Linked* linkPixelUnlocked(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post);

    void enqueue(bool present, uint32_t interval, bool now = true);     // `now`: the card has to begin with it, someone waits for it
    void dumpFrameIfAsked();
    std::string queueState() const;
    void submitMain();
    std::mutex gpuMutex_;                 // held by whoever uses the device context
    std::mutex queueMutex_;
    std::condition_variable queueCv_;
    std::deque<std::unique_ptr<Job>> queue_;
    std::vector<std::unique_ptr<Job>> free_;
    size_t unusedJobs_ = SIZE_MAX;                    // the fewest there were in free_ over the last unusedFor_ frames: those at its bottom were not needed
    unsigned unusedFor_ = 0;
    // BF2_DX_FRAMEMEM (see frame-memory-design-2026-12-23.md). Draw thread only. arena_ takes the blocks of the chunk being recorded; enqueue() moves it into the job. A finished
    // job's arena waits two more enqueues in limbo_ before it is reset, because a shader may still hold a block of the previous chunks (the effect re-packs a block older than one chunk).
    bool frameMem_ = false;
    bool frameMemPoison_ = false;
    uint64_t frameEpoch_ = 1;
    uint64_t sentLists_ = 0;
    std::atomic<uint64_t> replayedLists_{ 0 };
    // [CHOSEN, not recovered] The graphics card gets a frame in parts while the rest of it is being recorded, as the drivers of Direct3D 9 hand it on by themselves.
    // In one piece at Present the card began when the processor had finished, and the engine, which waits for the card at the end of a frame, waited for
    // all of its work. A part ends where the target changes, after a third of aheadDraws_, or after aheadDraws_. BF2_DX_AHEAD=<draws>, 0 = in one piece.
    // With Direct3D 12 the submit thread takes the parts (async_), as such a driver would.
    uint32_t aheadDraws_ = 150, drawsSinceSent_ = 0;
    void sendAhead(uint32_t atLeast);
    std::unique_ptr<FrameArena> arena_;
    std::deque<std::unique_ptr<FrameArena>> limbo_, spare_;
    std::thread submitThread_;
    bool submitStop_ = false, submitBusy_ = false, async_ = false;
    // [CHOSEN, not recovered] Chunked hand-off (BF2_DX_CHUNK=<draws>, needs the submit thread, which it switches on): a list is
    // sent to the submit thread every <draws> draws, so the replay runs while the draw thread records the rest of the frame.
    // Off by default. A chunk ends at a draw boundary; the next chunk starts with a new pass (usePass sees no open pass).
    uint32_t chunkDraws_ = 0, chunkCount_ = 0;
    // [CHOSEN, not recovered] Run-ahead limit in FRAMES (BF2_DX_FRAMEAHEAD=1..3, default 1): the draw thread may hand over the end of frame N
    // only when at most (limit - 1) earlier frames are still queued, so it is at most `limit` frames ahead of the submit thread (input delay).
    uint32_t frameAhead_ = 1;
    unsigned framesQueued_ = 0;                       // frames handed over and not yet presented; guarded by queueMutex_
    unsigned long long queuedSum_ = 0, queuedSamples_ = 0;   // measured at Present on the draw thread: frames still queued before the wait
    unsigned queuedMax_ = 0;
    unsigned long long stallTicks_ = 0;               // draw thread: time spent waiting inside enqueue() for the submit thread (frame or queue limit)
    std::atomic<unsigned long long> syncTicks_{ 0 }, syncCount_{ 0 };   // time and count of syncGpu() waits that really had to wait (read-backs, Reset, queries of the picture)
    bool lost_ = false;                               // full screen was left, see watchFocus()
    static LRESULT CALLBACK watchFocus(HWND window, UINT message, WPARAM w, LPARAM l);
    void setFullscreen(bool on);
    std::atomic<bool> lastPresentOk_{ true };         // result of the submit thread's last present(), reported by the next Present()
    std::atomic<unsigned long long> consumerTicks_{ 0 };   // time the submit thread spent in gpu_->submit()/present() since the last perf line
    HWND window_ = nullptr;
    D3DPRESENT_PARAMETERS parameters_ = {};
    Surface* backBuffer_ = nullptr;
    Surface* autoDepth_ = nullptr;
    bf2rhi::TextureRef swapTexture_;
    SwapChain* swapChain_ = nullptr;
    Target targets_[4];
    Target depth_;
    D3DGAMMARAMP gamma_ = {};
    bf2rhi::PipelineCache pipelines_;
    std::vector<PipelineSlot> pipelineSlots_;   // drawPipeline: by a hash of the inputs; belongs to whoever pipelines_ belongs to
    PipelineSlot* lastSlot_ = nullptr;       // of the last draw, in pipelineSlots_
    // Opens a pass for these targets unless the open pass already has them.
    void usePass(const bf2rhi::PassDesc& pass);
    // The two images of a reversed depth buffer (Image::other).
    bool useDepth(Image& image, bf2rhi::Format format) const;           // makes the one of this format `texture`
    void chooseDepth(Image& image) const;                               // when the whole depth is cleared
    bf2rhi::PassDesc targetPass() const; // the pass of SetRenderTarget and SetDepthStencilSurface
    // The pass of a draw: targetPass(), with the read-only depth view when the draw writes no depth or stencil and (it reads the bound depth texture, or the open pass already is
    // read-only). Otherwise exactly targetPass(). BF2_DX_NOREADONLYDEPTH=1 turns it off.
    bf2rhi::PassDesc drawPass() const;
    bf2rhi::PassDesc pass_;              // the targets of the pass last opened
    std::map<std::string, bf2rhi::SamplerRef> samplers_;
    // [CHOSEN, not recovered] Last sampler state seen per D3D stage and its sampler: a draw that sets the same state again
    // costs one memcmp instead of a string key and a map lookup. BF2_DX_NOSAMPLERFAST=1 turns it off.
    struct SamplerSlot { DWORD key[14]; bf2rhi::SamplerRef ref; bool valid = false; };
    SamplerSlot samplerSlot_[kStages];
    SamplerSlot samplerKnown_[64];                      // samplerFor: by a hash of the state, for a stage that goes from one to another and back
    // The sampler state of a stage, as a comparison sampler only where the linked shader compares.
    static const DWORD (&samplerOf(uint32_t compareStages, uint32_t stage, const DWORD (&s)[14], DWORD (&plain)[14]))[14];
    std::map<std::string, std::unique_ptr<VertexDeclaration>> fvfDeclarations_;
    std::map<std::string, VertexShader*> fixedVertex_;
    std::map<std::string, PixelShader*> fixedPixel_;
    bf2rhi::BufferRef scratch_[2];
    uint32_t scratchSize_[2] = {}, scratchUsed_[2] = {};
    bf2rhi::BufferRef zeros_;
    bf2rhi::TextureRef black_;
    bf2rhi::ShaderRef blitVertex_, blitPixel_;
    bf2rhi::SamplerRef blitSampler_[2];
    std::vector<uint8_t> fixedConstants_;
    bf2gfx11::Sm5Backend compiler_;
};

// BF2_DX_FRAMEMEM: the device an effect packs constant blocks into on this thread (null: use the shader vectors). Owner device only, never while drawing contexts record.
inline Device* frameMemDevice(IDirect3DDevice9* device)
{
    Device* const d = static_cast<Device*>(device);
    return (d && d->frameMemOn() && !contextBound() && !contextsRecording()) ? d : nullptr;
}

} // namespace bf2d9
