// [CHOSEN, not recovered] DX11 renderer: factory, resource creation and fixed state of the D3D9 shaped layer.
#include "D9Device.h"
#include <intrin.h>   // _mm_pause
#include "D9.h"
#include "../Switch.h"
#include "../rhi/DrawingCard.h"
#include "../../Gfx/Effect/FxBuild.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <map>
#include <thread>
#include <chrono>
#include <string>
#include <atomic>
#include <mutex>
#include <vector>
#include <windows.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <tlhelp32.h>
#include <psapi.h>

namespace bf2d9 {

DeviceLock::DeviceLock() : plain_(std::getenv("BF2_DX_OLDLOCK") != nullptr || std::getenv("BF2_DX_LOCKSTATS") != nullptr) {}

// The home thread has found a guest at the door: it goes out again and lets it finish.
void DeviceLock::homeWaits()
{
    do {
        inside_.store(0, std::memory_order_release);
        { std::lock_guard<std::recursive_mutex> behind(guest_); }
        for (unsigned tries = 0; guests_.load(std::memory_order_acquire); ++tries) { if (tries < 200) YieldProcessor(); else SwitchToThread(); }
        inside_.exchange(1, std::memory_order_seq_cst);
    } while (guests_.load(std::memory_order_seq_cst));
}

std::atomic<unsigned long long> g_guestLocks{ 0 };
HeldBytes g_heldBytes;
void DeviceLock::lockSlowly(DWORD me)
{
    (void)me;
    if (plain_) {
        if (!lockStatsOn()) { guest_.lock(); return; }
        const unsigned c = lockStatsClass();
        if (!guest_.try_lock()) {
            const unsigned long long t0 = lockStatsNow();
            guest_.lock();
            lockStats().waitTicks[c].fetch_add(lockStatsNow() - t0, std::memory_order_relaxed);
            lockStats().waits[c].fetch_add(1, std::memory_order_relaxed);
        }
        if (++guestDepth_ > 1) return;
        lockStats().takes[c].fetch_add(1, std::memory_order_relaxed);
        holdStart_ = lockStatsNow();
        holdClass_ = c;
        return;
    }
    guest_.lock();
    if (++guestDepth_ > 1) return;
    g_guestLocks.fetch_add(1, std::memory_order_relaxed);
    guests_.fetch_add(1, std::memory_order_seq_cst);
    FlushProcessWriteBuffers();                     // the home thread's note that it is inside is visible from here on, or it will see this guest
    for (unsigned tries = 0; inside_.load(std::memory_order_acquire); ++tries) {
        if (tries < 2000) YieldProcessor();
        else if (tries < 4000) SwitchToThread();
        else Sleep(1);
    }
}

void DeviceLock::unlockSlowly()
{
    if (plain_) {
        if (lockStatsOn() && --guestDepth_ == 0 && holdStart_) {
            lockStats().holdTicks[holdClass_].fetch_add(lockStatsNow() - holdStart_, std::memory_order_relaxed);
            holdStart_ = 0;
        }
    } else if (--guestDepth_ == 0) guests_.fetch_sub(1, std::memory_order_release);
    guest_.unlock();
}
#if BF2_DX_CONTEXTS
namespace { thread_local DeviceLock* t_contextLock = nullptr; }
#endif
namespace {
thread_local bool t_drawThread = false;
}
namespace {
bf2rhi::PipelineCache* g_archive = nullptr;                     // of the device in use
std::mutex g_archiveLock;                                       // the threads that compile effects ask for it too
}
void forgetPipelines()
{
    std::lock_guard<std::mutex> guard(g_archiveLock);
    if (g_archive) g_archive->forget();
}
bool warmsPipelines()
{
    // Not on a processor of two or three cores: the work goes on for minutes there, in the middle of the match, and a graphics card that shares the power with it
    // draws slower. An Intel HD 520 takes a second for a pair, and the driver of a GeForce 940MX, NVIDIA 388, compiles for each pipeline all the same.
    static const bool off = [] {
        const char* const asked = std::getenv("BF2_DX_WARM");
        return asked ? asked[0] == '0' : std::thread::hardware_concurrency() < 8;
    }();
    std::lock_guard<std::mutex> guard(g_archiveLock);
    return g_archive && !off;
}
void warmPipeline(const std::shared_ptr<const bf2fx::Bytes>& vertex, const std::shared_ptr<const bf2fx::Bytes>& pixel)
{
    std::lock_guard<std::mutex> guard(g_archiveLock);
    if (g_archive) g_archive->warm(vertex, pixel);
}
LockStats& lockStats() { static LockStats s = {}; return s; }
const bool g_lockStats = std::getenv("BF2_DX_LOCKSTATS") != nullptr;
bool fastQueryOn() { static const bool on = std::getenv("BF2_DX_SLOWQUERY") == nullptr; return on; }
void markDrawThread() { t_drawThread = true; }
unsigned lockStatsClass() { return t_drawThread ? 1u : 0u; }
unsigned long long lockStatsNow() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return static_cast<unsigned long long>(t.QuadPart); }
namespace {
struct CallStat { unsigned long long calls = 0, ticks = 0; };
std::mutex g_callLock;
std::map<std::string, CallStat>& callMap() { static std::map<std::string, CallStat> m; return m; }
}
void CallTimer::callNote(const char* name, unsigned long long ticks)
{
    std::lock_guard<std::mutex> l(g_callLock);
    CallStat& c = callMap()[name];
    ++c.calls;
    c.ticks += ticks;
}
void lockStatsReport(unsigned frames)
{
    LARGE_INTEGER hz;
    QueryPerformanceFrequency(&hz);
    const double ms = 1000.0 / static_cast<double>(hz.QuadPart) / (frames ? frames : 1);
    static const char* const name[2] = { "other threads (game, extract, workers)", "presenting thread" };
    LockStats& s = lockStats();
    for (unsigned c = 0; c < 2; ++c)
        log("perf: device lock, %s: waited %.3f ms/frame (%llu contended of %llu takes per period), held %.3f ms/frame", name[c],
            s.waitTicks[c].exchange(0) * ms, s.waits[c].exchange(0), s.takes[c].exchange(0), s.holdTicks[c].exchange(0) * ms);
    {   // the calls of the other threads, the slowest first
        std::vector<std::pair<std::string, CallStat>> all;
        { std::lock_guard<std::mutex> l(g_callLock); all.assign(callMap().begin(), callMap().end()); callMap().clear(); }
        std::sort(all.begin(), all.end(), [](const std::pair<std::string, CallStat>& a, const std::pair<std::string, CallStat>& b) { return a.second.ticks > b.second.ticks; });
        double total = 0; unsigned long long calls = 0;
        for (const auto& e : all) { total += e.second.ticks * ms; calls += e.second.calls; }
        const double f = frames ? static_cast<double>(frames) : 1.0;
        log("perf: layer calls of the other threads: %.3f ms/frame in %.1f calls/frame (time includes the lock wait)", total, calls / f);
        for (size_t i = 0; i < all.size() && i < 12; ++i)
            log("perf:   %-34s %7.3f ms/frame  %7.1f calls/frame", all[i].first.c_str(), all[i].second.ticks * ms, all[i].second.calls / f);
    }
}
DeviceLock g_deviceLock;
#if BF2_DX_CONTEXTS
DeviceLock& deviceMutex() { return t_contextLock ? *t_contextLock : sharedMutex(); }
void setContextLock(DeviceLock* lock) { t_contextLock = lock; }
namespace { thread_local std::vector<std::timed_mutex*> t_checkedOut; }
bool contextBound() { return Device::boundContext() != nullptr; }
static std::atomic<int> g_recordingContexts{ 0 };
bool contextsRecording() { return g_recordingContexts.load(std::memory_order_acquire) > 0; }
ContextConstants* contextConstants(const void* shaderObject)
{
    Device* const c = Device::boundContext();
    return c ? c->constantSlot(shaderObject) : nullptr;
}
static std::atomic<uint64_t> g_epochCounter{ 0 };
uint64_t contextEpoch() { Device* const c = Device::boundContext(); return c ? c->epoch() : 0; }
uint64_t currentContextEpoch() { return g_epochCounter.load(std::memory_order_acquire); }
ContextLocal* contextLocal(const void* key)
{
    Device* const c = Device::boundContext();
    return c ? c->localSlot(key) : nullptr;
}
void contextCheckout(std::timed_mutex& use)
{
    if (!Device::boundContext()) return;
    if (std::find(t_checkedOut.begin(), t_checkedOut.end(), &use) != t_checkedOut.end()) return;
    // Never go on without the lock: two threads writing one effect is a race. After 2 s one log line says so, then the wait goes on.
    if (!use.try_lock_for(std::chrono::seconds(2))) {
        static std::atomic<unsigned> logged{ 0 };
        if (logged.fetch_add(1) < 8) log("[ctx] an effect is in use by another recording context for more than 2 s; thread %lu waits for it", static_cast<unsigned long>(GetCurrentThreadId()));
        use.lock();
    }
    t_checkedOut.push_back(&use);
}
void contextCheckin(std::timed_mutex& use)
{
    auto at = std::find(t_checkedOut.begin(), t_checkedOut.end(), &use);
    if (at == t_checkedOut.end()) return;
    t_checkedOut.erase(at);
    use.unlock();
}
void contextCheckinAll() { for (std::timed_mutex* m : t_checkedOut) m->unlock(); t_checkedOut.clear(); }
#endif
#if BF2_DX_CONTEXTS
IDirect3DDevice9* threadDevice(IDirect3DDevice9* owner)
{
    Device* const c = Device::boundContext();
    return (c && static_cast<IDirect3DDevice9*>(c->ownerDevice()) == owner) ? static_cast<IDirect3DDevice9*>(c) : owner;
}
#endif

#include "D9CapsData.inc"

using bf2rhi::Format;

// ------------------------------------------------------------------------------------------------ logging

static unsigned g_stubCalls = 0;

void log(const char* format, ...)
{
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    std::fprintf(stderr, "bf2dx11: %s\n", text);
    OutputDebugStringA(("bf2dx11: " + std::string(text) + "\n").c_str());
}

void stub(const char* method)
{
    static std::set<std::string> seen;
    ++g_stubCalls;
    if (seen.insert(method).second) log("[FRONTIER] %s is not implemented", method);
}

unsigned stubCount() { return g_stubCalls; }

// ------------------------------------------------------------------------------------------------ factory

IDirect3D9* createDirect3D9(bool debugLayer, bool d3d12, bool gpuValidation)
{
    Direct3D* d3d = new Direct3D;
    d3d->debugLayer = debugLayer;
    d3d->d3d12 = d3d12;
    d3d->gpuValidation = gpuValidation;
    return d3d;
}

std::vector<std::string> debugMessages(IDirect3DDevice9* device)
{
    Device* d = static_cast<Device*>(device);
    d->flush();
    d->syncGpu();
    return d->gpu().debugMessages();
}

namespace {

// The version of the display driver, as Direct3D 9 gives it. The menu compares it with the oldest one it accepts and asks for a newer driver.
LARGE_INTEGER driverVersion(IDXGIAdapter1* card)
{
    LARGE_INTEGER version;
    version.QuadPart = 0x7FFFFFFF7FFFFFFFLL;    // unknown: never too old
    LARGE_INTEGER found;
    if (card && SUCCEEDED(card->CheckInterfaceSupport(__uuidof(IDXGIDevice), &found))) version = found;
    return version;
}

// The first screen, and what Windows says of the card it hangs on.
DISPLAY_DEVICEA firstScreen()
{
    DISPLAY_DEVICEA first = {}, one = {};
    first.cb = one.cb = sizeof one;
    EnumDisplayDevicesA(nullptr, 0, &first, 0);
    for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &one, 0); ++i)
        if (one.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) return one;
    return first;
}

} // namespace

HRESULT Direct3D::GetAdapterIdentifier(UINT adapter, DWORD, D3DADAPTER_IDENTIFIER9* out)
{
    if (adapter || !out) return D3DERR_INVALIDCALL;
    std::memset(out, 0, sizeof *out);
    const DISPLAY_DEVICEA screen = firstScreen();
    std::snprintf(out->Driver, sizeof out->Driver, "d3d11.dll");
    std::snprintf(out->Description, sizeof out->Description, "%s", screen.DeviceString);
    std::snprintf(out->DeviceName, sizeof out->DeviceName, "%s", screen.DeviceName);
    // The engine draws its shadows in another way for each maker, and has shaders of its own for each: it has to hear of the card that draws, which on a
    // laptop is not always the one the screen hangs on.
    const Microsoft::WRL::ComPtr<IDXGIAdapter1> card = bf2rhi::drawingCard();
    DXGI_ADAPTER_DESC1 told = {};
    if (card && SUCCEEDED(card->GetDesc1(&told))) {
        out->VendorId = told.VendorId;
        out->DeviceId = told.DeviceId;
        size_t n = 0;
        for (; n < sizeof told.Description / sizeof told.Description[0] && told.Description[n] && n + 1 < sizeof out->Description; ++n)
            out->Description[n] = told.Description[n] < 128 ? static_cast<char>(told.Description[n]) : '?';
        out->Description[n] = 0;
    } else {
        const char* id = std::strstr(screen.DeviceID, "VEN_");
        if (id) out->VendorId = std::strtoul(id + 4, nullptr, 16);
        id = std::strstr(screen.DeviceID, "DEV_");
        if (id) out->DeviceId = std::strtoul(id + 4, nullptr, 16);
    }
    out->DriverVersion = driverVersion(card.Get());
    // BF2_DX_VENDOR=<1002 AMD, 8086 Intel>: the engine takes the way of that maker, on any card. For checks.
    if (const char* other = std::getenv("BF2_DX_VENDOR")) {
        out->VendorId = std::strtoul(other, nullptr, 16);
        out->DeviceId = 0;
    }
    return D3D_OK;
}

namespace {

std::vector<D3DDISPLAYMODE> displayModes(D3DFORMAT format)
{
    std::vector<D3DDISPLAYMODE> out;
    if (format != D3DFMT_X8R8G8B8) return out;
    DEVMODEA mode = {};
    mode.dmSize = sizeof mode;
    for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i) {
        if (mode.dmBitsPerPel != 32) continue;
        const D3DDISPLAYMODE d = { mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, format };
        const bool known = std::any_of(out.begin(), out.end(), [&](const D3DDISPLAYMODE& o) {
            return o.Width == d.Width && o.Height == d.Height && o.RefreshRate == d.RefreshRate;
        });
        if (!known) out.push_back(d);
    }
    std::sort(out.begin(), out.end(), [](const D3DDISPLAYMODE& a, const D3DDISPLAYMODE& b) {
        if (a.Width != b.Width) return a.Width < b.Width;
        return a.Height != b.Height ? a.Height < b.Height : a.RefreshRate < b.RefreshRate;
    });
    return out;
}

} // namespace

UINT Direct3D::GetAdapterModeCount(UINT, D3DFORMAT format) { return static_cast<UINT>(displayModes(format).size()); }

HRESULT Direct3D::EnumAdapterModes(UINT, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* out)
{
    const auto modes = displayModes(format);
    if (mode >= modes.size() || !out) return D3DERR_INVALIDCALL;
    *out = modes[mode];
    return D3D_OK;
}

HRESULT Direct3D::GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* out)
{
    DEVMODEA mode = {};
    mode.dmSize = sizeof mode;
    if (!out || !EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode)) return D3DERR_INVALIDCALL;
    *out = { mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, D3DFMT_X8R8G8B8 };
    return D3D_OK;
}

HRESULT Direct3D::CheckDeviceType(UINT, D3DDEVTYPE type, D3DFORMAT, D3DFORMAT back, BOOL)
{
    if (type != D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
    return back == D3DFMT_X8R8G8B8 || back == D3DFMT_A8R8G8B8 || back == D3DFMT_UNKNOWN ? D3D_OK : D3DERR_NOTAVAILABLE;
}

bool knowsAlphaCoverage()
{
    static const bool on = [] { const char* v = std::getenv("BF2_DX_A2C"); return !v || v[0] != '0'; }();
    return on;
}

HRESULT Direct3D::CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE type, D3DFORMAT format)
{
    // Those of AMD say no, so that leaves are as thick with this layer as with the Direct3D 9 of the same card.
    if (static_cast<DWORD>(format) == kAtoc) {
        D3DADAPTER_IDENTIFIER9 card = {};
        const bool amd = SUCCEEDED(GetAdapterIdentifier(0, 0, &card)) && card.VendorId == 0x1002;
        return knowsAlphaCoverage() && !amd && !usage && type == D3DRTYPE_SURFACE ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    // The answers of this PC's D3D9 runtime, so the engine takes the same paths as with D3D9.
    int use = -1;
    if (usage & D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING) use = 7;
    else if (usage & D3DUSAGE_QUERY_FILTER) use = 8;
    else if (usage & D3DUSAGE_QUERY_VERTEXTEXTURE) use = 11;
    else if (usage & D3DUSAGE_DEPTHSTENCIL) use = type == D3DRTYPE_SURFACE ? 4 : 2;
    else if (usage & D3DUSAGE_RENDERTARGET) use = type == D3DRTYPE_SURFACE ? 3 : 1;
    else if (usage & D3DUSAGE_AUTOGENMIPMAP) use = 9;
    else if (usage & D3DUSAGE_DYNAMIC) use = 10;
    else if (type == D3DRTYPE_CUBETEXTURE) use = 5;
    else if (type == D3DRTYPE_VOLUMETEXTURE) use = 6;
    else use = 0;
    for (const FormatAnswer& f : kFormats) {
        if (f.format != static_cast<unsigned long>(format)) continue;
        return (f.mask >> use) & 1 ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    return D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE type, DWORD* quality)
{
    if (quality) *quality = 1;
    // 2, 4 and 8 samples, as the drivers of Direct3D 9. The device does without where the card has fewer for a back buffer (Reset); a target or a depth buffer
    // of another count is refused (sampledSurface). BF2_DX_MSAA=0 offers "none" only.
    static const bool off = [] { const char* v = std::getenv("BF2_DX_MSAA"); return v && v[0] == '0' && !v[1]; }();
    if (type == D3DMULTISAMPLE_NONE) return D3D_OK;
    return !off && (type == D3DMULTISAMPLE_2_SAMPLES || type == D3DMULTISAMPLE_4_SAMPLES || type == D3DMULTISAMPLE_8_SAMPLES) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) { return D3D_OK; }
HRESULT Direct3D::CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) { return D3D_OK; }

HRESULT Direct3D::GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS9* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    static_assert(sizeof kCaps == sizeof(D3DCAPS9), "caps data does not match the SDK");
    std::memcpy(out, kCaps, sizeof *out);
    return D3D_OK;
}

HMONITOR Direct3D::GetAdapterMonitor(UINT)
{
    const POINT origin = { 0, 0 };
    return MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
}

HRESULT Direct3D::CreateDevice(UINT adapter, D3DDEVTYPE, HWND window, DWORD, D3DPRESENT_PARAMETERS* parameters,
                               IDirect3DDevice9** out)
{
    if (adapter || !parameters || !out) return D3DERR_INVALIDCALL;
    // D3D11 does not touch the x87 control word. D3D9 without FPU_PRESERVE left the calling thread in single
    // precision and the game's simulation was built for that.
#if defined(_M_IX86)
    unsigned int control = 0;
    _controlfp_s(&control, _PC_24, _MCW_PC);
#endif
    bf2rhi::DeviceDesc desc;
    desc.debugLayer = debugLayer;
    std::string error;
    desc.gpuValidation = gpuValidation;
    std::unique_ptr<bf2rhi::Device> gpu;
    if (d3d12) {
        if (std::getenv("BF2_DX_NOD3D12")) error = "BF2_DX_NOD3D12";       // as with a card that cannot, for checks
        else gpu = bf2rhi::createD3D12Device(desc, error);
        if (gpu) { log("CreateDevice: Direct3D 12 on %s", gpu->adapterName().c_str()); bf2gfx11::setRendererInUse("dx12"); }
        else log("CreateDevice: Direct3D 12 failed (%s), using Direct3D 11", error.c_str());
    }
    if (!gpu) {
        gpu = bf2rhi::createD3D11Device(desc, error);
        if (gpu) { log("CreateDevice: Direct3D 11 on %s", gpu->adapterName().c_str()); bf2gfx11::setRendererInUse("dx11"); }
    }
    if (!gpu) {
        log("CreateDevice: %s", error.c_str());
        return D3DERR_NOTAVAILABLE;
    }
    Device* device = new Device(this, std::move(gpu));
    if (!device->init(window ? window : parameters->hDeviceWindow, *parameters)) {
        device->Release();
        return D3DERR_INVALIDCALL;
    }
    *out = device;
    return D3D_OK;
}

namespace {

void holdAll(State& s, bool hold)
{
    auto one = [hold](auto* object) {
        if (Held* h = heldOf(object)) {
            if (hold) h->hold();
            else h->drop();
        }
    };
    for (auto* t : s.textures) one(t);
    for (auto* b : s.streams) one(b);
    one(s.indices);
    one(s.declaration);
    one(s.vertexShader);
    one(s.pixelShader);
}

} // namespace

// ------------------------------------------------------------------------------------------------ device

class SwapChain final : public Com<Stub_IDirect3DSwapChain9, IDirect3DSwapChain9> {
public:
    Device* device = nullptr;
    HRESULT STDMETHODCALLTYPE Present(const RECT* a, const RECT* b, HWND w, const RGNDATA* r, DWORD) override
    { return device->Present(a, b, w, r); }
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT i, D3DBACKBUFFER_TYPE t, IDirect3DSurface9** out) override
    { return device->GetBackBuffer(0, i, t, out); }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE* out) override { return device->GetDisplayMode(0, out); }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override
    { device->AddRef(); *out = device; return D3D_OK; }
};

// [TEMP dx sample] BF2_DX_SAMPLE=1: a poor man's profiler. Every millisecond it stops each other thread of the process, reads its
// instruction pointer and counts (module, rva) per thread; every 30 s the top entries go to the log. Resolve them offline with
// sym.exe <module> <rva...>. RETIRE-WHEN the DX frame rate work is done.
namespace {
void samplerMain()
{
    std::map<std::pair<std::string, unsigned long long>, unsigned long long> counts; // (thread:module, rva)
    std::map<unsigned long, unsigned long long> perThread;
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    unsigned long long total = 0;
    ULONGLONG nextDump = GetTickCount64() + 30000;
    std::vector<DWORD> threads;
    ULONGLONG nextScan = 0;
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        if (now >= nextScan) {
            threads.clear();
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            THREADENTRY32 e = { sizeof e };
            if (snap != INVALID_HANDLE_VALUE) {
                for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e))
                    if (e.th32OwnerProcessID == pid && e.th32ThreadID != self) threads.push_back(e.th32ThreadID);
                CloseHandle(snap);
            }
            nextScan = now + 2000;
        }
        for (DWORD id : threads) {
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
            if (!h) continue;
            if (SuspendThread(h) != static_cast<DWORD>(-1)) {
                CONTEXT c = {};
                c.ContextFlags = CONTEXT_CONTROL;
                if (GetThreadContext(h, &c)) {
#if defined(_WIN64)
                    const void* ip = reinterpret_cast<void*>(c.Rip);
#else
                    const void* ip = reinterpret_cast<void*>(c.Eip);
#endif
                    HMODULE module = nullptr;
                    char name[MAX_PATH] = "?";
                    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                           static_cast<LPCSTR>(ip), &module)) {
                        GetModuleFileNameA(module, name, sizeof name);
                        const char* base = std::strrchr(name, '\\');
                        std::string key = std::to_string(id) + ":" + (base ? base + 1 : name);
                        ++counts[{ key, (reinterpret_cast<unsigned long long>(ip) - reinterpret_cast<unsigned long long>(module)) & ~15ull }];
                    }
                    {   // inclusive profile: every stack word that points into RendDX9.dll is a return address candidate
                        static MODULEINFO info = [] { MODULEINFO m = {}; if (HMODULE h = GetModuleHandleA("RendDX9.dll")) GetModuleInformation(GetCurrentProcess(), h, &m, sizeof m); return m; }();
                        unsigned long long stack[192];
                        SIZE_T got = 0;
#if defined(_WIN64)
                        const void* sp = reinterpret_cast<void*>(c.Rsp);
#else
                        const void* sp = reinterpret_cast<void*>(c.Esp);
#endif
                        if (info.lpBaseOfDll && ReadProcessMemory(GetCurrentProcess(), sp, stack, sizeof stack, &got)) {
                            const unsigned long long lo = reinterpret_cast<unsigned long long>(info.lpBaseOfDll), hi = lo + info.SizeOfImage;
                            std::set<unsigned long long> seen;
                            for (SIZE_T k = 0; k < got / 8; ++k)
                                if (stack[k] >= lo && stack[k] < hi && seen.insert((stack[k] - lo) & ~15ull).second)
                                    ++counts[{ "0:RendDX9I", (stack[k] - lo) & ~15ull }];
                        }
                    }
                    ++perThread[id];
                    ++total;
                }
                ResumeThread(h);
            }
            CloseHandle(h);
        }
        Sleep(1);
        if (GetTickCount64() >= nextDump) {
            nextDump += 30000;
            std::fprintf(stderr, "[TEMP dx sample] %llu samples; per thread:", total);
            for (const auto& t : perThread) std::fprintf(stderr, " %lu=%llu", t.first, t.second);
            std::fprintf(stderr, "\n");
            std::vector<std::pair<unsigned long long, std::pair<std::string, unsigned long long>>> top;
            for (const auto& c : counts) {
                const std::string& k = c.first.first;   // waits in system DLLs hide the real work: leave them out
                if (k.find(":ntdll") != std::string::npos || k.find(":win32u") != std::string::npos ||
                    k.find(":KERNELBASE") != std::string::npos || k.find(":kernel32") != std::string::npos) continue;
                top.push_back({ c.second, c.first });
            }
            std::sort(top.begin(), top.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
            for (size_t i = 0; i < top.size() && i < 400; ++i)
                std::fprintf(stderr, "[TEMP dx sample] %llu %s 0x%llx\n", top[i].first, top[i].second.first.c_str(), top[i].second.second);
            std::fflush(stderr);
        }
    }
}
void startSampler() { static std::once_flag once; std::call_once(once, [] { if (std::getenv("BF2_DX_SAMPLE")) std::thread(samplerMain).detach(); }); }
} // namespace

Device::Device(Direct3D* parent, std::unique_ptr<bf2rhi::Device> gpu) : parent_(parent), gpu_(std::move(gpu))
{
    gpuRef_ = gpu_.get();
    g_deviceLock.settle();
    startSampler();
    parent_->AddRef();
    // [CHOSEN, not recovered] BF2_DX_VSCOLORCLAMP=1: vs_1_x/vs_2_x colour outputs are clamped before interpolation, as Direct3D 9 does
    // (see FxBuild.cpp shaderJob). Off by default: the default look must stay as measured against D3D9 until this is compared.
    // Default ON since 2026-12-22 (D3D9 rule: oD0/oD1 of vs_1_x/vs_2_x are saturated before interpolation; an unclamped sum of sun and ambient above 1 makes
    // leaves too bright). BF2_DX_NOCOLORCLAMP=1 turns it off; the old BF2_DX_VSCOLORCLAMP=1 still forces it on.
    bf2fx::setVertexColorClamp(std::getenv("BF2_DX_NOCOLORCLAMP") == nullptr || std::getenv("BF2_DX_VSCOLORCLAMP") != nullptr);
    bf2fx::setVertexFogClamp(std::getenv("BF2_DX_NOFOGCLAMP") == nullptr);   // D3D9 clamps oFog to 0..1 before interpolation
    elide_ = std::getenv("BF2_DX_NOELIDE") == nullptr;
    if (const char* ahead = std::getenv("BF2_DX_FRAMEAHEAD")) frameAhead_ = static_cast<uint32_t>(std::min(3, std::max(1, std::atoi(ahead))));
    if (const char* ahead = std::getenv("BF2_DX_AHEAD")) aheadDraws_ = static_cast<uint32_t>(std::max(0, std::atoi(ahead)));
    if (const char* chunk = std::getenv("BF2_DX_CHUNK")) chunkDraws_ = static_cast<uint32_t>(std::max(0, std::atoi(chunk)));
    // [CHOSEN, not recovered] BF2_DX_DEFER=1: the draw thread records draw packets and the submit thread translates them (DrawPacket). Needs the submit thread.
    split_ = std::getenv("BF2_DX_SPLIT") != nullptr;
    deferred_ = split_ || std::getenv("BF2_DX_DEFER") != nullptr;
    // [CHOSEN, not recovered] BF2_DX_FRAMEMEM=1: constant blocks in per-job memory (needs deferred draws; use it with BF2_MT=drawContexts=0, a recording context reads the shader's own vector).
    frameMem_ = deferred_ && std::getenv("BF2_DX_FRAMEMEM") != nullptr;
    frameMemPoison_ = std::getenv("BF2_DX_FRAMEMEM_POISON") != nullptr;
    if (frameMem_) { arena_.reset(new FrameArena); log("BF2_DX_FRAMEMEM: constant blocks in per-job memory%s", frameMemPoison_ ? " (poison on)" : ""); }
    // [CHOSEN, not recovered] The submit thread is on where submitting is work: with Direct3D 12 it takes a fifth off the draw thread (Dalian, AIX). With
    // Direct3D 11 it was slower than without (230 against 380 frames a second). BF2_DX_ASYNCSUBMIT=0 or 1 decides for both.
    const char* const submitThread = std::getenv("BF2_DX_ASYNCSUBMIT");
    async_ = deferred_ || chunkDraws_ || (submitThread ? submitThread[0] != '0' : gpuRef_->worksInSubmit());
    // [CHOSEN, not recovered] BF2_DX_PARALLELX=<2..4> (needs BF2_DX_DEFER or SPLIT): long runs of draws are translated by several workers (see translateRun).
    if (!deferred_ && std::getenv("BF2_DX_PARALLELX")) log("BF2_DX_PARALLELX refused: it needs BF2_DX_DEFER=1 or BF2_DX_SPLIT=1");
    if (deferred_) {
        if (std::getenv("BF2_DX_CTXEXPAND")) { xAlways_ = true; xActive_.store(true, std::memory_order_release); }   // Q9: contexts translate on their own threads: the shared caches always lock
        if (const char* workers = std::getenv("BF2_DX_PARALLELX")) xWorkers_ = static_cast<uint32_t>(std::min(4, std::max(0, std::atoi(workers))));
        if (const char* minimum = std::getenv("BF2_DX_PARALLELX_MIN")) xMinDraws_ = static_cast<uint32_t>(std::max(8, std::atoi(minimum)));
    }
    // [CHOSEN, not recovered] BF2_DX_PIPELINEFILE=0: no archive, a pipeline is made at the first draw that needs it.
    const char* const archive = std::getenv("BF2_DX_PIPELINEFILE");
    if (gpuRef_->makesWholePipelines() && !(archive && archive[0] == '0'))
    {
        pipelines_.open(*gpuRef_, bf2gfx11::pipelineArchive(), [](const char* line) { log("%s", line); });
        std::lock_guard<std::mutex> guard(g_archiveLock);
        g_archive = &pipelines_;
    }
    if (async_) submitThread_ = std::thread([this] { submitMain(); });
    if (split_) translateThread_ = std::thread([this] { translateMain(); });
}

#if BF2_DX_CONTEXTS
thread_local Device* Device::t_context_ = nullptr;
#endif

// A read-back needs the GPU to have run the list, but a recording context's list only runs after the join. Refused with a log line (first 8).
void Device::refuseInContext(const char* what)
{
    static std::atomic<unsigned> logged{ 0 };
    if (logged.fetch_add(1) < 8) log("[ctx] %s refused inside a recording context (a recorded list cannot read back)", what);
}

#if BF2_DX_CONTEXTS
// ------------------------------------------------------------------------------------------------ recording contexts (M12c, alternative B)

Device::Device(Device& owner, uint32_t slot) : parent_(owner.parent_), owner_(&owner), slot_(slot)
{
    gpuRef_ = owner.gpuRef_;
    parent_->AddRef();
    // A context only records: its draws are packets (deferred_), and the owner's submit thread translates and submits them. It has no submit thread,
    // no swap chain and no back buffer.
    deferred_ = true;
    async_ = split_ = false;
    elide_ = owner.elide_;
    window_ = owner.window_;
    parameters_ = owner.parameters_;
    zeros_ = owner.zeros_;
    black_ = owner.black_;
    defaults();
}

void Device::bindContext(Device* context) { t_context_ = context; if (context) context->lock_.settle(); setContextLock(context ? &context->lock_ : nullptr); }

Device* Device::context(uint32_t slot)
{
    if (owner_ || slot >= 16) return nullptr;
    if (contexts_.size() <= slot) contexts_.resize(slot + 1);
    if (!contexts_[slot]) contexts_[slot].reset(new Device(*this, slot));
    return contexts_[slot].get();
}

// Owner thread, before the worker starts: the context begins with the owner's state, targets and bound objects, an empty list and no elision state.
void Device::beginChildFrame(bool ordered)
{
    D9_DEVICE_LOCK();   // the owner thread: the owner's lock
    Device& o = *owner_;
    o.resetEmitted();   // [CHOSEN, not recovered] the context changes what the GPU holds between two owner jobs: the owner must not elide against what it emitted before
    constantSlots_.clear();   // Q1: a context packs the effect constants it needs again (nothing is kept from the last list)
    locals_.clear();            // the effect instances of the last recording end with it
    epoch_ = g_epochCounter.fetch_add(1, std::memory_order_acq_rel) + 1;   // the owner thread: this open is the next point in the order
    holdAll(state, false);
    state = o.state;
    holdAll(state, true);
    for (uint32_t i = 0; i < 4; ++i) setTarget(targets_[i], o.targets_[i].surface);
    setTarget(depth_, o.depth_.surface);
    list_.reset();
    resetEmitted();
    items_.clear();
    passes_.clear();
    packetCount_ = 0;
    for (Held* h : held_) h->drop();
    held_.clear();
    pending_ = nullptr;
    queriesOpen_ = 0;
    chunkCount_ = 0;
    std::lock_guard<std::mutex> lock(childMutex_);
    finished_.reset();
    childDone_ = false;
    childActive_ = true;
    o.activeChildren_.fetch_add(1, std::memory_order_acq_rel);
    g_recordingContexts.fetch_add(1, std::memory_order_acq_rel);
    o.ordered_ = ordered;
    if (ordered) {   // [CHOSEN, not recovered] openbf2.mt.drawContexts 3: the place of this recording in the owner's queue is fixed now, what the owner queues later goes behind it
        std::unique_ptr<Job> reserved(new Job);
        reserved->pending = true;
        placeholder_ = reserved.get();
        std::lock_guard<std::mutex> queueLock(o.queueMutex_);
        o.queue_.push_back(std::move(reserved));
        ++o.pendingJobs_;
    }
}

// Worker thread, after the engine list was played: what was recorded becomes a job (the owner translates and submits it).
void Device::endChildFrame()
{
    contextCheckinAll();   // effects still checked out by this context (a setter without a Begin/End) go back
    D9_DEVICE_LOCK();   // this thread is bound to the context: the context's lock
    std::unique_ptr<Job> job(new Job);
    job->items.swap(items_);
    job->passes.swap(passes_);
    job->packets.swap(packets_);
    std::swap(job->packetCount, packetCount_);
    job->held.swap(held_);
    job->list.swap(list_);
    list_.reset();
    resetEmitted();
    job->present = false;
    job->interval = 0;
    const bool reserved = placeholder_ != nullptr;
    static const bool expandHere = std::getenv("BF2_DX_CTXEXPAND") != nullptr && std::getenv("BF2_DX_CTXEXPAND")[0] == '1';
    static const size_t expandMin = std::getenv("BF2_DX_CTXEXPAND_MIN") ? size_t(std::strtoul(std::getenv("BF2_DX_CTXEXPAND_MIN"), nullptr, 10)) : size_t(0);
    bool expandedHere = false;
    if (expandHere && owner_ && owner_->xAlways_ && owner_->deferred_ && job->packetCount >= expandMin) {   // Q9: translate on this thread, while the packets are in its cache
        try { owner_->expandStandalone(*job); expandedHere = true; }
        catch (...) { std::fprintf(stderr, "[ctx] Q9: translation threw; the owner translates this job\n"); job->expanded.reset(); job->expandedDone = false; }
    }
    if (reserved) {   // ordered: the recording goes into the place that was reserved at open
        Device& o = *owner_;
        {
            std::lock_guard<std::mutex> queueLock(o.queueMutex_);
            Job& place = *placeholder_;
            place.items.swap(job->items);
            place.passes.swap(job->passes);
            place.packets.swap(job->packets);
            std::swap(place.packetCount, job->packetCount);
            place.held.swap(job->held);
            place.list.swap(job->list);
            if (expandedHere) { place.expanded.swap(job->expanded); place.expandedDone = true; }
            place.present = false;
            place.interval = 0;
            place.pending = false;
            --o.pendingJobs_;
        }
        placeholder_ = nullptr;
        o.queueCv_.notify_all();
    }
    {
        std::lock_guard<std::mutex> lock(childMutex_);
        if (!reserved) finished_ = std::move(job);   // ordered: the content is in the reserved job already
        childDone_ = true;
    }
    childCv_.notify_all();
}

uint32_t Device::joinChildren(bool flushOwnerFirst)
{
    if (owner_ || contexts_.empty()) return 0;
    std::vector<std::unique_ptr<Job>> ready;
    for (auto& c : contexts_) {   // fixed order: slot 0, 1, 2 ...
        if (!c) continue;
        std::unique_lock<std::mutex> lock(c->childMutex_);
        if (!c->childActive_) continue;
        c->childCv_.wait(lock, [&c] { return c->childDone_; });
        c->childActive_ = false;
        activeChildren_.fetch_sub(1, std::memory_order_acq_rel);
        g_recordingContexts.fetch_sub(1, std::memory_order_acq_rel);
        if (c->finished_) ready.push_back(std::move(c->finished_));
    }
    if (ready.empty()) return 0;
    if (flushOwnerFirst) {
        D9_DEVICE_LOCK();
        if (!items_.empty() || !list_.empty()) enqueue(false, 0);   // the owner's draws so far, then the contexts
    }
    const uint32_t count = static_cast<uint32_t>(ready.size());
    {   // the queue limit is a soft back-pressure for the owner's own jobs; these jobs always follow the one that was just queued
        std::lock_guard<std::mutex> lock(queueMutex_);
        for (auto& job : ready) queue_.push_back(std::move(job));
    }
    queueCv_.notify_all();
    return count;
}

void Device::joinPending()
{
    if (owner_ || !activeChildren_.load(std::memory_order_acquire)) return;
    joinChildren(false);        // a context only starts while the owner has recorded nothing, so its job goes first
}

bool Device::ownerIdle()
{
    D9_DEVICE_LOCK();
    return !owner_ && items_.empty() && list_.empty();
}

// [CHOSEN, not recovered] audit G. Owner thread, inside Reset after joinPending: an idle context still holds the old back buffer, depth surface and bound textures in its state, targets and last recording.
void Device::releaseForReset()
{
    std::lock_guard<std::mutex> lock(childMutex_);
    if (childActive_) return;   // joinPending waited for it; a context that is still recording keeps its objects until its job is joined
    for (size_t i = 0; i < packetCount_; ++i) {
        for (bf2rhi::TextureRef& t : packets_[i].texture) t.reset();
        for (DrawPacket::Stream& s : packets_[i].stream) s.buffer.reset();
        packets_[i].indexBuffer.reset();
    }
    packetCount_ = 0;
    items_.clear();
    passes_.clear();
    pending_ = nullptr;
    for (Held* h : held_) h->drop();
    held_.clear();
    holdAll(state, false);
    state = State();
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    list_.reset();
    finished_.reset();
    childDone_ = false;
    resetEmitted();
    queriesOpen_ = 0;
    chunkCount_ = 0;
}

bool Device::sealForContext()
{
    if (owner_ || !submitThread_.joinable()) return false;
    if (!ordered_) joinChildren(false);        // they were opened before what the owner has recorded since: their jobs go first (ordered contexts hold their place in the queue already)
    D9_DEVICE_LOCK();
    if (!items_.empty() || !list_.empty()) enqueue(false, 0);
    return true;
}
#endif // BF2_DX_CONTEXTS

// [CHOSEN, not recovered] As Direct3D 9 does it, with a procedure of its own on the window: when another program gets the focus, a window in full screen
// goes away and the device is lost. TestCooperativeLevel asks for a Reset once the window is back in front.
namespace {
Device* g_fullscreen = nullptr;             // these two: thread of the window only
WNDPROC g_windowProcedure = nullptr;
}

LRESULT CALLBACK Device::watchFocus(HWND window, UINT message, WPARAM w, LPARAM l)
{
    const WNDPROC next = g_windowProcedure;
    // Present may have noticed before this message was read. A Reset moves the focus by itself.
    if (message == WM_ACTIVATEAPP && !w && g_fullscreen && !g_fullscreen->resetting_) {
        g_fullscreen->lost_ = true;
        if (!IsIconic(window)) {
            log("full screen: another program has the focus, the window goes away");
            ShowWindow(window, SW_MINIMIZE);
        }
    }
    return next ? CallWindowProcA(next, window, message, w, l) : DefWindowProcA(window, message, w, l);
}

HRESULT Device::TestCooperativeLevel()
{
    if (!lost_) return D3D_OK;
    const HWND front = GetForegroundWindow();
    DWORD process = 0;
    if (front) GetWindowThreadProcessId(front, &process);
    const bool ours = process == GetCurrentProcessId(), minimized = IsIconic(window_) != 0;
    static int said = -1;                       // one line for each reason to wait
    if (said != ours + 2 * minimized) {
        said = ours + 2 * minimized;
        log("full screen: %s, the window is %s", ours ? "the game has the focus" : "another program has the focus", minimized ? "minimized" : "open");
    }
    return minimized || !ours ? D3DERR_DEVICELOST : D3DERR_DEVICENOTRESET;
}

void Device::setFullscreen(bool on)
{
    if (on == (g_fullscreen == this)) return;
    if (on) {
        g_windowProcedure = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(window_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&Device::watchFocus)));
        g_fullscreen = this;
    } else {
        g_fullscreen = nullptr;
        SetWindowLongPtrA(window_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_windowProcedure));   // this library may go before the window does
    }
}

Device::~Device()
{
    setFullscreen(false);
    if (!owner_) bf2gfx11::closeLinksAhead();
    joinPending();      // audit G: a context still recording when the owner goes away finishes first
    if (submitThread_.joinable()) {
        syncGpu();
        { std::lock_guard<std::mutex> lock(queueMutex_); submitStop_ = true; }
        queueCv_.notify_all();
        if (translateThread_.joinable()) translateThread_.join();
        submitThread_.join();
    }
    {
        std::lock_guard<std::mutex> guard(g_archiveLock);
        if (g_archive == &pipelines_) g_archive = nullptr;
    }
    pipelines_.close();
    for (Held* h : held_) h->drop();
    held_.clear();
    for (auto& j : free_) { for (Held* h : j->held) h->drop(); j->held.clear(); }
    holdAll(state, false);
    state = State();
    early_.reset();
    list_.reset();
    resetEmitted();
    for (auto& v : fixedVertex_) v.second->Release();
    for (auto& v : fixedPixel_) v.second->Release();
    contexts_.clear();
    if (swapChain_) swapChain_->Release();
    if (backBuffer_) backBuffer_->Release();
    if (autoDepth_) autoDepth_->Release();
    for (Target& t : targets_) if (t.surface) t.surface->Release();
    if (depth_.surface) depth_.surface->Release();
    parent_->Release();
}

// [CHOSEN, not recovered] When a program in full screen loses the focus, DXGI changes its window: on the thread that presents, and that waits until the
// thread of the window has answered. The submit thread presents, and the thread of the window is the one that waits for it below: it must answer.
void answerWindow()
{
    MSG message;
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
}

std::unique_lock<std::mutex> Device::lockGpu()
{
    std::unique_lock<std::mutex> lock(gpuMutex_, std::try_to_lock);
    for (int spins = 0; !lock.owns_lock(); lock.try_lock()) {
        if (++spins < 64) { SwitchToThread(); continue; }
        answerWindow();
        Sleep(1);
    }
    return lock;
}

// Queue wait with a watchdog: after 2 s one log line says who waits for what, then the wait goes on unchanged.
// [CHOSEN, not recovered] diagnostic only; it never gives up and never changes the result of the wait.
namespace {
template <class Pred, class State>
void watchedWait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, const char* stage, const char* waitsFor,
                 Pred pred, State state)
{
    for (int turns = 0; !cv.wait_for(lock, std::chrono::milliseconds(20), pred); ++turns) {
        static std::atomic<int> reported{0};
        if (turns == 100 && reported.fetch_add(1) < 16)
            log("[queue wait] %s has waited more than 2 s for %s; %s; thread %lu", stage, waitsFor, state().c_str(),
                static_cast<unsigned long>(GetCurrentThreadId()));
        lock.unlock();
        answerWindow();
        lock.lock();
    }
}
} // namespace

// Called with queueMutex_ held.
std::string Device::queueState() const
{
    char text[256];
    std::snprintf(text, sizeof text, "queue_ %zu, ready_ %zu, framesQueued_ %u of %u, submitBusy_ %d, translateBusy_ %d, split %d",
                  queue_.size(), ready_.size(), framesQueued_, static_cast<unsigned>(frameAhead_),
                  submitBusy_ ? 1 : 0, translateBusy_ ? 1 : 0, split_ ? 1 : 0);
    return text;
}

void Device::submitMain()
{
    // A backend that records lists in parallel (D3D12 with BF2_DX12_PARALLEL) takes every list that is waiting as one batch.
    // [CHOSEN, not recovered] BF2_DX12_PARALLEL_MIN: the lists are grouped by draw count in the backend, so more of them can wait in one batch (one ExecuteCommandLists)
    const uint32_t batchMax = gpuRef_->parallelWorkers() ? (std::getenv("BF2_DX12_PARALLEL_MIN") ? 32u : 8u) : 1u;
    for (;;) {
        std::vector<std::unique_ptr<Job>> batch;
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            std::deque<std::unique_ptr<Job>>& source = split_ ? ready_ : queue_;
            // no word about a long wait: nothing is drawn while a level loads
            queueCv_.wait(lock, [this, &source] { return (!source.empty() && !source.front()->pending) || (submitStop_ && (!split_ || translateDone_)); });
            if (source.empty() || source.front()->pending) return;
            // a job with a present ends the batch: the present runs after the lists before it and itself
            do {
                batch.push_back(std::move(source.front()));
                source.pop_front();
            } while (batch.size() < batchMax && !batch.back()->present && !source.empty() && !source.front()->pending);
            submitBusy_ = true;
        }
        queueCv_.notify_all();   // room in ready_ for the translate thread
        if (deferred_ && !split_) {   // the translation of the draw packets runs here, before the context is used
            const unsigned long long expandStart = perfNow();
            for (auto& j : batch) expand(*j);
            consumerTicks_ += perfNow() - expandStart;
        }
        {
            std::lock_guard<std::mutex> gpu(gpuMutex_);
            const unsigned long long busyStart = perfNow();
            std::vector<const bf2rhi::CommandList*> lists;   // in replay order: a job's expanded list, then its parts (BF2_DX_PARALLELX)
            for (auto& j : batch) {
                if (!j->early.empty()) lists.push_back(&j->early);
                if (!deferred_) { if (!j->list.empty()) lists.push_back(&j->list); continue; }
                if (!j->expanded.empty()) lists.push_back(&j->expanded);
                for (auto& part : j->parts) if (!part->empty()) lists.push_back(part.get());
            }
            if (lists.size() == 1) gpuRef_->submit(*lists[0]);
            else if (!lists.empty()) gpuRef_->submitBatch(lists.data(), lists.size());
            Job& last = *batch.back();
            if (last.present) lastPresentOk_ = gpuRef_->present(last.interval);
            else if (chunkDraws_ || aheadDraws_) gpuRef_->start(std::any_of(batch.begin(), batch.end(), [](const std::unique_ptr<Job>& j) { return j->now; }));
            consumerTicks_ += perfNow() - busyStart;
        }
        for (const auto& j : batch) if (j->draws) replayedLists_.fetch_add(1, std::memory_order_release);
        unsigned presents = 0;
        for (auto& j : batch) {
            j->early.reset();
            j->list.reset();
            j->expanded.reset();
            j->parts.clear();
            if (j->present) ++presents;
            j->present = false;
        }
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            for (unsigned i = 0; i < presents && framesQueued_; ++i) --framesQueued_;
            for (auto& j : batch) free_.push_back(std::move(j));
            submitBusy_ = false;
        }
        queueCv_.notify_all();
    }
}

// Stage 1 of BF2_DX_SPLIT: expands the draw thread's lists (see expand) and hands them to the submit thread.
void Device::translateMain()
{
    for (;;) {
        std::unique_ptr<Job> job;
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            watchedWait(queueCv_, lock, "translate thread", "a job or room in ready_",
                        [this] { return (submitStop_ && queue_.empty()) || (!queue_.empty() && !queue_.front()->pending && ready_.size() < 2); }, [this] { return queueState(); });
            if (queue_.empty()) { translateDone_ = true; queueCv_.notify_all(); return; }
            job = std::move(queue_.front());
            queue_.pop_front();
            translateBusy_ = true;
        }
        queueCv_.notify_all();   // room in queue_ for the draw thread
        const unsigned long long started = perfNow();
        expand(*job);
        translateTicks_ += perfNow() - started;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            ready_.push_back(std::move(job));
            translateBusy_ = false;
        }
        queueCv_.notify_all();
    }
}

void Device::syncGpu()
{
    if (boundContext()) { refuseInContext("syncGpu"); return; }
    if (!owner_ && (activeChildren() || pendingJobs_)) {   // Q1 check: this waits for the recording contexts; a lock the owner holds here that a worker needs would deadlock
        static std::atomic<int> noted{ 0 };
        if (noted.fetch_add(1) < 4) log("[ctx] syncGpu with recording contexts open (%u active): it waits for them", activeChildren());
    }
    if (!async_) return;
    std::unique_lock<std::mutex> lock(queueMutex_);
    const unsigned long long syncStart = perfNow();
    watchedWait(queueCv_, lock, "syncGpu", "the queues to drain",
                [this] { return queue_.empty() && ready_.empty() && !submitBusy_ && !translateBusy_; }, [this] { return queueState(); });
    syncTicks_ += perfNow() - syncStart;
    ++syncCount_;
}

// Moves the recorded list to the submit thread; at most two frames wait there.
void Device::enqueue(bool present, uint32_t interval, bool now)
{
    std::unique_ptr<Job> job;
    {
        const unsigned long long waitStart = perfNow();
        std::unique_lock<std::mutex> lock(queueMutex_);
        if (present) {
            queuedSum_ += framesQueued_;
            ++queuedSamples_;
            queuedMax_ = std::max(queuedMax_, framesQueued_);
            watchedWait(queueCv_, lock, "draw thread (present)", "a frame slot",
                        [this] { return framesQueued_ < frameAhead_; }, [this] { return queueState(); });
            ++framesQueued_;
        }
        watchedWait(queueCv_, lock, "draw thread (enqueue)", "room in queue_",
                    [this] { return queue_.size() - pendingJobs_ < (chunkDraws_ || aheadDraws_ ? 8u : 2u); }, [this] { return queueState(); });
        stallTicks_ += perfNow() - waitStart;
        if (!free_.empty()) { job = std::move(free_.back()); free_.pop_back(); }
        // A level has more lists on their way while it loads than a frame has later. The jobs that no frame came down to go, and their memory with them.
        unusedJobs_ = std::min(unusedJobs_, free_.size());
        if (present && ++unusedFor_ >= 128) {
            for (size_t i = 0; i < unusedJobs_; ++i) for (Held* h : free_[i]->held) h->drop();
            free_.erase(free_.begin(), free_.begin() + static_cast<std::ptrdiff_t>(unusedJobs_));
            unusedJobs_ = SIZE_MAX;
            unusedFor_ = 0;
        }
    }
    if (!job) job.reset(new Job);
    if (deferred_) {
        // The shaders of the finished job are not needed any more: only this thread may drop them (the reference counts are plain integers).
        for (Held* h : job->held) h->drop();
        job->held.clear();
        if (frameMem_) {   // the arena of this chunk goes with the job; the one of the job that came back waits two enqueues in limbo_ before it is reset
            if (job->arena) limbo_.push_back(std::move(job->arena));
            while (limbo_.size() > 2) {
                std::unique_ptr<FrameArena> old = std::move(limbo_.front());
                limbo_.pop_front();
                old->reset(frameMemPoison_);
                spare_.push_back(std::move(old));
            }
            job->arena = std::move(arena_);
            if (!spare_.empty()) { arena_ = std::move(spare_.front()); spare_.pop_front(); }
            else arena_.reset(new FrameArena);
            ++frameEpoch_;
        }
        job->items.swap(items_);
        job->passes.swap(passes_);
        job->packets.swap(packets_);
        std::swap(job->packetCount, packetCount_);
        job->held.swap(held_);
    }
    job->early.swap(early_);
    job->list.swap(list_);
    job->early.setLastUse(true);
    job->list.setLastUse(!deferred_);
    ++sentLists_;
    drawsSinceSent_ = 0;
    early_.reset();
    list_.reset();
    if (!deferred_) resetEmitted();
    chunkCount_ = 0;
    job->now = now;
    job->draws = true;
    job->present = present;
    job->interval = interval;
    { std::lock_guard<std::mutex> lock(queueMutex_); queue_.push_back(std::move(job)); }
    queueCv_.notify_all();
}

// The second thread copies it while this one goes on, and the memory of the list does not grow by copying all of itself over and over. It is no list of
// draws: the one that is being recorded stays the same, and its draws still come after.
void Device::sendEarlyList()
{
    constexpr size_t kEnough = 2u << 20;
    if (early_.data().size() < kEnough || !async_ || deferred_ || boundContext() || activeChildren()) return;
    std::unique_ptr<Job> job;
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        watchedWait(queueCv_, lock, "draw thread (buffers)", "room in queue_",
                    [this] { return queue_.size() - pendingJobs_ < 8u; }, [this] { return queueState(); });
        if (!free_.empty()) { job = std::move(free_.back()); free_.pop_back(); }
    }
    if (!job) job.reset(new Job);
    job->early.swap(early_);
    job->early.setLastUse(true);
    early_.reset();
    job->now = job->present = job->draws = false;
    { std::lock_guard<std::mutex> lock(queueMutex_); queue_.push_back(std::move(job)); }
    queueCv_.notify_all();
}

// The end of a frame: what was drawn goes to the card, and whoever asks for it hears of it without the draws that follow.
void Device::sendEvent()
{
    if (async_ && !deferred_ && aheadDraws_ && !queriesOpen_ && !boundContext() && !activeChildren()) enqueue(false, 0, false);
}

// What a level loads goes to the card as it comes. Nothing sent it before the next picture did, and by then one list held the textures of the level, and the
// pages that carry them once more.
void Device::sendUploads()
{
    constexpr size_t kEnough = 8u << 20;
    if (list_.data().size() < kEnough || deferred_ || !aheadDraws_ || queriesOpen_ || boundContext() || activeChildren()) return;
    flush();
}

void Device::flush()
{
    if (boundContext()) { refuseInContext("flush"); return; }   // a recorded list never sends itself
    if (activeChildren()) { static std::atomic<int> noted{0}; if (noted.fetch_add(1) < 4) log("[ctx] flush with recording contexts not joined yet (the engine joins before its first world draw); the owner list goes first"); }
    D9_DEVICE_LOCK();
    if (list_.empty() && early_.empty()) return;
    const unsigned long long started = perfNow();
    if (async_) {
        enqueue(false, 0);
    } else {
        if (!early_.empty()) gpuRef_->submit(early_);
        gpuRef_->submit(list_);
        ++sentLists_;
        drawsSinceSent_ = 0;
        early_.reset();
        list_.reset();
        resetEmitted();
    }
    perfStats().flush += perfNow() - started;
}

void Device::sendAhead(uint32_t atLeast)
{
    if (deferred_ || !aheadDraws_ || drawsSinceSent_ < atLeast || queriesOpen_ || boundContext() || activeChildren()) return;
    if (async_) return enqueue(false, 0, false);        // the submit thread starts the card (submitMain)
    flush();
    gpuRef_->start(false);
}

ImageRef Device::createImage(UINT width, UINT height, UINT depth, UINT faces, UINT levels, DWORD usage,
                             D3DFORMAT format, D3DPOOL pool)
{
    D9_DEVICE_LOCK();
    const FormatMap* f = findFormat(format);
    if (!f || !width || !height) {
        log("unsupported texture %ux%u format %lu", width, height, static_cast<unsigned long>(format));
        return nullptr;
    }
    uint32_t full = 1;
    while ((std::max({ width, height, depth }) >> full) != 0) ++full;
    if (!levels || levels > full) levels = full;
    if ((usage & D3DUSAGE_AUTOGENMIPMAP) && levels > 1)
        log("[FRONTIER] D3DUSAGE_AUTOGENMIPMAP with %u levels: the levels below 0 are not regenerated (retail uses it only with 1 level)", unsigned(levels));
    ImageRef image = std::make_shared<Image>();
    image->device = home();
    image->format = f;
    image->d3dFormat = format;
    image->pool = pool;
    image->usage = usage;
    image->faces = faces;
    image->levels = levels;
    image->data.resize(static_cast<size_t>(faces) * levels);
    for (uint32_t face = 0; face < faces; ++face) {
        for (uint32_t level = 0; level < levels; ++level) {
            Level& l = image->at(face, level);
            l.width = std::max(1u, width >> level);
            l.height = std::max(1u, height >> level);
            l.depth = std::max(1u, depth >> level);
            l.pitch = (rowBytes(*f, l.width) + 3) & ~3u;
            l.slice = l.pitch * rowCount(*f, l.height);
        }
    }
    if (pool != D3DPOOL_SYSTEMMEM && pool != D3DPOOL_SCRATCH) {
        bf2rhi::TextureDesc d;
        d.width = width;
        d.height = height;
        d.depth = depth;
        d.levels = levels;
        d.format = f->rhi;
        d.cube = faces == 6;
        d.opaque = format == D3DFMT_X8R8G8B8;
        if (creatingSamples_ > 1 && (usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL))) d.samples = creatingSamples_;
        if (usage & D3DUSAGE_RENDERTARGET) d.usage |= bf2rhi::UsageRenderTarget;
        if (usage & D3DUSAGE_DEPTHSTENCIL) d.usage |= bf2rhi::UsageDepthStencil;
        // StretchRect may need to draw into an image that was not created as a target (none so far).
        if ((d.usage & bf2rhi::UsageRenderTarget) && d.format == Format::BGRX8) d.format = Format::BGRA8; // copy compatible with the back buffer
        // BF2_DX_RESOLVE=plain: the average of the numbers, as DXVK's d3d9.dll makes it, for pictures that are compared with that one.
        static const bool plain = [] { const char* v = std::getenv("BF2_DX_RESOLVE"); return v && !std::strcmp(v, "plain"); }();
        d.light = d.samples > 1 && d.format == Format::BGRA8 && !plain;
        image->texture = gpuRef_->createTexture(d);
        if (!image->texture) {
            log("texture creation failed: %s", gpuRef_->lastError().c_str());
            return nullptr;
        }
    }
    return image;
}

HRESULT Device::CreateTexture(UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                              IDirect3DTexture9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    ImageRef image = createImage(w, h, 1, 1, levels, usage, format, pool);
    if (!image) return D3DERR_INVALIDCALL;
    Texture* t = new Texture;
    t->base.image = image;
    *out = t;
    return D3D_OK;
}

HRESULT Device::CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                  IDirect3DCubeTexture9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    ImageRef image = createImage(edge, edge, 1, 6, levels, usage, format, pool);
    if (!image) return D3DERR_INVALIDCALL;
    CubeTexture* t = new CubeTexture;
    t->base.image = image;
    *out = t;
    return D3D_OK;
}

HRESULT Device::CreateVolumeTexture(UINT w, UINT h, UINT d, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                    IDirect3DVolumeTexture9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    ImageRef image = createImage(w, h, std::max(1u, d), 1, levels, usage, format, pool);
    if (!image) return D3DERR_INVALIDCALL;
    VolumeTexture* t = new VolumeTexture;
    t->base.image = image;
    *out = t;
    return D3D_OK;
}

HRESULT Device::CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** out,
                                   HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out || !length) return D3DERR_INVALIDCALL;
    VertexBuffer* b = new VertexBuffer;
    b->data.device = home();
    b->data.usage = usage;
    b->data.pool = pool;
    b->data.vertices = true;
    b->data.allot(length);
    b->data.buffer = gpuRef_->createBuffer(bf2rhi::BufferKind::Vertex, length, (usage & D3DUSAGE_DYNAMIC) != 0, nullptr);
    b->fvf = fvf;
    if (!b->data.buffer) {
        b->Release();
        return D3DERR_OUTOFVIDEOMEMORY;
    }
    *out = b;
    return D3D_OK;
}

HRESULT Device::CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** out,
                                  HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out || !length) return D3DERR_INVALIDCALL;
    IndexBuffer* b = new IndexBuffer;
    b->data.device = home();
    b->data.usage = usage;
    b->data.pool = pool;
    b->data.allot(length);
    b->data.buffer = gpuRef_->createBuffer(bf2rhi::BufferKind::Index, length, (usage & D3DUSAGE_DYNAMIC) != 0, nullptr);
    b->format = format;
    if (!b->data.buffer) {
        b->Release();
        return D3DERR_OUTOFVIDEOMEMORY;
    }
    *out = b;
    return D3D_OK;
}

// A surface that is not part of a texture owns its image and counts its own references.
Surface* Device::standaloneSurface(UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool)
{
    D9_DEVICE_LOCK();
    ImageRef image = createImage(width, height, 1, 1, 1, usage, format, pool);
    return image ? new Surface(image, 0, 0, nullptr) : nullptr;
}

// As Direct3D 9: the samples that were asked for or no surface at all. With others it could not be drawn into together with the depth buffer.
Surface* Device::sampledSurface(UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DMULTISAMPLE_TYPE type)
{
    const uint32_t samples = type >= D3DMULTISAMPLE_2_SAMPLES ? static_cast<uint32_t>(type) : 1u;
    const FormatMap* f = findFormat(format);
    if (samples > 1 && (!f || gpuRef_->supportedSamples(f->rhi, samples) != samples)) return nullptr;
    creatingSamples_ = samples;
    Surface* const made = standaloneSurface(width, height, format, usage, D3DPOOL_DEFAULT);
    creatingSamples_ = 1;
    return made;
}

HRESULT Device::CreateRenderTarget(UINT w, UINT h, D3DFORMAT format, D3DMULTISAMPLE_TYPE type, DWORD, BOOL,
                                   IDirect3DSurface9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = sampledSurface(w, h, format, D3DUSAGE_RENDERTARGET, type);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT format, D3DMULTISAMPLE_TYPE type, DWORD, BOOL,
                                          IDirect3DSurface9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = sampledSurface(w, h, format, D3DUSAGE_DEPTHSTENCIL, type);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateOffscreenPlainSurface(UINT w, UINT h, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** out,
                                            HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = standaloneSurface(w, h, format, 0, pool);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

// ------------------------------------------------------------------------------------------------ copies

HRESULT Device::UpdateSurface(IDirect3DSurface9* source, const RECT* rect, IDirect3DSurface9* destination,
                              const POINT* point)
{
    D9_DEVICE_LOCK();
    Surface* from = static_cast<Surface*>(source);
    Surface* to = static_cast<Surface*>(destination);
    if (!from || !to || from->image->format != to->image->format) return D3DERR_INVALIDCALL;
    const uint32_t fromSub = from->face * from->image->levels + from->level;
    const uint32_t toSub = to->face * to->image->levels + to->level;
    from->image->bringBack(fromSub);
    to->image->bringBack(toSub);
    from->image->memoryFor(fromSub);
    to->image->memoryFor(toSub);
    const Level& a = from->image->data[fromSub];
    Level& b = to->image->data[toSub];
    RECT r = { 0, 0, static_cast<LONG>(a.width), static_cast<LONG>(a.height) };
    if (rect) r = *rect;
    const POINT p = point ? *point : POINT{ 0, 0 };
    if (r.right <= r.left || r.bottom <= r.top || p.x < 0 || p.y < 0) return D3DERR_INVALIDCALL;
    const FormatMap& f = *from->image->format;
    const uint32_t width = std::min<uint32_t>(r.right - r.left, b.width - p.x);
    const uint32_t height = std::min<uint32_t>(r.bottom - r.top, b.height - p.y);
    const uint32_t columns = rowBytes(f, width), rows = rowCount(f, height);
    for (uint32_t y = 0; y < rows; ++y) {
        const size_t src = (static_cast<size_t>(f.block ? r.top / 4 : r.top) + y) * a.pitch +
                           static_cast<size_t>(f.block ? r.left / 4 : r.left) * f.bytes;
        const size_t dst = (static_cast<size_t>(f.block ? p.y / 4 : p.y) + y) * b.pitch +
                           static_cast<size_t>(f.block ? p.x / 4 : p.x) * f.bytes;
        std::memcpy(b.memory.data() + dst, a.memory.data() + src, columns);
    }
    const RECT written = { p.x, p.y, static_cast<LONG>(p.x + width), static_cast<LONG>(p.y + height) };
    to->image->upload(toSub, &written);
    return D3D_OK;
}

HRESULT Device::UpdateTexture(IDirect3DBaseTexture9* source, IDirect3DBaseTexture9* destination)
{
    D9_DEVICE_LOCK();
    BaseTexture* a = fromInterface(source);
    BaseTexture* b = fromInterface(destination);
    if (!a || !b || a->image->format != b->image->format || a->image->faces != b->image->faces)
        return D3DERR_INVALIDCALL;
    const uint32_t skip = a->image->levels - std::min(a->image->levels, b->image->levels);
    for (uint32_t face = 0; face < a->image->faces; ++face) {
        for (uint32_t level = 0; level < b->image->levels && level + skip < a->image->levels; ++level) {
            const Level& from = a->image->at(face, level + skip);
            a->image->bringBack(face * a->image->levels + level + skip);
            if (from.memory.empty()) continue;
            const uint32_t sub = face * b->image->levels + level;
            b->image->bringBack(sub);
            b->image->memoryFor(sub);
            Level& to = b->image->data[sub];
            std::memcpy(to.memory.data(), from.memory.data(), std::min(to.memory.size(), from.memory.size()));
            b->image->upload(sub, nullptr);
        }
    }
    return D3D_OK;
}

HRESULT Device::GetRenderTargetData(IDirect3DSurface9* source, IDirect3DSurface9* destination)
{
    if (boundContext()) { refuseInContext("GetRenderTargetData"); return D3DERR_INVALIDCALL; }
    D9_DEVICE_LOCK();
    Surface* from = static_cast<Surface*>(source);
    Surface* to = static_cast<Surface*>(destination);
    if (!from || !to || !from->image->texture) return D3DERR_INVALIDCALL;
    const uint32_t fromSub = from->face * from->image->levels + from->level;
    const uint32_t toSub = to->face * to->image->levels + to->level;
    if (from->image->data[fromSub].width != to->image->data[toSub].width ||
        from->image->data[fromSub].height != to->image->data[toSub].height ||
        from->image->format->bytes != to->image->format->bytes) return D3DERR_INVALIDCALL;
    if (!from->image->download(fromSub)) return D3DERR_INVALIDCALL;
    to->image->memoryFor(toSub);
    const Level& a = from->image->data[fromSub];
    Level& b = to->image->data[toSub];
    std::memcpy(b.memory.data(), a.memory.data(), std::min(a.memory.size(), b.memory.size()));
    return D3D_OK;
}

HRESULT Device::GetFrontBufferData(UINT, IDirect3DSurface9* destination)
{
    D9_DEVICE_LOCK();
    // the back buffer of the last frame stands in for the front buffer (screenshots)
    return destination && backBuffer_ ? GetRenderTargetData(backBuffer_, destination) : D3DERR_INVALIDCALL;
}

HRESULT Device::StretchRect(IDirect3DSurface9* source, const RECT* fromRect, IDirect3DSurface9* destination,
                            const RECT* toRect, D3DTEXTUREFILTERTYPE filter)
{
    D9_DEVICE_LOCK();
    Surface* from = static_cast<Surface*>(source);
    Surface* to = static_cast<Surface*>(destination);
    if (!from || !to || !from->image->texture || !to->image->texture) return D3DERR_INVALIDCALL;
    // A multisampled source is resolved first: whole and same-size copies go straight to the resolve in copyTexture,
    // anything else (sub-rectangle, scaling) resolves to a temporary single-sample image that then acts as the source.
    // a reversed depth buffer has a stencil or none (Image::other): the copy as the source has it now
    if (bf2rhi::formatIsReversedDepth(from->image->texture->format) && bf2rhi::formatIsReversedDepth(to->image->texture->format) &&
        from->image->texture->format != to->image->texture->format && useDepth(*to->image, from->image->texture->format)) {
        to->image->otherFresh = false;
        noteAll();                      // it may be bound to be read
    }
    // [CHOSEN, not recovered] A target without an alpha takes none from the picture that is copied into it: Direct3D 9 reads 1 there.
    const bool leavesAlpha = to->image->d3dFormat == D3DFMT_X8R8G8B8 && from->image->d3dFormat != D3DFMT_X8R8G8B8 && !gpuRef_->readsOpaque();
    ImageRef sourceImage = from->image;
    uint32_t sourceFace = from->face, sourceLevel = from->level;
    {
        const Level& m = from->image->at(from->face, from->level);
        if (from->image->texture->samples > 1) {
            const bool whole = (!fromRect || (fromRect->left == 0 && fromRect->top == 0 &&
                                              fromRect->right == static_cast<LONG>(m.width) && fromRect->bottom == static_cast<LONG>(m.height))) &&
                               (!toRect || (toRect->left == 0 && toRect->top == 0 &&
                                            toRect->right == static_cast<LONG>(to->image->at(to->face, to->level).width) &&
                                            toRect->bottom == static_cast<LONG>(to->image->at(to->face, to->level).height)));
            const bool direct = !leavesAlpha && whole && m.width == to->image->at(to->face, to->level).width &&
                                m.height == to->image->at(to->face, to->level).height &&
                                from->image->texture->format == to->image->texture->format && to->image->texture->samples == 1 &&
                                (!(from->image->usage & D3DUSAGE_DEPTHSTENCIL) || gpuRef_->resolvesDepth());
            if (!direct) {
                if (from->image->usage & D3DUSAGE_DEPTHSTENCIL) { log("StretchRect: partial copy from a multisampled depth surface is not supported"); return D3DERR_INVALIDCALL; }
                ImageRef temp = createImage(m.width, m.height, 1, 1, 1, D3DUSAGE_RENDERTARGET, from->image->d3dFormat, D3DPOOL_DEFAULT);
                if (!temp || !temp->texture) return D3DERR_INVALIDCALL;
                bf2rhi::Region all;
                list_.copyTexture(temp->texture, all, from->image->texture, all);
                sourceImage = temp;
                sourceFace = 0;
                sourceLevel = 0;
            }
        }
    }
    const Level& a = sourceImage->at(sourceFace, sourceLevel);
    const Level& b = to->image->at(to->face, to->level);
    RECT r = { 0, 0, static_cast<LONG>(a.width), static_cast<LONG>(a.height) };
    RECT w = { 0, 0, static_cast<LONG>(b.width), static_cast<LONG>(b.height) };
    if (fromRect) r = *fromRect;
    if (toRect) w = *toRect;
    const bool sameSize = r.right - r.left == w.right - w.left && r.bottom - r.top == w.bottom - w.top;
    const bool depth = (sourceImage->usage & D3DUSAGE_DEPTHSTENCIL) != 0;
    if (sameSize && !leavesAlpha && sourceImage->texture->format == to->image->texture->format && to->image->texture->samples == 1) {
        bf2rhi::Region src, dst;
        src.face = sourceFace;
        src.level = sourceLevel;
        dst.face = to->face;
        dst.level = to->level;
        if (!depth) { // a depth image can only be copied whole
            src.x = r.left;
            src.y = r.top;
            src.width = r.right - r.left;
            src.height = r.bottom - r.top;
            dst.x = w.left;
            dst.y = w.top;
        }
        list_.copyTexture(to->image->texture, dst, sourceImage->texture, src);
        return D3D_OK;
    }
    Target target;
    target.image = to->image;
    target.face = to->face;
    target.level = to->level;
    return blit(sourceImage, sourceFace * sourceImage->levels + sourceLevel, r, target, w, filter == D3DTEXF_LINEAR)
               ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::ColorFill(IDirect3DSurface9* surface, const RECT* rect, D3DCOLOR color)
{
    D9_DEVICE_LOCK();
    Surface* s = static_cast<Surface*>(surface);
    if (!s || rect || !s->image->texture ||
        !(s->image->texture->usage & bf2rhi::UsageRenderTarget)) return D3DERR_INVALIDCALL;
    const float rgba[4] = { ((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f,
                            (color >> 24) / 255.0f };
    bf2rhi::PassDesc pass;
    pass.colorCount = 1;
    pass.color[0].texture = s->image->texture;
    pass.color[0].face = s->face;
    pass.color[0].level = s->level;
    usePass(pass);
    list_.clear(bf2rhi::ClearColor, rgba, 1.0f, 0);
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ targets and clear

void Device::setTarget(Target& target, IDirect3DSurface9* surface)
{
    changed_ |= ChangedTargets | ChangedView;       // SetRenderTarget moves the viewport, too
    D9_DEVICE_LOCK();
    Surface* s = static_cast<Surface*>(surface);
    if (s) s->AddRef();
    if (target.surface) target.surface->Release();
    target.surface = s;
    target.image = s ? s->image : nullptr;
    target.face = s ? s->face : 0;
    target.level = s ? s->level : 0;
}

HRESULT Device::SetRenderTarget(DWORD index, IDirect3DSurface9* surface)
{
    D9_DEVICE_LOCK();
    if (index >= 4 || (index == 0 && !surface)) return D3DERR_INVALIDCALL;
    {   // D3D9 refuses a surface that has no image behind it (a released or foreign surface) instead of dereferencing it
        const Surface* const s = static_cast<const Surface*>(surface);
        if (s && (!s->image || s->face >= s->image->faces || s->level >= s->image->levels)) {
            log("[UAF?] SetRenderTarget(%lu): surface %p without a usable image refused (a released or destroyed surface; set BF2_DX_UAFMARK=1 to name the use after free)",
                static_cast<unsigned long>(index), static_cast<const void*>(s));
            return D3DERR_INVALIDCALL;
        }
    }
    setTarget(targets_[index], surface);
    if (index == 0) {
        const Level& l = targets_[0].image->at(targets_[0].face, targets_[0].level);
        {   // [TEMP] BF2_DX_TARGETLOG=1: each distinct render target (format, size) the first time it is set
            static const bool targetLog = std::getenv("BF2_DX_TARGETLOG") != nullptr;
            static std::set<unsigned long long> seen;
            const unsigned long long key = (unsigned long long(targets_[0].image->d3dFormat) << 48) ^ (unsigned long long(l.width) << 24) ^ l.height;
            if (targetLog && seen.insert(key).second)
                log("target set: D3DFORMAT %u %ux%u depth=%u", unsigned(targets_[0].image->d3dFormat), unsigned(l.width), unsigned(l.height),
                    unsigned(depth_.image ? depth_.image->d3dFormat : 0));
        }
        touch(state.viewport);
        touch(state.scissor);
        state.viewport = { 0, 0, l.width, l.height, 0.0f, 1.0f };
        state.scissor = { 0, 0, static_cast<LONG>(l.width), static_cast<LONG>(l.height) };
    }
    return D3D_OK;
}

HRESULT Device::GetRenderTarget(DWORD index, IDirect3DSurface9** out)
{
    D9_DEVICE_LOCK();
    if (index >= 4 || !out) return D3DERR_INVALIDCALL;
    *out = targets_[index].surface;
    if (!*out) return D3DERR_NOTFOUND;
    (*out)->AddRef();
    return D3D_OK;
}

HRESULT Device::SetDepthStencilSurface(IDirect3DSurface9* surface)
{
    D9_DEVICE_LOCK();
    setTarget(depth_, surface);
    return D3D_OK;
}

HRESULT Device::GetDepthStencilSurface(IDirect3DSurface9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = depth_.surface;
    if (!*out) return D3DERR_NOTFOUND;
    (*out)->AddRef();
    return D3D_OK;
}

static const bool g_noReadOnlyDepth = std::getenv("BF2_DX_NOREADONLYDEPTH") != nullptr;

bool Device::useDepth(Image& image, bf2rhi::Format format) const
{
    if (!image.texture || image.texture->format == format) return image.texture != nullptr;
    if (!image.other) {
        bf2rhi::TextureDesc d;
        d.width = image.texture->width;
        d.height = image.texture->height;
        d.levels = image.texture->levels;
        d.usage = image.texture->usage;
        d.samples = image.texture->samples;
        d.format = format;
        image.other = gpuRef_->createTexture(d);
        image.otherFresh = true;
        if (!image.other) {
            log("depth buffer with a stencil: %s", gpuRef_->lastError().c_str());
            return false;
        }
    }
    std::swap(image.texture, image.other);
    return true;
}

void Device::chooseDepth(Image& image) const
{
    if (!image.texture || !bf2rhi::formatIsReversedDepth(image.texture->format)) return;
    if (image.bothAsked) image.bothLeft = 240;
    else if (image.bothLeft) --image.bothLeft;
    image.bothAsked = false;
    const bf2rhi::Format wanted = image.bothLeft ? bf2rhi::Format::ReversedDepthStencil : bf2rhi::Format::ReversedDepth;
    if (image.texture->format == wanted || !useDepth(image, wanted)) return;
    static std::atomic<unsigned> told{ 0 };
    if (told.fetch_add(1) < 8) log("depth: %s", image.bothLeft ? "a draw wants the stencil and the depth, both are kept" : "without a stencil again");
}

bf2rhi::PassDesc Device::drawPass() const
{
    bf2rhi::PassDesc pass = targetPass();
    if (state.render[D3DRS_STENCILENABLE] && pass.depth && bf2rhi::formatIsReversedDepth(pass.depth->format)) {
        const bool depthToo = state.render[D3DRS_ZENABLE] && (state.render[D3DRS_ZWRITEENABLE] || state.render[D3DRS_ZFUNC] != D3DCMP_ALWAYS);
        const bool reads = state.render[D3DRS_STENCILFUNC] != D3DCMP_ALWAYS;
        Image& image = *depth_.image;
        if (reads && (depthToo || image.worldMarks)) image.bothAsked = true;
        else if (depthToo) image.worldMarks = true;             // nothing is lost as long as nobody reads them
        else if (!bf2rhi::formatHasStencil(pass.depth->format) && useDepth(image, bf2rhi::Format::ReversedDepthStencil)) {
            std::swap(image.texture, image.other);          // it stays the other one
            pass.depth = image.other;
            image.otherMarked = true;
        }
    }
    // Drawn by pixel centres (drawPipeline), which wants no depth buffer. The last full-screen passes leave it bound without using it.
    if (pass.depth && pass.depth->samples > 1 && !state.render[D3DRS_MULTISAMPLEANTIALIAS] && !state.render[D3DRS_ZENABLE] && !state.render[D3DRS_STENCILENABLE])
        pass.depth.reset();
    if (g_noReadOnlyDepth || !pass.depth || pass.depth->samples > 1 || !(pass.depth->usage & bf2rhi::UsageSampled)) return pass;
    const DWORD(&rs)[256] = state.render;
    const bool stencilWrites = rs[D3DRS_STENCILENABLE] && rs[D3DRS_STENCILWRITEMASK] != 0;
    if (rs[D3DRS_ZWRITEENABLE] || stencilWrites) return pass;
    bool reads = list_.inPass() && pass_.depthReadOnly && pass_.depth == pass.depth;   // stay read-only: no pass break for a draw that writes nothing
    for (uint32_t i = 0; i < kStages && !reads; ++i) {
        const BaseTexture* t = fromInterface(state.textures[i]);
        reads = t && t->image && t->image->texture == pass.depth;
    }
    pass.depthReadOnly = reads;
    return pass;
}

bf2rhi::PassDesc Device::targetPass() const
{
    bf2rhi::PassDesc pass;
    for (uint32_t i = 0; i < 4; ++i) {
        if (!targets_[i].image) continue;
        pass.color[i].texture = targets_[i].image->texture;
        pass.color[i].face = targets_[i].face;
        pass.color[i].level = targets_[i].level;
        pass.colorCount = i + 1;
    }
    if (depth_.image) pass.depth = depth_.image->texture;
    return pass;
}

void Device::usePass(const bf2rhi::PassDesc& pass)
{
    bool same = list_.inPass() && pass.colorCount == pass_.colorCount && pass.depth == pass_.depth && pass.depthReadOnly == pass_.depthReadOnly;
    for (uint32_t i = 0; same && i < pass.colorCount; ++i)
        same = pass.color[i].texture == pass_.color[i].texture && pass.color[i].face == pass_.color[i].face &&
               pass.color[i].level == pass_.color[i].level;
    if (same) return;
    sendAhead(aheadDraws_ / 3);
    pass_ = pass;
    if (deferred_) {   // the submit thread opens the pass (Device::expand); this list only notes that one is open
        DeferredItem item;
        item.kind = DeferredItem::Pass;
        item.passOpenBefore = list_.inPass();
        item.offset = static_cast<uint32_t>(list_.data().size());
        item.index = static_cast<uint32_t>(passes_.size());
        passes_.push_back(pass);
        items_.push_back(item);
        list_.setInPass(true);
    } else {
        list_.beginPass(pass);
        resetEmittedTextures();   // a pass clears the texture bindings
    }
    if (pass.depth && depth_.image && depth_.image->otherFresh && pass.depth == depth_.image->other) {
        list_.clear(bf2rhi::ClearDepth | bf2rhi::ClearStencil, nullptr, 1.0f, 0);
        depth_.image->otherFresh = false;
        depth_.image->otherStencil = 0;
    }
}

// [CHOSEN, not recovered] Direct3D 9 wants the colour targets and the depth-stencil surface to have the same samples. With others the driver of an RTX 4070 Ti
// says that all went well and draws nothing, whether the depth is tested or not; so does this layer. (DXVK's d3d9.dll draws.) The layer used to pass the
// mismatch on to the backend: a 1-sample full-screen pass such as the gas mask with a multisampled depth buffer still bound. BF2_DX_MSAAMISMATCH=pass restores that. Logged: first 8, then a count per perf line.
bool Device::msaaMismatch(const char* what)
{
    if (!depth_.image || !depth_.image->texture) return false;
    const uint32_t depthSamples = depth_.image->texture->samples;
    bool mismatch = false;
    uint32_t colour = 1;
    for (const Target& t : targets_) {
        if (!t.image || !t.image->texture) continue;
        if (t.image->texture->samples != depthSamples) { mismatch = true; colour = t.image->texture->samples; break; }
    }
    if (!mismatch) return false;
    static const bool pass = [] { const char* v = std::getenv("BF2_DX_MSAAMISMATCH"); return v && !std::strcmp(v, "pass"); }();
    if (pass) return false;
    static std::atomic<unsigned> logged{ 0 };
    if (logged.fetch_add(1) < 8)
        log("MSAA mismatch: %s refused, colour target %u samples, depth buffer %u samples (as Direct3D 9; BF2_DX_MSAAMISMATCH=pass keeps it)", what, colour, depthSamples);
    return true;
}

HRESULT Device::Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    D9_DEVICE_LOCK();
    if ((flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)) && msaaMismatch("Clear")) return D3D_OK;   // a colour-only clear does not touch the depth buffer
    // [CHOSEN, not recovered] The alpha of an X8 target is 1, whatever it is cleared to; draws do not write it (drawPipeline).
    const bool opaque = targets_[0].image && targets_[0].image->d3dFormat == D3DFMT_X8R8G8B8;
    const float rgba[4] = { ((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f,
                            opaque ? 1.0f : (color >> 24) / 255.0f };
    // D3D9 rejects the whole clear when it names a buffer that is not there
    if ((flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)) && !depth_.image) return D3DERR_INVALIDCALL;
    // D3D9 clears only the viewport, D3D11 the whole image. A partial clear is drawn.
    const Level* l = targets_[0].image ? &targets_[0].image->at(targets_[0].face, targets_[0].level) : nullptr;
    const D3DVIEWPORT9& v = state.viewport;
    // The shaders with which the game draws its shadow maps leave the scissor test on, and a new target puts the scissor around the whole of it: that is how
    // every frame begins. The card clears that much faster than it draws it.
    const RECT& cut = state.scissor;
    const bool within = l && state.render[D3DRS_SCISSORTESTENABLE] &&
                        (cut.left > 0 || cut.top > 0 || cut.right < static_cast<LONG>(l->width) || cut.bottom < static_cast<LONG>(l->height));
    const bool whole = !count && l && !v.X && !v.Y && v.Width >= l->width && v.Height >= l->height && !within;
    if ((flags & D3DCLEAR_ZBUFFER) && (whole || !l)) {
        Image& image = *depth_.image;
        const bf2rhi::TextureRef before = image.texture;
        chooseDepth(image);
        if (image.texture != before) {
            noteAll();                                      // the next draw opens a pass and takes a pipeline, though no state is another
            if (bf2rhi::formatHasStencil(image.texture->format)) {
                if (image.otherFresh && !(flags & D3DCLEAR_STENCIL)) {
                    flags |= D3DCLEAR_STENCIL;              // it has never been written
                    stencil = 0;
                }
                image.otherFresh = false;
            } else image.otherMarked = true;                // what the stencil holds stays until it is cleared
        }
    }
    if (flags & D3DCLEAR_STENCIL) depth_.image->worldMarks = false;
    if ((flags & D3DCLEAR_STENCIL) && depth_.image->texture->format == bf2rhi::Format::ReversedDepth) {     // the stencil is in another image (Image::other)
        if (!whole && l) {
            if (flags != D3DCLEAR_STENCIL) {
                Clear(count, rects, flags & ~D3DCLEAR_STENCIL, color, z, stencil);
                return Clear(count, rects, D3DCLEAR_STENCIL, color, z, stencil);
            }
        } else {
            Image& image = *depth_.image;
            if (image.otherMarked || image.otherStencil != static_cast<uint8_t>(stencil)) {
                bf2rhi::PassDesc masks = targetPass();
                if (useDepth(image, bf2rhi::Format::ReversedDepthStencil)) {
                    std::swap(image.texture, image.other);
                    masks.depth = image.other;
                    usePass(masks);
                    list_.clear(bf2rhi::ClearDepth | bf2rhi::ClearStencil, nullptr, 1.0f, static_cast<uint8_t>(stencil));
                    noteAll();                              // the pass that is open now is not that of the draws
                    image.otherFresh = image.otherMarked = false;
                    image.otherStencil = static_cast<uint8_t>(stencil);
                }
            }
            flags &= ~D3DCLEAR_STENCIL;
            if (!flags) return D3D_OK;
        }
    }
    uint32_t what = 0;
    if (flags & D3DCLEAR_TARGET) what |= bf2rhi::ClearColor;
    if (flags & D3DCLEAR_ZBUFFER) what |= bf2rhi::ClearDepth;
    if (flags & D3DCLEAR_STENCIL) what |= bf2rhi::ClearStencil;
    const bf2rhi::PassDesc pass = targetPass();
    const bf2rhi::TextureRef& depth = pass.depth;
    usePass(pass);
    if (whole || !l) {
        list_.clear(what, rgba, z, static_cast<uint8_t>(stencil));
        return D3D_OK;
    }
    std::vector<D3DRECT> areas;
    RECT bounds = { static_cast<LONG>(v.X), static_cast<LONG>(v.Y), static_cast<LONG>(v.X + v.Width),
                    static_cast<LONG>(v.Y + v.Height) };
    if (state.render[D3DRS_SCISSORTESTENABLE]) IntersectRect(&bounds, &bounds, &state.scissor);
    for (DWORD i = 0; i < std::max<DWORD>(count, 1); ++i) {
        RECT r = bounds;
        if (count && rects) {
            const RECT a = { rects[i].x1, rects[i].y1, rects[i].x2, rects[i].y2 };
            IntersectRect(&r, &a, &bounds);
        }
        if (r.right > r.left && r.bottom > r.top) areas.push_back({ r.left, r.top, r.right, r.bottom });
    }
    // draw a quad per area with the clear values; the device state is restored afterwards
    State saved = state;
    holdAll(saved, true);
    noteAll();
    struct Vertex { float x, y, z, rhw; DWORD color; };
    DWORD (&rs)[256] = state.render;
    rs[D3DRS_ALPHABLENDENABLE] = rs[D3DRS_ALPHATESTENABLE] = rs[D3DRS_SCISSORTESTENABLE] = 0;
    rs[D3DRS_FOGENABLE] = 0;
    rs[D3DRS_CULLMODE] = D3DCULL_NONE;
    rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
    rs[D3DRS_ZENABLE] = depth ? TRUE : FALSE;
    rs[D3DRS_ZFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_ZWRITEENABLE] = (flags & D3DCLEAR_ZBUFFER) != 0;
    rs[D3DRS_STENCILENABLE] = (flags & D3DCLEAR_STENCIL) != 0;
    rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_STENCILPASS] = D3DSTENCILOP_REPLACE;
    rs[D3DRS_STENCILREF] = stencil;
    rs[D3DRS_STENCILWRITEMASK] = 0xFF;
    rs[D3DRS_TWOSIDEDSTENCILMODE] = 0;
    for (int i = 0; i < 4; ++i) {
        const D3DRENDERSTATETYPE id = i == 0 ? D3DRS_COLORWRITEENABLE : i == 1 ? D3DRS_COLORWRITEENABLE1
                                    : i == 2 ? D3DRS_COLORWRITEENABLE2 : D3DRS_COLORWRITEENABLE3;
        rs[id] = (flags & D3DCLEAR_TARGET) ? 0xF : 0;
    }
    bindHeld(state.vertexShader, static_cast<VertexShader*>(nullptr));
    bindHeld(state.pixelShader, static_cast<PixelShader*>(nullptr));
    state.stage[0][D3DTSS_COLOROP] = state.stage[0][D3DTSS_ALPHAOP] = D3DTOP_SELECTARG1;
    state.stage[0][D3DTSS_COLORARG1] = state.stage[0][D3DTSS_ALPHAARG1] = D3DTA_DIFFUSE;
    state.stage[1][D3DTSS_COLOROP] = D3DTOP_DISABLE;
    state.viewport.MinZ = 0.0f;
    state.viewport.MaxZ = 1.0f;
    for (const D3DRECT& a : areas) {
        const float x0 = a.x1 - 0.5f, y0 = a.y1 - 0.5f, x1 = a.x2 - 0.5f, y1 = a.y2 - 0.5f;
        const Vertex quad[4] = { { x0, y0, z, 1, color }, { x1, y0, z, 1, color }, { x0, y1, z, 1, color },
                                 { x1, y1, z, 1, color } };
        if (prepareDraw(D3DPT_TRIANGLESTRIP, declarationForFvf(D3DFVF_XYZRHW | D3DFVF_DIFFUSE),
                        D3DFVF_XYZRHW | D3DFVF_DIFFUSE)) {
            uint32_t offset;
            const bf2rhi::BufferRef buffer = scratch(bf2rhi::BufferKind::Vertex, quad, sizeof quad, offset);
            bindStreamBuffer(0, buffer, offset, sizeof(Vertex));
            drawArrays(4, 0);
            finishDraw();
        }
    }
    holdAll(state, false);
    state = saved; // takes over the holds
    noteAll();
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ presentation

void Device::defaults()
{
    D9_DEVICE_LOCK();
    holdAll(state, false);
    state = State();
    noteAll();
    DWORD (&rs)[256] = state.render;
    auto f = [](float v) { DWORD d; std::memcpy(&d, &v, 4); return d; };
    rs[D3DRS_ZENABLE] = parameters_.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
    rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
    rs[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    rs[D3DRS_ZWRITEENABLE] = TRUE;
    rs[D3DRS_LASTPIXEL] = TRUE;
    rs[D3DRS_SRCBLEND] = rs[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
    rs[D3DRS_DESTBLEND] = rs[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
    rs[D3DRS_CULLMODE] = D3DCULL_CCW;
    rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    rs[D3DRS_ALPHAFUNC] = rs[D3DRS_STENCILFUNC] = rs[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_BLENDOP] = rs[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;
    rs[D3DRS_STENCILFAIL] = rs[D3DRS_STENCILZFAIL] = rs[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
    rs[D3DRS_CCW_STENCILFAIL] = rs[D3DRS_CCW_STENCILZFAIL] = rs[D3DRS_CCW_STENCILPASS] = D3DSTENCILOP_KEEP;
    rs[D3DRS_STENCILMASK] = rs[D3DRS_STENCILWRITEMASK] = rs[D3DRS_TEXTUREFACTOR] = rs[D3DRS_BLENDFACTOR] = 0xFFFFFFFF;
    rs[D3DRS_COLORWRITEENABLE] = rs[D3DRS_COLORWRITEENABLE1] = rs[D3DRS_COLORWRITEENABLE2] =
        rs[D3DRS_COLORWRITEENABLE3] = 0xF;
    rs[D3DRS_FOGEND] = f(1.0f);
    rs[D3DRS_FOGDENSITY] = f(1.0f);
    rs[D3DRS_POINTSIZE] = f(1.0f);
    rs[D3DRS_LIGHTING] = TRUE;
    rs[D3DRS_CLIPPING] = TRUE;
    rs[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
    rs[D3DRS_MULTISAMPLEMASK] = 0xFFFFFFFF;
    for (auto& s : state.sampler) {
        s[D3DSAMP_ADDRESSU] = s[D3DSAMP_ADDRESSV] = s[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        s[D3DSAMP_MAGFILTER] = s[D3DSAMP_MINFILTER] = D3DTEXF_POINT;
        s[D3DSAMP_MIPFILTER] = D3DTEXF_NONE;
        s[D3DSAMP_MAXANISOTROPY] = 1;
    }
    for (uint32_t i = 0; i < 8; ++i) {
        DWORD (&s)[33] = state.stage[i];
        s[D3DTSS_COLOROP] = i ? D3DTOP_DISABLE : D3DTOP_MODULATE;
        s[D3DTSS_ALPHAOP] = i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
        s[D3DTSS_COLORARG1] = s[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        s[D3DTSS_COLORARG2] = s[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        s[D3DTSS_TEXCOORDINDEX] = i;
    }
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    if (backBuffer_) SetRenderTarget(0, backBuffer_);
    if (autoDepth_) SetDepthStencilSurface(autoDepth_);
}

HRESULT Device::Reset(D3DPRESENT_PARAMETERS* p)
{
    struct ResetGuard {   // audit G: no context opens while a reset runs (a context started during it would bind the buffers being freed)
        Device* d;
        explicit ResetGuard(Device* device) : d(device) { if (!d->owner_) d->resetting_.store(true, std::memory_order_release); }
        ~ResetGuard() { if (!d->owner_) d->resetting_.store(false, std::memory_order_release); }
    } resetGuard(this);
    joinPending();      // audit G: a reset waits for every recording context first
    D9_DEVICE_LOCK();
    if (!p) return D3DERR_INVALIDCALL;
    flush();
    syncGpu();
#if BF2_DX_CONTEXTS
    for (auto& c : contexts_) if (c) c->releaseForReset();   // audit G: idle contexts let go of the old back buffer and bound objects
#endif
    resetEmitted();
    if (deferred_) {   // nothing recorded may keep the old back buffer alive through the resize
        items_.clear();
        passes_.clear();
        for (size_t i = 0; i < packetCount_; ++i) {
            for (bf2rhi::TextureRef& t : packets_[i].texture) t.reset();
            for (DrawPacket::Stream& s : packets_[i].stream) s.buffer.reset();
            packets_[i].indexBuffer.reset();
        }
        packetCount_ = 0;
        pending_ = nullptr;
        for (Held* h : held_) h->drop();
        held_.clear();
        for (auto& j : free_) { for (Held* h : j->held) h->drop(); j->held.clear(); }
        list_.reset();
    }
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    if (backBuffer_) backBuffer_->Release();
    if (autoDepth_) autoDepth_->Release();
    backBuffer_ = autoDepth_ = nullptr;
    swapTexture_.reset();

    RECT client = {};
    if (window_) GetClientRect(window_, &client);
    if (!p->BackBufferWidth) p->BackBufferWidth = std::max<LONG>(1, client.right);
    if (!p->BackBufferHeight) p->BackBufferHeight = std::max<LONG>(1, client.bottom);
    if (p->BackBufferFormat == D3DFMT_UNKNOWN) p->BackBufferFormat = D3DFMT_X8R8G8B8;
    p->BackBufferCount = std::max<UINT>(1, p->BackBufferCount);
    parameters_ = *p;

    // The back buffer is an image of ours; Present copies it to the window. That keeps GetRenderTargetData and
    // StretchRect from the back buffer working as on D3D9.
    // MSAA (D3D9 profile "setAntialiasing" -> PresentParameters.MultiSampleType): the back buffer and auto depth buffer are
    // multisampled; Present and StretchRect resolve. BF2_DX_MSAA=<2..8> forces a count, =0 disables. [CHOSEN, not recovered]
    {
        uint32_t want = p->MultiSampleType >= D3DMULTISAMPLE_2_SAMPLES ? static_cast<uint32_t>(p->MultiSampleType) : 1u;
        if (const char* v = std::getenv("BF2_DX_MSAA")) want = static_cast<uint32_t>(std::atoi(v));
        creatingSamples_ = want > 1 ? gpuRef_->supportedSamples(bf2rhi::Format::BGRA8, want) : 1u;
        if (want > 1 && creatingSamples_ < 2) log("MSAA %ux requested but the backend offers none: rendering without AA", want);
        else if (creatingSamples_ > 1) log("MSAA: back buffer and auto depth use %u samples (requested %u)", creatingSamples_, want);
    }
    backBuffer_ = standaloneSurface(p->BackBufferWidth, p->BackBufferHeight, p->BackBufferFormat,
                                    D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
    if (!backBuffer_) { creatingSamples_ = 1; return D3DERR_INVALIDCALL; }
    if (p->EnableAutoDepthStencil) {
        autoDepth_ = standaloneSurface(p->BackBufferWidth, p->BackBufferHeight, p->AutoDepthStencilFormat,
                                       D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT);
        if (!autoDepth_) { creatingSamples_ = 1; return D3DERR_INVALIDCALL; }
    }
    creatingSamples_ = 1;
    if (window_) {
        swapTexture_ = gpuRef_->createSwapChain(window_, p->BackBufferWidth, p->BackBufferHeight, !p->Windowed);
        if (!swapTexture_) {
            log("swap chain: %s", gpuRef_->lastError().c_str());
            return D3DERR_INVALIDCALL;
        }
    }
    defaults();
    if (lost_) log("full screen: the window is back");
    lost_ = false;
    lastPresentOk_ = true;
    setFullscreen(!p->Windowed);
    return D3D_OK;
}

bool Device::init(HWND window, D3DPRESENT_PARAMETERS& parameters)
{
    D9_DEVICE_LOCK();
    window_ = window;
    std::vector<uint8_t> zeros(256);
    {   // [CHOSEN, not recovered] BF2_DX_MISSING=w|one|zero: what a vertex shader input reads when the declaration has no such element.
        // zero (default, as before) = 0,0,0,0; w = 0,0,0,1 (what a D3D9 vertex shader reads from an unbound input register);
        // one = 1,1,1,1 (the fixed function colour default). Tests the far black tree trunks (a far LOD without vertex colour or normal).
        // Every missing element reads offset 0 of this buffer with stride 0.
        const char* mode = std::getenv("BF2_DX_MISSING");
        const float one = 1.0f;
        if (mode && !_stricmp(mode, "w")) std::memcpy(zeros.data() + 12, &one, 4);
        else if (mode && !_stricmp(mode, "one")) for (int i = 0; i < 4; ++i) std::memcpy(zeros.data() + i * 4, &one, 4);
    }
    zeros_ = gpuRef_->createBuffer(bf2rhi::BufferKind::Vertex, 256, false, zeros.data());
    bf2rhi::TextureDesc black;
    black.format = bf2rhi::Format::RGBA8;
    black_ = gpuRef_->createTexture(black);
    if (!zeros_ || !black_) return false;
    const uint8_t pixel[4] = { 0, 0, 0, 255 };
    list_.updateTexture(black_, bf2rhi::Region{ 0, 0, 0, 0, 0, 1, 1, 1 }, pixel, 4, 4, 4);
    return SUCCEEDED(Reset(&parameters));
}

// [TEMP] BF2_DX_SHOTAT=<n>[,<n>...] (frames) and BF2_DX_SHOTDIR=<folder>: writes the back buffer of those frames as shot-<n>.bmp, read back from the
// GPU, so a picture can be taken without the desktop (a window capture of the legacy swap chain was black on this PC).
namespace {
std::atomic<unsigned long long> g_lastPresentTick{ 0 };
}

// [TEMP] BF2_DX_PIXEL=x,y,frame: in that frame (counted in Presents) every draw that changes the pixel (x,y) of the first colour target
// logs one line: the draw index, the old and new colour, and the draw's diagnostic line (technique, vertex declaration, textures,
// constants: needs BF2_DX_BLACKWATCH=1 for the line). Immediate mode only (not with DEFER/SPLIT). Slow on purpose: it reads the
// target back after every draw of that one frame. RETIRE-WHEN: the black far trunks and the shade brightness are found.
std::atomic<unsigned long long> g_presentCount{ 0 };

const bool g_pixelProbe = std::getenv("BF2_DX_PIXEL") != nullptr;
void Device::pixelProbe()
{
    struct Config { bool on = false; uint32_t x = 0, y = 0; unsigned long long frame = 0; };
    static const Config cfg = [] {
        Config c;
        if (const char* v = std::getenv("BF2_DX_PIXEL")) {
            unsigned x = 0, y = 0; unsigned long long f = 0;
            if (std::sscanf(v, "%u,%u,%llu", &x, &y, &f) == 3) { c.on = true; c.x = x; c.y = y; c.frame = f; }
        }
        return c;
    }();
    if (!cfg.on || g_presentCount.load() % std::max(1ull, cfg.frame)) return;
    if (deferred_) {
        static bool said = false;
        if (!said) { said = true; log("[pixel] BF2_DX_PIXEL needs immediate mode (no DEFER/SPLIT): off"); }
        return;
    }
    const Target& t = targets_[0];
    if (!t.image || !t.image->texture || t.image->data.empty()) return;
    flush();
    syncGpu();
    std::vector<uint8_t> px;
    if (!gpuRef_->readTexture(t.image->texture, t.level, t.face, px)) return;
    const uint32_t w = t.image->data[0].width, h = t.image->data[0].height;
    if (!w || !h || px.size() < size_t(w) * h * 4) return;
    const uint32_t x = std::min(cfg.x, w - 1), y = std::min(cfg.y, h - 1);
    const uint8_t* q = &px[(size_t(y) * w + x) * 4];
    static uint32_t last = 0xFFFFFFFFu;
    static unsigned shown = 0;
    const uint32_t now = uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16 | uint32_t(q[3]) << 24;
    if (now == last) return;
    const size_t index = diagDraws(0).empty() ? 0 : diagDraws(0).size() - 1;
    std::fprintf(stderr, "[pixel] frame %llu draw #%zu target %ux%u (%u,%u): %02x%02x%02x%02x -> %02x%02x%02x%02x | %s\n", g_presentCount.load(), index, w, h, x, y,
                 last & 255, (last >> 8) & 255, (last >> 16) & 255, last >> 24, q[0], q[1], q[2], q[3],
                 diagDraws(0).empty() ? "(no BF2_DX_BLACKWATCH: no draw line)" : diagDraws(0).back().c_str());
    last = now;
    ++shown;
}

void Device::dumpFrameIfAsked()
{
    diagDrawIndex() = 0;
    g_presentCount.fetch_add(1);
    {   // BF2_DX_WATCHDOG=1: a Present is missing for more than 5 s -> one log line per 5 s (no device access, so it cannot deadlock). Loading a level is silent as long.
        g_lastPresentTick.store(GetTickCount64());
        static const bool started = [] {
            if (!std::getenv("BF2_DX_WATCHDOG")) return false;
            std::thread([] {
                for (;;) {
                    Sleep(5000);
                    const unsigned long long last = g_lastPresentTick.load();
                    const unsigned long long now = GetTickCount64();
                    if (last && now - last > 5000)
                        std::fprintf(stderr, "[watchdog] no Present for %llu s (game thread or draw thread stuck)\n", (now - last) / 1000);
                }
            }).detach();
            return true;
        }();
        (void)started;
    }
    {   // BF2_RUN_LABEL=<text>: renderer and run label in the window title, so runs can be told apart (self tests)
        static const char* const label = std::getenv("BF2_RUN_LABEL");
        static unsigned frames = 0;
        if (label && window_ && (frames++ % 120) == 0) {
            // Never SetWindowText here: it sends WM_SETTEXT to the window's thread and waits, and the game thread waits for this
            // (draw) thread -> deadlock (2026-12-22 freeze). SendNotifyMessage returns at once; the text lives in a static buffer.
            static char title[256];
            std::snprintf(title, sizeof title, "[%s] %s", parent_->d3d12 ? "DX12" : "DX11", label);
            SendNotifyMessageA(window_, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(title));
        }
    }
    static const char* const watch = std::getenv("BF2_DX_BLACKWATCH");
    if (watch && backBuffer_ && backBuffer_->image && backBuffer_->image->texture) {
        // [TEMP] BF2_DX_BLACKWATCH=1: reads every frame back, counts near black pixels in the lower 60 % of the picture and writes
        // the frame as black-<frame>.bmp when the count jumps (black flashing ground squares hunt). Slow on purpose.
        // A one frame flash: blocks (8x8) that are black in frame n-1 but bright in frames n-2 and n. Frame n-1 is written.
        static unsigned long long n = 0;
        static std::vector<uint8_t> prevFull, small2, small1;
        ++n;
        flush();
        syncGpu();
        std::vector<uint8_t> px;
        const uint32_t w = parameters_.BackBufferWidth, h = parameters_.BackBufferHeight;
        if (n > 600 && gpuRef_->readTexture(backBuffer_->image->texture, 0, 0, px) && px.size() >= size_t(w) * h * 4) {
            const uint32_t bw = w / 8, bh = h / 8;
            std::vector<uint8_t> now(size_t(bw) * bh);
            for (uint32_t by = 0; by < bh; ++by)
                for (uint32_t bx = 0; bx < bw; ++bx) {
                    const uint8_t* q = &px[(size_t(by * 8 + 4) * w + bx * 8 + 4) * 4];
                    now[size_t(by) * bw + bx] = uint8_t(std::max(q[0], std::max(q[1], q[2])));
                }
            if (small2.size() == now.size() && small1.size() == now.size()) {
                size_t flash = 0;
                for (uint32_t by = bh * 2 / 5; by < bh; ++by)
                    for (uint32_t bx = 0; bx < bw; ++bx) {
                        const size_t k = size_t(by) * bw + bx;
                        if (small1[k] < 10 && small2[k] > 40 && now[k] > 40) ++flash;
                    }
                static unsigned saved = 0;
                if (flash >= 40 && saved < 40) {
                    ++saved;
                    const char* dir = std::getenv("BF2_DX_SHOTDIR");
                    char name[512];
                    std::snprintf(name, sizeof name, "%s\\\\black-%llu.bmp", dir ? dir : ".", n - 1);
                    if (FILE* f = std::fopen(name, "wb")) {
                        const uint32_t bytes = w * h * 4;
                        uint8_t head[54] = { 'B', 'M' };
                        auto put = [&](int at2, uint32_t v) { std::memcpy(head + at2, &v, 4); };
                        put(2, 54 + bytes); put(10, 54); put(14, 40); put(18, w); put(22, uint32_t(-int32_t(h))); head[26] = 1; head[28] = 32; put(34, bytes);
                        std::fwrite(head, 1, 54, f); std::fwrite(prevFull.data(), 1, bytes, f); std::fclose(f);
                    }
                    log("blackwatch: one frame black flash in frame %llu, %zu blocks of 8x8 (%zu draws, lines follow)", n - 1, flash, diagDraws(1).size());
                    if (flash >= 150) for (const std::string& line : diagDraws(1)) std::fprintf(stderr, "[blackwatch draw %llu] %s\n", n - 1, line.c_str());
                }
            }
            {   // [TEMP] BF2_DX_DRAWFRAME=<n>: every draw line of frame n-1 (needs BF2_DX_BLACKWATCH=1), to find which draws a picture fault comes from
                static const unsigned long long want = [] { const char* t = std::getenv("BF2_DX_DRAWFRAME"); return t ? std::strtoull(t, nullptr, 10) : 0ull; }();
                if (want && n == want)
                    for (size_t i = 0; i < diagDraws(1).size(); ++i) std::fprintf(stderr, "[drawframe %llu #%zu] %s\n", n - 1, i, diagDraws(1)[i].c_str());
            }
            diagDraws(1).swap(diagDraws(0));
            diagDraws(0).clear();
            small2.swap(small1);
            small1 = now;
            prevFull.swap(px);
        }
    }
    static const char* const at = std::getenv("BF2_DX_SHOTAT");
    if (!at || !backBuffer_ || !backBuffer_->image || !backBuffer_->image->texture) return;
    static unsigned long long frame = 0;
    ++frame;
    const char* dir = std::getenv("BF2_DX_SHOTDIR");
    for (const char* p = at; *p;) {
        char* end = nullptr;
        const unsigned long long want = std::strtoull(p, &end, 10);
        if (end == p) break;
        p = *end == ',' ? end + 1 : end;
        if (want != frame) continue;
        flush();
        syncGpu();
        std::vector<uint8_t> pixels;
        if (!gpuRef_->readTexture(backBuffer_->image->texture, 0, 0, pixels)) { log("shot %llu: readback failed", frame); return; }
        const uint32_t w = parameters_.BackBufferWidth, h = parameters_.BackBufferHeight;
        if (pixels.size() < size_t(w) * h * 4) { log("shot %llu: unexpected size %zu", frame, pixels.size()); return; }
        char name[512];
        std::snprintf(name, sizeof name, "%s\\shot-%llu.bmp", dir ? dir : ".", frame);
        if (FILE* f = std::fopen(name, "wb")) {
            const uint32_t bytes = w * h * 4;
            uint8_t head[54] = { 'B', 'M' };
            auto put = [&](int at2, uint32_t v) { std::memcpy(head + at2, &v, 4); };
            put(2, 54 + bytes); put(10, 54); put(14, 40); put(18, w); put(22, uint32_t(-int32_t(h))); head[26] = 1; head[28] = 32; put(34, bytes);
            std::fwrite(head, 1, 54, f);
            std::fwrite(pixels.data(), 1, bytes, f);
            std::fclose(f);
            log("shot %llu written: %s", frame, name);
        }
    }
}

HRESULT Device::Present(const RECT*, const RECT*, HWND, const RGNDATA*)
{
    if (lockStatsOn()) markDrawThread();   // [TEMP] BF2_DX_LOCKSTATS
    joinPending();
    D9_DEVICE_LOCK();
    if (lost_ || gpuRef_->leftFullscreen()) {   // see watchFocus()
        lost_ = true;
        flush();
        syncGpu();
        scratchUsed_[0] = scratchUsed_[1] = 0;
        return D3DERR_DEVICELOST;
    }
    if (swapTexture_) {
        bf2rhi::Region all;
        list_.copyTexture(swapTexture_, all, backBuffer_->image->texture, all);
    }
    dumpFrameIfAsked();
    const UINT interval = parameters_.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : 1;
    const unsigned long long started = perfNow();
    bool presented = true;
    if (async_ && swapTexture_) {
        enqueue(true, interval);   // submit and present run on the submit thread
        presented = lastPresentOk_.load();   // the result of the frame before: device loss is reported one frame late
        scratchUsed_[0] = scratchUsed_[1] = 0;
    } else {
        flush();
        scratchUsed_[0] = scratchUsed_[1] = 0;
        if (!swapTexture_) return D3D_OK;
        presented = gpuRef_->present(interval);
    }
    PerfStats& perf = perfStats();
    const unsigned long long now = perfNow();
    perf.present += now - started;
    if (drawStatsOn()) drawStatsFrame();   // [TEMP] BF2_DX_DRAWSTATS
    static const char* const told = std::getenv("BF2_DX_PERF");             // nothing is written about it otherwise
    if (told && !perf.lastWall && std::atoi(told) > 1) perf.period = static_cast<unsigned>(std::atoi(told));
    if (++perf.frames >= perf.period && !told && !drawStatsOn() && !lockStatsOn()) perf.frames = 0;
    else if (perf.frames >= perf.period) {
        if (drawStatsOn()) drawStatsReport(perf.frames);   // [TEMP] BF2_DX_DRAWSTATS
        if (lockStatsOn()) lockStatsReport(perf.frames);   // [TEMP] BF2_DX_LOCKSTATS
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        const double ms = 1000.0 / static_cast<double>(hz.QuadPart) / perf.frames;
        if (perf.lastWall)
            log("perf: %u frames, %.1f ms/frame (%.1f fps): draw setup %.2f (shader link %.2f, pipeline %.2f), "
                "submit %.2f, present %.2f, effect begin/apply/end %.2f (save %.2f, apply %.2f, restore %.2f, commit %.2f x%llu); %llu draws/frame, %llu effect begins/frame, "
                "%zu pipelines, interval %u; %llu draws/frame inside DrawList lists",
                perf.frames, (now - perf.lastWall) * ms, 1000.0 / ((now - perf.lastWall) * ms), perf.prepare * ms,
                perf.link * ms, perf.pipeline * ms, perf.flush * ms, perf.present * ms, perf.effect * ms, perf.effectSave * ms, perf.effectApply * ms, perf.effectRestore * ms, perf.effectCommit * ms, perf.effectCommits / perf.frames,
                perf.draws / perf.frames, perf.effectBegins / perf.frames, pipelines_.size(), interval, perf.listDraws / perf.frames);
        if (perf.lastWall)
            log("perf: %llu draws/frame kept what the one before had worked out", perf.kept / perf.frames);
        if (perf.written) log("perf: dynamic buffers: %llu KB/frame written, %llu KB/frame sent in %llu pieces; %llu draws checked, %llu read outside the range they name",
                              perf.written / perf.frames / 1024, perf.sent / perf.frames / 1024, perf.pieces / perf.frames, perf.ranges, perf.rangesFalse);
        perf.kept = perf.written = perf.sent = perf.pieces = perf.ranges = perf.rangesFalse = 0;
        if (perf.lastWall)
            log("perf: constant packing %.2f ms/frame in the effect apply (%llu packs, %llu KB per frame, %llu blocks kept unchanged; the rest of apply is parameter evaluation and state setters)",
                perf.effectPack * ms, perf.effectPacks / perf.frames, perf.effectPackBytes / 1024 / perf.frames, perf.effectPackSkips / perf.frames);
        if (perf.lastWall && (perf.effectPlanApplies || perf.effectOldApplies))
            log("perf: pass plan %llu applies/frame (%llu constant blocks written, %llu skipped by the effect version, %llu dynamic states), old walk %llu applies/frame",
                perf.effectPlanApplies / perf.frames, perf.effectPlanPacks / perf.frames, perf.effectPlanFast / perf.frames, perf.effectPlanDynamic / perf.frames, perf.effectOldApplies / perf.frames);
        perf.effectPlanApplies = perf.effectOldApplies = perf.effectPlanPacks = perf.effectPlanFast = perf.effectPlanDynamic = 0;
        perf.effectPack = perf.effectPacks = perf.effectPackBytes = perf.effectPackSkips = 0;
        if (const unsigned long long guests = g_guestLocks.exchange(0)) log("perf: %.1f locks/frame by other threads than the one that draws", static_cast<double>(guests) / perf.frames);
        if (perf.dropPass) log("perf: %llu draws of the last %u frames came after the end of their pass", perf.dropPass, perf.frames);
        perf.dropPass = 0;
        if (perf.lastWall && (perf.dropTarget || perf.dropShader || perf.dropLink || perf.dropPipeline || perf.dropIndices ||
                              perf.effectFailed))
            log("perf: dropped draws per frame: no target/declaration %llu, no shader %llu, link failed %llu, "
                "pipeline failed %llu, no index buffer %llu; effect calls refused %llu",
                perf.dropTarget / perf.frames, perf.dropShader / perf.frames, perf.dropLink / perf.frames,
                perf.dropPipeline / perf.frames, perf.dropIndices / perf.frames, perf.effectFailed / perf.frames);
        if (perf.lastWall && !perf.techniques.empty()) {
            std::string line = "perf: effect begins per frame by technique:";
            for (const auto& t : perf.techniques) {
                char count[32];
                std::snprintf(count, sizeof count, "=%.2f", double(t.second) / perf.frames);
                line += " " + t.first + count;
            }
            log("%s", line.c_str());
        }
        perf.techniques.clear();
        perf.dropTarget = perf.dropShader = perf.dropLink = perf.dropPipeline = perf.dropIndices = perf.effectFailed = 0;
        perf.lastWall = now;
        perf.frames = 0;
        if (async_) {
            log("perf: run-ahead: frames queued at Present avg %.2f max %u (limit %u frames)",
                queuedSamples_ ? double(queuedSum_) / double(queuedSamples_) : 0.0, queuedMax_, frameAhead_);
            log("perf: draw thread waited %.2f ms/frame for the submit thread", stallTicks_ * ms);
            log("perf: syncGpu (read-backs, Reset): %.2f ms/frame waiting, %llu calls in this period", syncTicks_.load() * ms, syncCount_.load());
            syncTicks_ = 0;
            syncCount_ = 0;
            stallTicks_ = 0;
            queuedSum_ = queuedSamples_ = 0;
            queuedMax_ = 0;
        }
        if (async_) log("perf: submit thread busy %.2f ms/frame (chunk %u draws, %u parallel recorders; the draw thread's own submit above is then only the hand-off)",
                        consumerTicks_.exchange(0) * ms, chunkDraws_, gpuRef_->parallelWorkers());
        {   // what the process holds, and what of it lies here
            PROCESS_MEMORY_COUNTERS_EX m = {};
            m.cb = sizeof m;
            GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
            size_t lists = list_.data().room() + early_.data().room(), pages = 0;
            { std::lock_guard<std::mutex> lock(queueMutex_); for (const auto& j : free_) lists += j->list.data().room() + j->early.data().room(); }
            { const std::unique_lock<std::mutex> gpu = lockGpu(); pages = gpuRef_->uploadMemory(); }
            log("perf: memory: %zu MB asked for, %zu present, %zu at most; copies of textures %lld, of buffers %lld, command lists %zu, upload pages %zu",
                m.PrivateUsage >> 20, m.WorkingSetSize >> 20, m.PeakWorkingSetSize >> 20, g_heldBytes.textures.load() >> 20, g_heldBytes.buffers.load() >> 20,
                lists >> 20, pages >> 20);
        }
        if (split_) log("perf: translate thread busy %.2f ms/frame (stage 1 of BF2_DX_SPLIT)", translateTicks_.exchange(0) * ms);
        perf.listDraws = perf.listEffectBegins = 0;
        perf.effectCommit = perf.effectCommits = perf.effectSave = perf.effectApply = perf.effectRestore = perf.effect = perf.effectBegins = perf.draws = perf.prepare = perf.link = perf.pipeline = perf.flush = perf.present = 0;
    }
    if (!presented && gpuRef_->leftFullscreen()) lost_ = true;   // Reset has to wait until the window is back in front
    return presented ? D3D_OK : D3DERR_DEVICELOST;
}

HRESULT Device::GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out)
{
    D9_DEVICE_LOCK();
    if (!out || !backBuffer_) return D3DERR_INVALIDCALL;
    backBuffer_->AddRef();
    *out = backBuffer_;
    return D3D_OK;
}

HRESULT Device::GetSwapChain(UINT index, IDirect3DSwapChain9** out)
{
    D9_DEVICE_LOCK();
    if (index || !out) return D3DERR_INVALIDCALL;
    if (!swapChain_) {
        swapChain_ = new SwapChain;
        swapChain_->device = this;
    }
    swapChain_->AddRef();
    *out = swapChain_;
    return D3D_OK;
}

HRESULT Device::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain9**)
{
    D9_DEVICE_LOCK();
    stub("IDirect3DDevice9::CreateAdditionalSwapChain");
    return D3DERR_NOTAVAILABLE;
}

HRESULT Device::GetDirect3D(IDirect3D9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    parent_->AddRef();
    *out = parent_;
    return D3D_OK;
}

HRESULT Device::GetDisplayMode(UINT, D3DDISPLAYMODE* out) { return parent_->GetAdapterDisplayMode(0, out); }

HRESULT Device::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = { 0, D3DDEVTYPE_HAL, window_, D3DCREATE_HARDWARE_VERTEXPROCESSING };
    return D3D_OK;
}

BOOL Device::ShowCursor(BOOL) { return FALSE; }

HRESULT Device::GetRasterStatus(UINT, D3DRASTER_STATUS* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = { FALSE, 0 };
    return D3D_OK;
}

// [CHOSEN, not recovered] Gamma ramps are kept but not applied yet (D3D9 applied them in full screen only).
void Device::SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP* ramp) { if (ramp) gamma_ = *ramp; }
void Device::GetGammaRamp(UINT, D3DGAMMARAMP* out) { if (out) *out = gamma_; }

// ------------------------------------------------------------------------------------------------ simple state

HRESULT Device::SetTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* m)
{
    D9_DEVICE_LOCK();
    if (!m) return D3DERR_INVALIDCALL;
    touch(state.transforms);
    state.transforms[type] = *m;
    return D3D_OK;
}

HRESULT Device::GetTransform(D3DTRANSFORMSTATETYPE type, D3DMATRIX* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    const auto found = state.transforms.find(type);
    if (found != state.transforms.end()) *out = found->second;
    else {
        std::memset(out, 0, sizeof *out);
        out->_11 = out->_22 = out->_33 = out->_44 = 1.0f;
    }
    return D3D_OK;
}

HRESULT Device::SetViewport(const D3DVIEWPORT9* v)
{
    D9_DEVICE_LOCK();
    if (!v) return D3DERR_INVALIDCALL;
    touch(state.viewport);
    changed_ |= ChangedView;
    state.viewport = *v;
    return D3D_OK;
}

HRESULT Device::GetViewport(D3DVIEWPORT9* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.viewport;
    return D3D_OK;
}

HRESULT Device::SetScissorRect(const RECT* r)
{
    D9_DEVICE_LOCK();
    if (!r) return D3DERR_INVALIDCALL;
    touch(state.scissor);
    changed_ |= ChangedView;
    state.scissor = *r;
    return D3D_OK;
}

HRESULT Device::GetScissorRect(RECT* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.scissor;
    return D3D_OK;
}

HRESULT Device::SetClipPlane(DWORD i, const float* plane)
{
    D9_DEVICE_LOCK();
    if (i >= 6 || !plane) return D3DERR_INVALIDCALL;
    touch(state.clipPlane[i]);
    std::memcpy(state.clipPlane[i], plane, sizeof state.clipPlane[i]);
    return D3D_OK;
}

HRESULT Device::GetClipPlane(DWORD i, float* out)
{
    D9_DEVICE_LOCK();
    if (i >= 6 || !out) return D3DERR_INVALIDCALL;
    std::memcpy(out, state.clipPlane[i], sizeof state.clipPlane[i]);
    return D3D_OK;
}

HRESULT Device::SetRenderState(D3DRENDERSTATETYPE id, DWORD value)
{
    D9_DEVICE_LOCK();
    if (static_cast<unsigned>(id) >= 256) return D3DERR_INVALIDCALL;
    touch(state.render[id]);
    if (state.render[id] == value) return D3D_OK;
    changed_ |= ChangedStates;
    state.render[id] = value;
    return D3D_OK;
}

HRESULT Device::GetRenderState(D3DRENDERSTATETYPE id, DWORD* out)
{
    D9_DEVICE_LOCK();
    if (static_cast<unsigned>(id) >= 256 || !out) return D3DERR_INVALIDCALL;
    *out = state.render[id];
    return D3D_OK;
}

namespace {

// D3D9 sampler numbers: 0..15 for pixel shaders, D3DVERTEXTEXTURESAMPLER0.. for vertex shaders.
int stageIndex(DWORD stage)
{
    if (stage < 16) return static_cast<int>(stage);
    if (stage >= D3DVERTEXTEXTURESAMPLER0 && stage <= D3DVERTEXTEXTURESAMPLER3)
        return static_cast<int>(kVertexStage0 + stage - D3DVERTEXTEXTURESAMPLER0);
    return -1;
}

} // namespace

HRESULT Device::SetTexture(DWORD stage, IDirect3DBaseTexture9* texture)
{
    D9_DEVICE_LOCK();
    const int i = stageIndex(stage);
    if (i < 0) return D3DERR_INVALIDCALL;
    touch(state.textures[i]);
    touch(state.sampler[i][0]);
    if (state.textures[i] == texture) return D3D_OK;    // held by the state, so the address still stands for the same one
    bindHeld(state.textures[i], texture);
    changedTextures_ |= 1u << i;
    const BaseTexture* t = fromInterface(texture);
    const DWORD depth = t && t->image && comparesDepth(t->image->d3dFormat) ? 1 : 0;
    if (state.sampler[i][0] != depth) {
        state.sampler[i][0] = depth;
        changed_ |= ChangedShaders;                     // another version of the pixel shader reads it (linkPixel)
    }
    return D3D_OK;
}

HRESULT Device::GetTexture(DWORD stage, IDirect3DBaseTexture9** out)
{
    D9_DEVICE_LOCK();
    const int i = stageIndex(stage);
    if (i < 0 || !out) return D3DERR_INVALIDCALL;
    *out = state.textures[i];
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

HRESULT Device::SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE id, DWORD value)
{
    D9_DEVICE_LOCK();
    if (stage >= 8 || static_cast<unsigned>(id) >= 33) return D3DERR_INVALIDCALL;
    touch(state.stage[stage][id]);
    state.stage[stage][id] = value;
    return D3D_OK;
}

HRESULT Device::GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE id, DWORD* out)
{
    D9_DEVICE_LOCK();
    if (stage >= 8 || static_cast<unsigned>(id) >= 33 || !out) return D3DERR_INVALIDCALL;
    *out = state.stage[stage][id];
    return D3D_OK;
}

HRESULT Device::SetSamplerState(DWORD stage, D3DSAMPLERSTATETYPE id, DWORD value)
{
    D9_DEVICE_LOCK();
    if (stage == D3DDMAPSAMPLER) return D3D_OK; // displacement mapping: no such stage in D3D11
    const int i = stageIndex(stage);
    if (i < 0 || static_cast<unsigned>(id) >= 14 || !static_cast<unsigned>(id)) return D3DERR_INVALIDCALL;
    touch(state.sampler[i][id]);
    if (state.sampler[i][id] == value) return D3D_OK;
    changedTextures_ |= 1u << i;
    state.sampler[i][id] = value;
    return D3D_OK;
}

HRESULT Device::GetSamplerState(DWORD stage, D3DSAMPLERSTATETYPE id, DWORD* out)
{
    D9_DEVICE_LOCK();
    if (stage == D3DDMAPSAMPLER && out) {
        *out = 0;
        return D3D_OK;
    }
    const int i = stageIndex(stage);
    if (i < 0 || static_cast<unsigned>(id) >= 14 || !out) return D3DERR_INVALIDCALL;
    *out = state.sampler[i][id];
    return D3D_OK;
}

HRESULT Device::SetStreamSource(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride)
{
    D9_DEVICE_LOCK();
    // The caps promise the 16 streams of a Direct3D 9 card, and at its end the game empties them all.
    if (stream >= kStreams) return buffer ? D3DERR_INVALIDCALL : D3D_OK;
    touch(state.streams[stream]);
    touch(state.streamOffset[stream]);
    touch(state.streamStride[stream]);
    if (state.streams[stream] == static_cast<VertexBuffer*>(buffer) && state.streamOffset[stream] == offset && state.streamStride[stream] == stride) return D3D_OK;
    changedStreams_ |= 1u << stream;
    if (buffer && static_cast<VertexBuffer*>(buffer)->data.dynamic()) dynamicStreams_ |= 1u << stream;
    else dynamicStreams_ &= ~(1u << stream);
    if (state.streamStride[stream] != stride) changed_ |= ChangedInput;
    bindHeld(state.streams[stream], static_cast<VertexBuffer*>(buffer));
    state.streamOffset[stream] = offset;
    state.streamStride[stream] = stride;
    return D3D_OK;
}

HRESULT Device::GetStreamSource(UINT stream, IDirect3DVertexBuffer9** out, UINT* offset, UINT* stride)
{
    D9_DEVICE_LOCK();
    if (stream >= kStreams || !out) return D3DERR_INVALIDCALL;
    *out = state.streams[stream];
    if (*out) (*out)->AddRef();
    if (offset) *offset = state.streamOffset[stream];
    if (stride) *stride = state.streamStride[stream];
    return D3D_OK;
}

// Instancing: stream 0 carries D3DSTREAMSOURCE_INDEXEDDATA with the count, the others D3DSTREAMSOURCE_INSTANCEDATA with the
// step. As Direct3D 9, only indexed draws use it.
HRESULT Device::SetStreamSourceFreq(UINT stream, UINT setting)
{
    D9_DEVICE_LOCK();
    if (stream >= 16 || !setting || (!stream && (setting & D3DSTREAMSOURCE_INSTANCEDATA))) return D3DERR_INVALIDCALL;
    if (stream >= kStreams) return setting == 1 ? D3D_OK : D3DERR_INVALIDCALL;
    touch(state.streamFrequency[stream]);
    changed_ |= ChangedInput;
    state.streamFrequency[stream] = setting == 1 ? 0 : setting;
    return D3D_OK;
}

uint32_t Device::instanceCount() const
{
    const UINT f = state.streamFrequency[0];
    return (f & D3DSTREAMSOURCE_INDEXEDDATA) ? std::max(1u, f & 0x3FFFFFFFu) : 1u;
}

HRESULT Device::GetStreamSourceFreq(UINT stream, UINT* setting)
{
    D9_DEVICE_LOCK();
    if (stream >= 16 || !setting) return D3DERR_INVALIDCALL; // the D3D9 limit; we bind fewer
    *setting = stream < kStreams && state.streamFrequency[stream] ? state.streamFrequency[stream] : 1;
    return D3D_OK;
}

HRESULT Device::SetIndices(IDirect3DIndexBuffer9* indices)
{
    D9_DEVICE_LOCK();
    touch(state.indices);
    bindHeld(state.indices, static_cast<IndexBuffer*>(indices));
    return D3D_OK;
}

HRESULT Device::GetIndices(IDirect3DIndexBuffer9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.indices;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

#define BF2_D9_CONSTANTS(Name, member, count, type, per)                                              \
    HRESULT Device::Set##Name(UINT start, const type* data, UINT n)                                   \
    {                                                                                                 \
        if (!data || start + n > count) return D3DERR_INVALIDCALL;                                    \
        for (UINT r = start * per; r < (start + n) * per; ++r) touch(reinterpret_cast<type*>(state.member)[r]); \
        std::memcpy(reinterpret_cast<type*>(state.member) + start * per, data, n * per * sizeof(type)); \
        return D3D_OK;                                                                                \
    }                                                                                                 \
    HRESULT Device::Get##Name(UINT start, type* out, UINT n)                                          \
    {                                                                                                 \
        if (!out || start + n > count) return D3DERR_INVALIDCALL;                                     \
        std::memcpy(out, reinterpret_cast<const type*>(state.member) + start * per, n * per * sizeof(type)); \
        return D3D_OK;                                                                                \
    }

BF2_D9_CONSTANTS(VertexShaderConstantF, vertexF, 256, float, 4)
BF2_D9_CONSTANTS(VertexShaderConstantI, vertexI, 16, int, 4)
BF2_D9_CONSTANTS(VertexShaderConstantB, vertexB, 16, BOOL, 1)
BF2_D9_CONSTANTS(PixelShaderConstantF, pixelF, 224, float, 4)
BF2_D9_CONSTANTS(PixelShaderConstantI, pixelI, 16, int, 4)
BF2_D9_CONSTANTS(PixelShaderConstantB, pixelB, 16, BOOL, 1)

// ------------------------------------------------------------------------------------------------ state blocks

StateBlock::StateBlock(Device* device) : device_(device) {}
StateBlock::~StateBlock() { holdAll(state_, false); }

void StateBlock::take(State& to, const State& from) const
{
    if (mask_.empty()) {
        to = from;
        return;
    }
    const uint8_t* source = reinterpret_cast<const uint8_t*>(&from);
    uint8_t* target = reinterpret_cast<uint8_t*>(&to);
    const auto offset = [&](const void* field) { return static_cast<size_t>(static_cast<const uint8_t*>(field) - source); };
    const size_t maps = offset(&from.transforms);
    for (size_t i = 0; i < maps; ++i)
        if (mask_[i]) target[i] = source[i];
    if (mask_[maps]) to.transforms = from.transforms;
    if (mask_[offset(&from.lights)]) to.lights = from.lights;
    if (mask_[offset(&from.lightEnabled)]) to.lightEnabled = from.lightEnabled;
}

void StateBlock::record(State values, std::vector<uint8_t> mask)
{
    holdAll(values, true);
    holdAll(state_, false);
    state_ = values;
    mask_ = std::move(mask);
}

HRESULT StateBlock::Capture()
{
    State next = state_;
    take(next, device_->state);
    holdAll(next, true);
    holdAll(state_, false);
    state_ = next;
    return D3D_OK;
}

HRESULT StateBlock::Apply()
{
    State next = device_->state;
    take(next, state_);
    holdAll(next, true);
    holdAll(device_->state, false);
    device_->state = next;
    device_->noteAll();
    return D3D_OK;
}

HRESULT Device::BeginStateBlock()
{
    D9_DEVICE_LOCK();
    if (!recording_.empty()) return D3DERR_INVALIDCALL;
    beforeRecording_.reset(new State(state));
    holdAll(*beforeRecording_, true);
    recording_.assign(sizeof(State), 0);
    return D3D_OK;
}

HRESULT Device::EndStateBlock(IDirect3DStateBlock9** out)
{
    D9_DEVICE_LOCK();
    if (recording_.empty() || !out) return D3DERR_INVALIDCALL;
    StateBlock* block = new StateBlock(this);
    block->record(state, std::move(recording_));
    recording_.clear();
    // recording does not change the device
    holdAll(state, false);
    state = *beforeRecording_; // takes over the holds
    noteAll();
    beforeRecording_.reset();
    *out = block;
    return D3D_OK;
}

HRESULT Device::CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** out)
{
    D9_DEVICE_LOCK();
    if (!out || type != D3DSBT_ALL) return D3DERR_INVALIDCALL;
    StateBlock* block = new StateBlock(this);
    block->Capture();
    *out = block;
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ queries

HRESULT Query::GetDevice(IDirect3DDevice9** out)
{
    device->AddRef();
    *out = device;
    return D3D_OK;
}

DWORD Query::GetDataSize()
{
    switch (type) {
    case D3DQUERYTYPE_EVENT: return sizeof(BOOL);
    case D3DQUERYTYPE_OCCLUSION: return sizeof(DWORD);
    case D3DQUERYTYPE_TIMESTAMP:
    case D3DQUERYTYPE_TIMESTAMPFREQ: return sizeof(UINT64);
    case D3DQUERYTYPE_TIMESTAMPDISJOINT: return sizeof(BOOL);
    default: return 0;
    }
}

HRESULT Query::Issue(DWORD flags)
{
    if (!query) return D3D_OK; // TIMESTAMPFREQ
    if (flags & D3DISSUE_BEGIN) { device->active().commands().beginQuery(query); device->active().noteQuery(true); }
    if (flags & D3DISSUE_END) { device->active().commands().endQuery(query); device->active().noteQuery(false); }
    flushed = false;
    issued = true;
    endedIn = device->sentLists();
    asked = 0;
    if (type == D3DQUERYTYPE_EVENT && (flags & D3DISSUE_END)) device->active().sendEvent();
    return D3D_OK;
}

HRESULT Query::GetData(void* out, DWORD size, DWORD flags)
{
    // [CHOSEN, not recovered] As on Direct3D 9, one that was never issued is answered: nothing. After a reset the renderer still asks the fence of the last
    // frame, and its queries are new ones by then: the first frame waited for the whole second that queryWaitDone allows.
    if (!issued && query) {
        if (out && size) std::memset(out, 0, std::min<DWORD>(size, GetDataSize()));
        return S_OK;
    }
    // [CHOSEN, not recovered] As on Direct3D 9, only D3DGETDATA_FLUSH sends what has been drawn so far ahead of its time. SkyDome asks without it whether the
    // sun is hidden, right after the draw that tells: the scene was cut in two there, every frame. It gets the answer in the next frame. Whoever does
    // nothing but ask is not left waiting for good.
    const bool flush = (flags & D3DGETDATA_FLUSH) != 0 || ++asked >= 1000;
    if (!flushed && device->sentLists() == endedIn) {
        if (!flush) return S_FALSE;
        device->flush(); // the query must have reached the GPU before it can be answered
    }
    flushed = true;
    if (!device->listReplayed(endedIn)) {
        for (int i = 0; i < 16; ++i) _mm_pause();
        return S_FALSE;
    }
    // [CHOSEN, not recovered] An Event query is answered from the backend's atomic numbers, with no device lock and no try_lock: the submit thread holds the other
    // way for as long as it translates a list, and the end of a frame that was long done had to wait for it. While it is not done the thread spins with a pause,
    // then waits on an OS event. BF2_DX_SLOWQUERY=1 asks as before.
    if (type == D3DQUERYTYPE_EVENT && query && fastQueryOn()) {
        const int answer = device->gpu().queryPoll(query);
        if (answer == 1) { polls = 0; return S_OK; }
        if (answer == 0) {
            if (++polls < 4000) { for (int i = 0; i < 32; ++i) _mm_pause(); return S_FALSE; }        // some two milliseconds
            device->gpu().queryWait(query, 1);
            return S_FALSE;
        }
    }
    polls = 0;
    if (type == D3DQUERYTYPE_TIMESTAMPFREQ) {
        // The backends tell it with the disjoint flag of a finished frame, which is asked for first: 1 GHz on NVIDIA cards, 100 MHz on those of AMD.
        const UINT64 known = device->timestampRate.load(std::memory_order_relaxed), frequency = known ? known : 1000000000ULL;
        if (out) std::memcpy(out, &frequency, std::min<DWORD>(size, sizeof frequency));
        return S_OK;
    }
    uint64_t data[2] = {};
    if (device->deferredDraws() || !device->gpu().queryAnswer(query, data, sizeof data)) {      // deferred: nothing tells when the list has been replayed
        // The submit thread may be replaying a list; the draw thread does not wait for it (it can be a whole chunk): the answer is
        // "not ready" and the engine asks again. Without the submit thread the lock is never taken by anyone else.
        std::unique_lock<std::mutex> gpu(device->gpuMutex(), std::try_to_lock);
        if (!gpu.owns_lock()) return S_FALSE;
        if (!device->gpu().queryData(query, data, sizeof data, flush)) return S_FALSE;
    }
    asked = 0;
    if (out && size) {
        if (type == D3DQUERYTYPE_TIMESTAMPDISJOINT) {
            const BOOL disjoint = static_cast<BOOL>(data[1] & 0xFFFFFFFF);
            device->timestampRate.store(data[0], std::memory_order_relaxed);
            std::memcpy(out, &disjoint, std::min<DWORD>(size, sizeof disjoint));
        } else {
            std::memcpy(out, data, std::min<DWORD>(size, GetDataSize()));
        }
    }
    return S_OK;
}

HRESULT Device::CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** out)
{
    D9_DEVICE_LOCK();
    bf2rhi::QueryKind kind;
    switch (type) {
    case D3DQUERYTYPE_EVENT: kind = bf2rhi::QueryKind::Event; break;
    case D3DQUERYTYPE_OCCLUSION: kind = bf2rhi::QueryKind::Occlusion; break;
    case D3DQUERYTYPE_TIMESTAMP: kind = bf2rhi::QueryKind::Timestamp; break;
    case D3DQUERYTYPE_TIMESTAMPDISJOINT: kind = bf2rhi::QueryKind::TimestampDisjoint; break;
    case D3DQUERYTYPE_TIMESTAMPFREQ: kind = bf2rhi::QueryKind::Event; break;
    default: return D3DERR_NOTAVAILABLE;
    }
    if (!out) return D3D_OK; // the caller only asks whether the type is supported
    Query* q = new Query;
    q->type = type;
    q->device = home();
    if (type != D3DQUERYTYPE_TIMESTAMPFREQ) q->query = gpuRef_->createQuery(kind);
    *out = q;
    return D3D_OK;
}

} // namespace bf2d9

// ------------------------------------------------------------------------------------------------ drawing contexts, engine side (Switch.h)
// [CHOSEN, not recovered] M12c: the engine plays a recorded list (shadow maps first) on a worker thread. The worker records into its own Device
// (a context), the owner joins the finished recording in slot order before anything the owner queues later. See h1-h2-proposal.md.
#if BF2_DX_CONTEXTS
namespace bf2d9 {
static thread_local void* t_effectManager = nullptr;
void* threadEffectManager(void* installed) { return (t_effectManager && installed) ? t_effectManager : installed; }
} // namespace bf2d9
#endif

namespace bf2gfx11 {

IDirect3DDevice9* contextDevice(IDirect3DDevice9* owner) { return bf2d9::threadDevice(owner); }
void setDrawLabel(const char* label) { bf2d9::drawLabelSet(label); }
#if BF2_DX_CONTEXTS

void* contextOpen(IDirect3DDevice9* ownerDevice, unsigned slot, bool sealOwner, bool ordered)
{
    using bf2d9::Device;
    static std::atomic<unsigned> refused{ 0 };
    if (!ownerDevice || !active()) return nullptr;
    Device* const o = static_cast<Device*>(ownerDevice);
    if (o->ownerDevice()) return nullptr;
    if (o->resetting()) return nullptr;   // audit G: a Reset is running
    if (!o->ownerIdle() && !(sealOwner && o->sealForContext())) {   // the owner has recorded draws: a context would run them out of order (sealOwner: they go to the submit thread first)
        if (refused.fetch_add(1) < 4) bf2d9::log("[ctx] no recording context: the owner has recorded commands already (the list plays on the draw thread)");
        return nullptr;
    }
    Device* const c = o->context(slot);
    if (!c) return nullptr;
    c->beginChildFrame(ordered);
    return c;
}

void contextBind(void* handle, void* effectStateManager)
{
    bf2d9::Device::bindContext(static_cast<bf2d9::Device*>(handle));
    bf2d9::t_effectManager = effectStateManager;
}

unsigned contextClose(void* handle)
{
    bf2d9::Device* const c = static_cast<bf2d9::Device*>(handle);
    const unsigned draws = c->recordedPackets();     // before endChildFrame hands the packets over
    c->endChildFrame();                 // while still bound: the recording is taken under the context's own lock
    bf2d9::Device::bindContext(nullptr);
    bf2d9::t_effectManager = nullptr;
    return draws;
}

IDirect3DDevice9* contextDeviceOf(void* handle) { return static_cast<bf2d9::Device*>(handle); }

void contextJoin(IDirect3DDevice9* ownerDevice)
{
    if (ownerDevice && active()) static_cast<bf2d9::Device*>(ownerDevice)->joinPending();
}
#endif

} // namespace bf2gfx11
