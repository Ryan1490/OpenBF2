// [CHOSEN, not recovered] DX11 renderer: the Direct3D 9 shaped layer. It implements the COM interfaces the
// renderer already calls (IDirect3D9, IDirect3DDevice9, resources) on top of bf2rhi. No d3d9.dll is loaded.
// The layer is single threaded, like a D3D9 device without D3DCREATE_MULTITHREADED.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <d3d9.h>
#include "../../../../RendDX9Abi/D3dx9Fallback.h"
#include "../rhi/Rhi.h"
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace bf2d9 {

void log(const char* format, ...);

// D3DCREATE_MULTITHREADED semantics: one lock per process for every device and resource call; the layer's command list is not thread safe.
// [TEMP] BF2_DX_LOCKSTATS=1: how long the draw thread (the one that presents) and every other thread (game, extract, workers) wait for a device lock and hold it, per frame.
// RETIRE-WHEN the frame-time gap to D3D9 is explained. Two classes: 0 = other threads, 1 = the presenting thread.
struct LockStats { std::atomic<unsigned long long> waitTicks[2], holdTicks[2], waits[2], takes[2]; };
LockStats& lockStats();
extern const bool g_lockStats;        // asked for twice in every call of the layer: no function, no test of a static
inline bool lockStatsOn() { return g_lockStats; }
bool fastQueryOn();   // not with BF2_DX_SLOWQUERY=1
void markDrawThread();   // the calling thread presents: class 1 from now on
void lockStatsReport(unsigned frames);
unsigned long long lockStatsNow();
unsigned lockStatsClass();
// [TEMP] BF2_DX_LOCKSTATS=1: every device-locked D3D9 call of a thread that does not present: calls and time (lock wait included) per function, per frame.
struct CallTimer {
    explicit CallTimer(const char* name) : name_(nullptr), start_(0) { if (lockStatsOn() && !lockStatsClass()) { name_ = name; start_ = lockStatsNow(); } }
    ~CallTimer() { if (name_) callNote(name_, lockStatsNow() - start_); }
    const char* name_;
    unsigned long long start_;
    static void callNote(const char* name, unsigned long long ticks);
};
class DeviceLock {
public:
    DeviceLock();
    // [CHOSEN, not recovered] Every Direct3D call takes this lock, some ten thousand in a frame, and one thread alone makes nearly all of them: the one that
    // made the device, its home. That one only notes that it is inside. Another thread announces itself, makes every processor finish its pending writes
    // (FlushProcessWriteBuffers), and then waits until the home thread is outside: the price of the exchange is paid by the rare one. BF2_DX_OLDLOCK=1: a mutex.
    void lock()
    {
        const DWORD me = currentThread();
        if (me == home_ && !plain_) {
            if (depth_++) return;
            inside_.store(1, std::memory_order_relaxed);
            std::atomic_signal_fence(std::memory_order_seq_cst);        // the order for the compiler; that of the processor is the business of the guest
            if (guests_.load(std::memory_order_acquire)) homeWaits();      // acquire: what a guest that has left did is seen here
            return;
        }
        lockSlowly(me);
    }
    void unlock()
    {
        if (currentThread() == home_ && !plain_) {
            if (--depth_ == 0) inside_.store(0, std::memory_order_release);
            return;
        }
        unlockSlowly();
    }
    // The calling thread becomes the home. Before any other thread knows the device.
    void settle() { home_ = currentThread(); }
    static DWORD currentThread()
    {
#if defined(_M_X64)
        return static_cast<DWORD>(__readgsdword(0x48));     // TEB::ClientId.UniqueThread, what GetCurrentThreadId reads
#else
        return GetCurrentThreadId();
#endif
    }
private:
    void homeWaits();
    void lockSlowly(DWORD me);
    void unlockSlowly();
    DWORD home_ = 0;
    unsigned depth_ = 0;                    // home thread only
    bool plain_;                            // BF2_DX_OLDLOCK, BF2_DX_LOCKSTATS: all threads take guest_
    std::atomic<unsigned> inside_{ 0 };     // written by the home thread
    std::atomic<unsigned> guests_{ 0 };     // threads that want in or are in
    std::recursive_mutex guest_;
    unsigned guestDepth_ = 0;               // guarded by guest_
    unsigned long long holdStart_ = 0;      // lock stats: set while the lock is held
    unsigned holdClass_ = 0;
};
// [CHOSEN, not recovered] Recording contexts (M12c, BF2CE's openbf2.mt.drawContexts): engine lists recorded by several threads, which this engine does not
// have. Every setter of an effect and every call of the device asked whether its thread was one of them. Without them the answers are fixed here, and
// nothing is left of the questions. BF2_DX_CONTEXTS=1 builds them.
#ifndef BF2_DX_CONTEXTS
#define BF2_DX_CONTEXTS 0
#endif
extern DeviceLock g_deviceLock;
extern std::atomic<unsigned long long> g_guestLocks;     // locks taken by another thread than the home: each interrupts all processors of the program
// sharedMutex() is the one process-wide lock (what deviceMutex() always was): resource objects (images, buffers,
// their lock/unlock/upload) and everything the owner device does use it. A thread bound to a recording context (Device::bindContext) takes the
// context's own DeviceLock in deviceMutex() for the calls on the context's state, so two contexts record in parallel. Order: context lock, then shared.
// The owner never takes a context lock; joinChildren waits on a condition variable, not under a device lock.
inline DeviceLock& sharedMutex() { return g_deviceLock; }
// Q1: the constant block an effect packs for a device shader, per recording context. A thread bound to a context gets its own block (cleared when the context opens), so two contexts that
// use one effect never write the same bytes; the owner thread (null) keeps the block inside the shader object. The stamp belongs to the bytes, so it is kept here.
struct ContextConstants { std::vector<uint8_t> bytes; bool held = false; uint64_t stamp = 0; const void* stampObject = nullptr; };
// Q1 step 3: one object per (recording context, key) for the effect facade (its own state instance of an effect). Null: the thread is not a context. Dropped when the context opens again.
struct ContextLocal { std::shared_ptr<void> object; };
#if BF2_DX_CONTEXTS
DeviceLock& deviceMutex();
// The device an effect (created on `owner`) sets state on from this thread: the thread's recording context of that owner, else the owner itself.
IDirect3DDevice9* threadDevice(IDirect3DDevice9* owner);
void* threadEffectManager(void* installed);   // the effect state manager of this thread (a recording context has its own), else `installed`
void setContextLock(DeviceLock* lock);
// M12c effect check-out: a thread bound to a recording context takes an effect's use lock at its first parameter access or Begin and keeps it until End (or the
// end of the context's frame), so two contexts never write one effect's values at the same time. Not a context thread: no-op.
bool contextBound();
bool contextsRecording();   // Q1 check: some drawing context is open (the owner thread asks it before it uses an effect)
ContextConstants* contextConstants(const void* shaderObject);
// Q1 step 3 exact order: every contextOpen takes the next epoch number on the owner thread. A context knows the epoch of its open; the owner knows the latest one.
// The owner saves an effect's values before its first write in an epoch while a context is open (EffectBase::ownerWillWrite), a context copies the snapshot of its epoch.
uint64_t contextEpoch();          // the thread is bound to a context: the epoch of its open, else 0
uint64_t currentContextEpoch();   // the latest epoch (owner thread)
ContextLocal* contextLocal(const void* key);
void contextCheckout(std::timed_mutex& use);
void contextCheckin(std::timed_mutex& use);
void contextCheckinAll();   // this thread's context lock (null: none)
#else
inline DeviceLock& deviceMutex() { return g_deviceLock; }
inline IDirect3DDevice9* threadDevice(IDirect3DDevice9* owner) { return owner; }
inline void* threadEffectManager(void* installed) { return installed; }
inline bool contextBound() { return false; }
inline bool contextsRecording() { return false; }
inline ContextConstants* contextConstants(const void*) { return nullptr; }
inline uint64_t contextEpoch() { return 0; }
inline uint64_t currentContextEpoch() { return 0; }
inline ContextLocal* contextLocal(const void*) { return nullptr; }
inline void contextCheckout(std::timed_mutex&) {}
inline void contextCheckin(std::timed_mutex&) {}
#endif
// [TEMP] BF2_DX_DRAWSTATS=1 (D9Draw.cpp): draws per kind and how many follow each other with the same mesh and material (possible instances), printed with the perf line.
bool drawStatsOn();
extern const bool g_pixelProbe;
void drawLabelSet(const char* label);
void drawStatsReport(uint32_t frames);
void drawStatsFrame();
#define D9_DEVICE_LOCK() ::bf2d9::CallTimer d9CallTimer_(__FUNCTION__); std::lock_guard<::bf2d9::DeviceLock> d9DeviceLock_(::bf2d9::deviceMutex())
#define D9_SHARED_LOCK() ::bf2d9::CallTimer d9CallTimerS_(__FUNCTION__); std::lock_guard<::bf2d9::DeviceLock> d9SharedLock_(::bf2d9::sharedMutex())

// The game's data that the layer holds in memory beside the card, for the lines of BF2_DX_PERF.
struct HeldBytes { std::atomic<long long> textures{ 0 }, buffers{ 0 }; };
extern HeldBytes g_heldBytes;

// Where the CPU time of a frame goes. Printed to the log every `period` presented frames (a few lines a minute).
struct PerfStats {
    unsigned period = 600;          // presents between two sets of lines; BF2_DX_PERF=<n>, n above 1
    unsigned frames = 0;
    unsigned long long effectPack = 0, effectPacks = 0, effectPackBytes = 0, effectPackSkips = 0; unsigned long long effectPlanPacks = 0, effectPlanApplies = 0, effectOldApplies = 0, effectPlanFast = 0, effectPlanDynamic = 0; /* M13 plan: constants written straight from the parameters */ // packConstantBuffer inside the effect apply (item 8 profile)
    unsigned long long effect = 0, effectBegins = 0, effectSave = 0, effectApply = 0, effectRestore = 0, effectCommit = 0, effectCommits = 0;
    // draws the layer dropped, by reason (a dropped draw is a missing object on screen)
    unsigned long long dropTarget = 0, dropShader = 0, dropLink = 0, dropPipeline = 0, dropIndices = 0;
    unsigned long long dropPass = 0;    // recorded after the end of its pass: Direct3D 12 does not draw it
    unsigned long long effectFailed = 0;
    std::map<std::string, unsigned> techniques; // effect begins by technique name, this period
    unsigned long long listDraws = 0, listEffectBegins = 0;
    unsigned long long kept = 0;    // draws that kept what the one before had worked out (Device::changed_)
    unsigned long long written = 0, sent = 0, pieces = 0;       // dynamic buffers: bytes the engine locked, bytes the draws sent, in how many pieces
    unsigned long long ranges = 0, rangesFalse = 0;             // BF2_DX_KEPTCHECK: indexed draws of dynamic vertices, those that read outside the range they name
    unsigned long long draws = 0, prepare = 0, link = 0, pipeline = 0, flush = 0, present = 0, wall = 0;
    unsigned long long lastWall = 0;
};
extern PerfStats g_perfStats;
inline PerfStats& perfStats() { return g_perfStats; }
// [TEMP] BF2_DX_BLACKWATCH: one line per draw of the frame being built (slot 0) and of the one before (slot 1)
std::vector<std::string>& diagDraws(int slot);
bool diagEnabled();
std::string& diagTechnique(); // [TEMP] technique of the last effect Begin (this thread)
unsigned& diagDrawIndex(); // [TEMP bisect] draws seen so far in this frame (reset at Present)
extern const bool g_perfOn;            // BF2_DX_PERF=1 without BF2_DX_NOPERF
unsigned long long perfClock();
inline unsigned long long perfNow() { return g_perfOn ? perfClock() : 0; }     // asked for a dozen times in every draw
void stub(const char* method); // logs a missing method once
// Called by the offline test to fail on any missing method.
unsigned stubCount();

#define BF2_D9_STUB(name) ::bf2d9::stub(name)
#include "D9Stubs.inc"

// Device state keeps bound objects alive without changing the reference count the application sees.
// [CHOSEN, not recovered] One 64-bit atomic holds both counts (low 32 bits: references the application sees, high 32 bits: holds of the device
// state and the recorded packets), so that "both are zero" is decided once, by exactly one thread, like Direct3D 9 (interlocked counts).
// Job threads (openbf2.mt.objectJobs, texture refs) add and release references of the same textures as the render thread; plain counters lost
// updates there and freed a texture that was still bound (use after free in SetRenderTarget, 2026-12-22).
// BF2_DX_UAFMARK=1: the destructor writes a poison value, and every later count change on that memory logs loudly ([TEMP], retire with the fault).
class Held {
public:
    virtual ~Held() { rc_.store(kPoison, std::memory_order_relaxed); }
    void hold() { check(rc_.fetch_add(kHold, std::memory_order_relaxed), "hold"); }
    void drop()
    {
        const uint64_t before = rc_.fetch_sub(kHold, std::memory_order_acq_rel);   // release on the decrement, acquire before the delete
        check(before, "drop");
        if (before == kHold) delete this;
    }

protected:
    static constexpr uint64_t kHold = uint64_t(1) << 32;
    static constexpr uint64_t kPoison = 0xDEADDEADDEADDEADull;
    static bool uafMark() { static const bool on = std::getenv("BF2_DX_UAFMARK") != nullptr; return on; }
    static void check(uint64_t before, const char* what)
    {
        if (before == kPoison && uafMark()) ::bf2d9::log("[UAF] %s on a destroyed D3D9 object (count word is the destructor's poison value)", what);
    }
    ULONG addReference()
    {
        const uint64_t before = rc_.fetch_add(1, std::memory_order_relaxed);
        check(before, "AddRef");
        return static_cast<ULONG>((before & 0xFFFFFFFFull) + 1);
    }
    ULONG releaseReference()
    {
        const uint64_t before = rc_.fetch_sub(1, std::memory_order_acq_rel);
        check(before, "Release");
        if (before == 1) delete this;   // no references and no holds left: only this thread saw the word reach zero
        return static_cast<ULONG>((before & 0xFFFFFFFFull) - 1);
    }
    std::atomic<uint64_t> rc_{ 1 };     // references 1, holds 0
};

// [CHOSEN, not recovered] The counted part of an object of the layer, found without a dynamic_cast: for a texture that was a search through its type,
// twice for each texture of each draw.
template<class T> Held* heldOf(T* object) { return object; }
Held* heldOf(IDirect3DBaseTexture9* texture);

template<class T> void bindHeld(T*& slot, T* value)
{
    if (slot == value) return;
    if (Held* h = heldOf(value)) h->hold();
    if (Held* h = heldOf(slot)) h->drop();
    slot = value;
}

// An object also answers for the D3D9 base interfaces its own interface is derived from (the engine asks a texture
// for IDirect3DBaseTexture9).
template<class Base, class Interface> bool answersAs(REFIID id, std::true_type) { return id == __uuidof(Base); }
template<class Base, class Interface> bool answersAs(REFIID, std::false_type) { return false; }
template<class Base, class Interface> bool answersAs(REFIID id)
{
    return answersAs<Base, Interface>(id, std::is_base_of<Base, Interface>());
}

template<class Stub, class Interface> class Com : public Stub, public Held {
public:
    virtual ~Com() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override
    {
        if (!out) return E_POINTER;
        if (id == __uuidof(IUnknown) || id == __uuidof(Interface) || answersAs<IDirect3DBaseTexture9, Interface>(id) ||
            answersAs<IDirect3DResource9, Interface>(id)) {
            this->AddRef();
            *out = static_cast<Interface*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return addReference(); }
    ULONG STDMETHODCALLTYPE Release() override { return releaseReference(); }
};

template<class T> void assignRef(T*& slot, T* value)
{
    if (value) value->AddRef();
    if (slot) slot->Release();
    slot = value;
}

// ------------------------------------------------------------------------------------------------ formats

enum class Convert : uint8_t { None, L8, A8L8, R8G8B8, X1R5G5B5, X4R4G4B4, A8B8G8R8X };

struct FormatMap {
    D3DFORMAT d3d;
    bf2rhi::Format rhi;
    uint8_t bytes;    // per pixel, or per 4x4 block
    bool block;
    Convert convert;  // applied when the lock memory is uploaded
};
const FormatMap* findFormat(D3DFORMAT format);
uint32_t rowBytes(const FormatMap& f, uint32_t width);
uint32_t rowCount(const FormatMap& f, uint32_t height);

// ------------------------------------------------------------------------------------------------ resources

class Device;

struct Level {
    uint32_t width = 0, height = 0, depth = 1, pitch = 0, slice = 0;
    std::vector<uint8_t> memory; // the D3D9 format; allocated at the first lock
    bool onCardOnly = false;     // it was given back (Image::givesBack)
};

// [CHOSEN, not recovered] The depth formats a Direct3D 9 driver compares when a shader reads them (hardware shadow maps). INTZ, DF24 and DF16
// were made to read the depth itself.
inline bool comparesDepth(D3DFORMAT format)
{
    switch (format) {
    case D3DFMT_D16: case D3DFMT_D16_LOCKABLE: case D3DFMT_D15S1: case D3DFMT_D24X8: case D3DFMT_D24S8: case D3DFMT_D24X4S4:
    case D3DFMT_D24FS8: case D3DFMT_D32: case D3DFMT_D32F_LOCKABLE: return true;
    default: return false;
    }
}

// [CHOSEN, not recovered] 'ATOC', the format by which a program asks a Direct3D 9 driver whether it makes the alpha test into coverage, and by which
// it turns that on (Device::alphaCovers).
constexpr DWORD kAtoc = MAKEFOURCC('A', 'T', 'O', 'C');
bool knowsAlphaCoverage();      // D9Device.cpp; false with BF2_DX_A2C=0

// Storage shared by a texture and its surfaces.
struct Image {
    Device* device = nullptr;
    const FormatMap* format = nullptr;
    D3DFORMAT d3dFormat = D3DFMT_UNKNOWN;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    DWORD usage = 0;
    uint32_t faces = 1, levels = 1;
    std::vector<Level> data;       // face * levels + level
    bf2rhi::TextureRef texture;    // empty for system memory images
    // [CHOSEN, not recovered] docs/direct3d-12.md, "Depth". A reversed depth buffer is two images, `texture` the one in use: with a stencil every draw costs
    // the card a fifth more (RTX 4070 Ti, 8 samples), and hardly anything asks for one. Masks, which want nothing else, are drawn into `other`.
    // What wants the stencil and the depth at once gets a buffer with both from the next time on that the depth is cleared (Device::chooseDepth).
    bf2rhi::TextureRef other;
    bool otherFresh = false;       // it has never been cleared
    uint8_t otherStencil = 0;      // what its stencil was cleared to
    bool otherMarked = false;      // and whether something was drawn into it since
    bool worldMarks = false;       // a draw that goes by the depth has written the stencil since that was cleared
    bool bothAsked = false;        // and one has read it, since the depth was cleared
    uint32_t bothLeft = 0;         // clears until the stencil goes again
    bool locked = false;
    RECT lockRect = {};
    uint32_t lockSub = 0;
    DWORD lockFlags = 0;
    // [TEMP] BF2_DX_MIPLOG=1: which sub-resources upload() wrote, and whether the first draw has been logged. RETIRE-WHEN: the trunk mip fault is closed.
    uint64_t uploadedMask = 0;
    bool mipLogged = false;
    // [CHOSEN, not recovered] A texture that nobody opens again (bf2gfx11::keepNoCopy): the memory of a level goes as soon as the card has it, but for the
    // small ones. Who opens it all the same gets it back from the card, which holds the game up for some milliseconds; from the third time on the memory stays.
    bool givesBack = false;
    uint8_t reopened = 0;

    ~Image() { for (const Level& l : data) g_heldBytes.textures.fetch_sub(static_cast<long long>(l.memory.size()), std::memory_order_relaxed); }
    Level& at(uint32_t face, uint32_t level) { return data[face * levels + level]; }
    void memoryFor(uint32_t sub);
    HRESULT lock(uint32_t face, uint32_t level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags);
    HRESULT unlock(uint32_t face, uint32_t level);
    void upload(uint32_t sub, const RECT* rect); // lock memory -> texture
    bool download(uint32_t sub);                 // texture -> lock memory (waits for the GPU)
    void giveBack(uint32_t sub);                 // see givesBack
    void bringBack(uint32_t sub);
};
using ImageRef = std::shared_ptr<Image>;

class Surface final : public Com<Stub_IDirect3DSurface9, IDirect3DSurface9> {
public:
    Surface(ImageRef image, uint32_t face, uint32_t level, IUnknown* container)
        : image(std::move(image)), face(face), level(level), container_(container) {}

    // A surface of a texture lives as long as the texture and counts its references there.
    ULONG STDMETHODCALLTYPE AddRef() override { return container_ ? container_->AddRef() : Com::AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return container_ ? container_->Release() : Com::Release(); }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC* out) override;
    HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override
    { return image->lock(face, level, out, rect, flags); }
    HRESULT STDMETHODCALLTYPE UnlockRect() override { return image->unlock(face, level); }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_SURFACE; }

    ImageRef image;
    uint32_t face, level;

private:
    IUnknown* container_;
};

// Common part of the three texture kinds.
struct BaseTexture {
    ImageRef image;
    std::vector<std::unique_ptr<Surface>> surfaces;
    DWORD lod = 0;
};
// The BaseTexture behind an interface pointer this layer handed out.
BaseTexture* fromInterface(IDirect3DBaseTexture9* texture);

#define BF2_D9_TEXTURE_COMMON(Kind)                                                               \
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;                         \
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return base.image->levels; }               \
    DWORD STDMETHODCALLTYPE SetLOD(DWORD v) override { const DWORD old = base.lod; base.lod = v; return old; } \
    DWORD STDMETHODCALLTYPE GetLOD() override { return base.lod; }                                \
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }                             \
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }                                  \
    void STDMETHODCALLTYPE PreLoad() override {}                                                  \
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return Kind; }                         \
    HRESULT STDMETHODCALLTYPE SetAutoGenFilterType(D3DTEXTUREFILTERTYPE) override { return D3D_OK; } \
    D3DTEXTUREFILTERTYPE STDMETHODCALLTYPE GetAutoGenFilterType() override { return D3DTEXF_LINEAR; } \
    void STDMETHODCALLTYPE GenerateMipSubLevels() override                                        \
    { if (base.image && base.image->levels > 1) log("[FRONTIER] GenerateMipSubLevels on a texture with %u levels is not implemented (levels stay as uploaded)", unsigned(base.image->levels)); } \
    BaseTexture base;

class Texture final : public Com<Stub_IDirect3DTexture9, IDirect3DTexture9> {
public:
    BF2_D9_TEXTURE_COMMON(D3DRTYPE_TEXTURE)
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT level, IDirect3DSurface9** out) override;
    HRESULT STDMETHODCALLTYPE LockRect(UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override
    { return base.image->lock(0, level, out, rect, flags); }
    HRESULT STDMETHODCALLTYPE UnlockRect(UINT level) override { return base.image->unlock(0, level); }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT*) override { return D3D_OK; }
};

class CubeTexture final : public Com<Stub_IDirect3DCubeTexture9, IDirect3DCubeTexture9> {
public:
    BF2_D9_TEXTURE_COMMON(D3DRTYPE_CUBETEXTURE)
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** out) override;
    HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* out, const RECT* rect,
                                       DWORD flags) override
    { return base.image->lock(face, level, out, rect, flags); }
    HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES face, UINT level) override
    { return base.image->unlock(face, level); }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES, const RECT*) override { return D3D_OK; }
};

class VolumeTexture final : public Com<Stub_IDirect3DVolumeTexture9, IDirect3DVolumeTexture9> {
public:
    BF2_D9_TEXTURE_COMMON(D3DRTYPE_VOLUMETEXTURE)
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DVOLUME_DESC* out) override;
    HRESULT STDMETHODCALLTYPE LockBox(UINT level, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags) override;
    HRESULT STDMETHODCALLTYPE UnlockBox(UINT level) override { return base.image->unlock(0, level); }
    HRESULT STDMETHODCALLTYPE AddDirtyBox(const D3DBOX*) override { return D3D_OK; }
};

// Vertex and index buffers: a copy in system memory, uploaded at Unlock.
struct BufferData {
    BufferData() = default;
    BufferData(const BufferData&) = delete;
    BufferData& operator=(const BufferData&) = delete;
    ~BufferData() { g_heldBytes.buffers.fetch_sub(static_cast<long long>(memory.size()), std::memory_order_relaxed); }
    void allot(uint32_t size) { memory.resize(size); g_heldBytes.buffers.fetch_add(size, std::memory_order_relaxed); }
    Device* device = nullptr;
    bf2rhi::BufferRef buffer;
    std::vector<uint8_t> memory;
    DWORD usage = 0;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    uint32_t lockOffset = 0, lockSize = 0, locks = 0;
    DWORD lockFlags = 0;
    // [CHOSEN, not recovered] A dynamic buffer: the bytes written that no list has yet. The engine locks such a buffer whole to begin it anew, then fills and draws
    // a part of it, and the whole of it was copied twice each time. A draw now sends what it reads (Device::sendWritten).
    // A vertex buffer that is not dynamic waits the same way once a draw has read it converted: only its copy is read, as a rule.
    uint32_t waitFrom = 0, waitTo = 0;
    bool waitDiscard = false;
    bool vertices = false;
    bool storage = false;                     // CardPrograms.h: programs of the card write it, and there is no copy to lock or to convert
    uint64_t usedIn = ~0ull;                  // the list whose draws read `buffer` (Device::sentLists)
    bool dynamic() const { return (usage & D3DUSAGE_DYNAMIC) != 0; }
    // [CHOSEN, not recovered] D3D9 turns SHORT2/SHORT4/UBYTE4 vertex data into floats; D3D11 has no such format, so the
    // layer converts the stream itself (Device::bindVertexStream). One copy per layout, redone after a write.
    struct Converted {
        uint32_t generation = 0;
        uint32_t from = 0, to = 0;            // the bytes of `memory` written since, when `buffer` has the rest
        uint64_t usedIn = ~0ull;
        bf2rhi::BufferRef buffer;
    };
    uint32_t generation = 0;
    std::map<std::string, Converted> converted;
    Converted* lastConverted = nullptr;       // of the last draw: for the plan and the stream it was drawn with
    uint64_t lastPlan = 0;
    uint32_t lastStream = 0;
    HRESULT lock(UINT offset, UINT size, void** out, DWORD flags);
    HRESULT unlock();
};

class VertexBuffer final : public Com<Stub_IDirect3DVertexBuffer9, IDirect3DVertexBuffer9> {
public:
    HRESULT STDMETHODCALLTYPE Lock(UINT offset, UINT size, void** out, DWORD flags) override
    { return data.lock(offset, size, out, flags); }
    HRESULT STDMETHODCALLTYPE Unlock() override { return data.unlock(); }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DVERTEXBUFFER_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VERTEXBUFFER; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    BufferData data;
    DWORD fvf = 0;
};

class IndexBuffer final : public Com<Stub_IDirect3DIndexBuffer9, IDirect3DIndexBuffer9> {
public:
    HRESULT STDMETHODCALLTYPE Lock(UINT offset, UINT size, void** out, DWORD flags) override
    { return data.lock(offset, size, out, flags); }
    HRESULT STDMETHODCALLTYPE Unlock() override { return data.unlock(); }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DINDEXBUFFER_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_INDEXBUFFER; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    BufferData data;
    D3DFORMAT format = D3DFMT_INDEX16;
};

} // namespace bf2d9
