// Renderer scene begin/end, presentation and per-frame statistics.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/HfeAbi.h"
#include "../Core/StringUtil.h"         // formatString (sub_10074AB0)
#include "../../RendDX9Abi/ModuleCommon.h"
#include "../../RendDX9Abi/BfMemory.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../../RendDX9Abi/PluginEntry.h"    // dice::hfe::fileManager (dword_10244AC4)
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "RendDX9Base.h"
#include "FilmTap.h"
#include "../RendMisc/IRenderer.h"
#include "../GeomMisc/Debug.h"
#if defined(BF2_LINUX_CLIENT)
#include "../Platform/Linux/FrameCapture.h"
#endif
#include "../Core/EventManager.h"
#include "../Game/IEventListener.h"      // EventCategory
#include "../RendMisc/OverlayFrame.h"   // [CHOSEN, not recovered]
#include "../RendMisc/ShownThing.h"     // [CHOSEN, not recovered]
#include "Ra/ShaderPreparation.h"       // [CHOSEN, not recovered]
#include "PageFade.h"                   // [CHOSEN, not recovered]
#include "SoftBackground.h"             // [CHOSEN, not recovered]
#include "MenuFilm.h"                   // [CHOSEN, not recovered]
#include "../Core/LoadStat.h"           // loadStat - rendererPresent's level-load present policy
#if defined(_WIN32)
#include <dxerr9.h>
#pragma comment(lib, "dxerr9.lib")
#endif

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

namespace dice {
namespace hfe {
namespace geom {
extern IBase* g_DebugTextWriterManager;                 // dword_10247C58, ModuleGeomMisc.cpp
void debugTextWriterManagerDraw(IBase* manager);       // DebugTextWriter.cpp
bool hudImageFeed(const Feed& look);                    // HudImage.cpp, [CHOSEN, not recovered]
}
namespace dx9rend {

extern void* g_rendererBase;    // dword_1023B970 - RendDX9Init.cpp
extern void* g_stateManager;    // dword_1023B984 - StateManager.cpp
void flushRenderTargetsSeam();  // StateManager.cpp - sub_10026240, run before a Clear

namespace {

inline RendDX9Base* base() { return static_cast<RendDX9Base*>(g_rendererBase); }
inline IDirect3DDevice9* device()
{
    return base()->device;                                       // +0x0C
}

// The base's byte at the given retail offset inside its +0x108 statistics run.
inline unsigned char* statsByte(RendDX9Base* b, unsigned int retailOffset)
{
    return b->renderStats + (retailOffset - 0x108u);
}


// Accumulates a 41-word frame-stat row into its peak/total row.
// PE 0x1000D1C0.
void statsAccumulate(unsigned int* dst, const unsigned int* src)
{
    for (int i = 0; i < 41; ++i)
        dst[i] += src[i];
}

const char* presentErrorDescription(HRESULT result)
{
#if defined(_WIN32)
    return ::DXGetErrorDescription9A(result);
#else
    // [CHOSEN, not recovered] DXErr9 is a Windows SDK library; native diagnostics retain HRESULT.
    static char description[32];
    std::snprintf(description, sizeof(description), "HRESULT 0x%08X",
                  static_cast<unsigned int>(result));
    return description;
#endif
}

const char kDrawFile[] =
    "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\RendDX9\\RendDX9Draw.cpp";

// sub_1000D390 - roll the stats a frame forward: bump the frame counter, fold the current row into
// the totals, publish it as last-frame, and clear the working rows.
void statsBeginFrame()
{
    unsigned char* stats = base()->renderStats;                  // +0x108
    ++*reinterpret_cast<unsigned int*>(stats + 24);
    unsigned int* current = reinterpret_cast<unsigned int*>(stats + 95 * 4);
    statsAccumulate(reinterpret_cast<unsigned int*>(stats + 13 * 4), current);
    ::memcpy(stats + 54 * 4, current, 0xA4);
    ::memset(current, 0, 0xA4);
    ::memset(stats + 136 * 4, 0, 0x64);
    ::memset(stats + 4, 0, 16);
}

} // anonymous namespace

// Published for LightmapGeneration.cpp, whose trace rolls the statistics once per batch on the
// block IRenderer::getRenderStats answers.
void rendererStatsBeginFrame()
{
    statsBeginFrame();
}

// PE 0x1000D900 (RenderStats constructor, past its vptr store at +0x00, which the native raw block does
// not model) and PE 0x1000D300 (reset). Clears the category word (+0x14), turns the counters on
// (+0x284) and zeroes the counter ranges: +0x18..+0x30 (7 words), three 41-word rows at +0x34, +0xD8
// and +0x17C, 25 words at +0x220 and the four words at +0x04..+0x10. `stats` is the base's +0x108 run.
void rendererStatsConstruct(unsigned char* stats)
{
    *reinterpret_cast<unsigned int*>(stats + 0x14) = 0;
    stats[0x284] = 1;
    ::memset(stats + 0x18, 0, 7 * 4);
    ::memset(stats + 0x34, 0, 41 * 4);
    ::memset(stats + 0xD8, 0, 41 * 4);
    ::memset(stats + 0x17C, 0, 41 * 4);
    ::memset(stats + 0x220, 0, 25 * 4);
    ::memset(stats + 0x04, 0, 4 * 4);
}

// Binds a render target through the StateManager (+0x60) and answers true. PE 0x10005770.
bool rendererSetRenderTarget(unsigned int index, IDirect3DSurface9* surface)
{
    stateManagerSetRenderTarget(index, surface);
    return true;
}

// Sets the statistics category word (+0x14) that the draw counters index. [INFERRED] name.
// Unreachable in 1.50: no code or data references. PE 0x1000D5E0 (RenderStats member, stats = base
// +0x108).
void rendererStatsSetCategory(unsigned char* stats, unsigned int category)
{
    *reinterpret_cast<unsigned int*>(stats + 0x14) = category;
}

// RenderStats counter members that are unreachable in 1.50 (no code or data references). Each one counts
// only while the statistics byte (+0x284) is set; `stats` is the base's +0x108 run. [INFERRED] names.
// PE 0x1000D450: ++(+0x188), and ++(+0x18C) as well when the argument is zero.
void renderStatsCountA(unsigned char* stats, int flag)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x188);
        if (!flag)
            ++*reinterpret_cast<int*>(stats + 0x18C);
    }
}
// PE 0x1000D480: ++(+0x190), and ++(+0x194) as well when the argument is zero.
void renderStatsCountB(unsigned char* stats, int flag)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x190);
        if (!flag)
            ++*reinterpret_cast<int*>(stats + 0x194);
    }
}
// PE 0x1000D550: ++(+0x1AC), (+0x1B0) += amount.
void renderStatsCountC(unsigned char* stats, int amount)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x1AC);
        *reinterpret_cast<int*>(stats + 0x1B0) += amount;
    }
}
// PE 0x1000D590: ++(+0x1B8), (+0x1BC) += amount.
void renderStatsCountD(unsigned char* stats, int amount)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x1B8);
        *reinterpret_cast<int*>(stats + 0x1BC) += amount;
    }
}
// PE 0x1000D5F0: reads the counter word at +4 + 4 * index.
unsigned int renderStatsWord(const unsigned char* stats, unsigned int index)
{
    return *reinterpret_cast<const unsigned int*>(stats + 4 + 4 * index);
}
// PE 0x1000D6E0: ++(+0x1E8), and ++(+0x1EC) as well when the argument is zero.
void renderStatsCountE(unsigned char* stats, int flag)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x1E8);
        if (!flag)
            ++*reinterpret_cast<int*>(stats + 0x1EC);
    }
}
// PE 0x1000D710: ++(+0x1F0), and ++(+0x1F4) as well when the argument is zero.
void renderStatsCountF(unsigned char* stats, int flag)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x1F0);
        if (!flag)
            ++*reinterpret_cast<int*>(stats + 0x1F4);
    }
}
// PE 0x1000D7E0: ++(+0x20C), (+0x210) += amount.
void renderStatsCountG(unsigned char* stats, int amount)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x20C);
        *reinterpret_cast<int*>(stats + 0x210) += amount;
    }
}
// PE 0x1000D820: ++(+0x218), (+0x21C) += amount.
void renderStatsCountH(unsigned char* stats, int amount)
{
    if (stats[0x284])
    {
        ++*reinterpret_cast<int*>(stats + 0x218);
        *reinterpret_cast<int*>(stats + 0x21C) += amount;
    }
}

// The Renderer wrapper over it: `add ecx, 0x108` then a tail jump. [INFERRED] name.
// Unreachable in 1.50: no code or data references. PE 0x10005910.
void rendererSetStatsCategory(unsigned int category)
{
    rendererStatsSetCategory(base()->renderStats, category);
}

// sub_1000D360 - swap the counters-enabled byte, returning the old value. renderFrame brackets the
// AI overlay event with it so those draws stay out of the frame's counters.
unsigned char statsSwapEnabled(unsigned char value)
{
    unsigned char* flag = base()->renderStats + 644;             // +0x108 + 644
    const unsigned char old = *flag;
    *flag = value;
    return old;
}


// Presents the active swap chain. Mode 3 only marks it presented; mode 2 uses default flags.
// Device loss and driver errors attempt restoration but still fail this frame; only
// device loss clears in-scene state. Retry policy depends on the HRESULT and spin flag.
// PE 0x10005AE0.
bool rendererPresent(unsigned int mode)
{
    RendDX9Base* b = base();
    if (b->framePresented)                                       // +0x101
        return false;
    // [CHOSEN, not recovered] docs/loading.md, "At the menu". Here, because the menu has no other step in common with the frames of a level
    // (SwiffRender.cpp): renderFrame is for those.
    Ra::shaderPreparationFrame();
    if (mode == 3)
    {
        b->framePresented = 1;
        return true;
    }
    if (mode == 2)
    {
        mode = b->presentAsync;                                  // +0x3AC
        // [CHOSEN, not recovered] https://github.com/kr4uzi/OpenBF2/issues/41: while a level loads
        // (LoadStat's callback is registered, GameLogic::beginLoadStats .. unregisterLoadCallback),
        // present as with renderer.presentAsync: D3DPRESENT_DONOTWAIT. Retail repaints the loading
        // screen on every effect load (shaderLoadingEvent, outside LoadStat's 1/30 s throttle),
        // ~1,700 presents per level; with vsync each blocking Present waited for a free back buffer,
        // so the load ran at the display's refresh rate. A busy device answers WASSTILLDRAWING; the
        // retail handling below keeps the frame and presents it at the next beginScene, which skips
        // that event's draw, so every drawn loading frame (the first and the last included) still
        // reaches the screen. Per backend: D3D9 (Windows) answers busy while its present queue is
        // full; the Metal device (macOS) acquires the drawable off the main thread and is busy until
        // one is free and the previous frame was shown; DXVK Native (Linux) ignores the flag and
        // presents as before. Presents outside a level load are unchanged.
        if (loadStat && loadStat->m_loadCallback)
            mode |= 1;                                           // D3DPRESENT_DONOTWAIT
    }

    IDirect3DSwapChain9* chain = b->swapChains[b->currentSwapChain];   // +0xE4[+0xF0]

#if defined(BF2_LINUX_CLIENT)
    bf2LinuxCaptureBeforePresent(chain);
#endif
    if (b->currentSwapChain == 0)
        filmtap::frame(b);                                       // [CHOSEN, not recovered] docs/film-tap.md
    HRESULT hr = chain->Present(0, 0, 0, 0, mode);
    while (hr)
    {
        // S_PRESENT_OCCLUDED, and any other success: the display sleeps, nobody sees this frame. Retail takes it for an
        // unknown error and stops (docs/retail-fixes.md).
        if (hr > 0)
            break;
        if (hr == static_cast<HRESULT>(0x88760868))            // D3DERR_DEVICELOST
        {
            b->inScene = 0;                                     // 0x10005C55, then falls through
            handleLostDevice(b);                                // result discarded
            return false;
        }
        if (hr == static_cast<HRESULT>(0x88760827))            // D3DERR_DRIVERINTERNALERROR
        {
            handleLostDevice(b);
            return false;
        }
        if (hr == static_cast<HRESULT>(0x8876021C))            // D3DERR_WASSTILLDRAWING
        {
            if (!b->presentSpinIfBusy)                          // +0x3AD
                return false;
        }
        else if (hr != static_cast<HRESULT>(0x8876086C)        // D3DERR_INVALIDCALL
              && hr != static_cast<HRESULT>(0x8876017C)        // D3DERR_OUTOFVIDEOMEMORY
              && hr != static_cast<HRESULT>(0x8007000E))       // E_OUTOFMEMORY
        {
            ::renddx9abi::Debug diagnostic(DebugTypeError, kDrawFile, 200, "");
            const char* const description = presentErrorDescription(hr);
            diagnostic << "Present returned unknown error.  " << description;
        }
        chain = b->swapChains[b->currentSwapChain];
        hr = chain->Present(0, 0, 0, 0, mode);
        if (!hr)
            break;
    }

    b->framePresented = 1;
    return true;
}


// Begins a frame, rolls statistics, and optionally clears color/depth/stencil.
// A null clearRgb selects base defaults, currently black from zero-initialized storage.
// PE 0x100059A0. The render-target flush is the recovered StateManager body at 0x10026240.
bool rendererBeginScene(const unsigned int* clearRgb, bool doClear)
{
    RendDX9Base* b = base();
    if (!b->framePresented)
    {
        if (!static_cast<IRenderer*>(g_rendererBase)->present(2))
            return false;
        b->framePresented = 1;
    }

    statsBeginFrame();

    if (device()->BeginScene() < 0)
    {
        ::renddx9abi::Debug(DebugTypeError, kDrawFile, 86, "") << "Failed to begin scene";
        return false;
    }
    ++b->frameOrdinal;                                           // +0x104

    if (doClear)
    {
        unsigned int colour;
        if (clearRgb)
            colour = (clearRgb[2] & 0xFF)
                   | ((clearRgb[1] & 0xFF) << 8)
                   | ((clearRgb[0] & 0xFF) << 16);
        else
            colour = (*reinterpret_cast<unsigned int*>(statsByte(b, 920)) & 0xFF)
                   | (static_cast<unsigned int>(*statsByte(b, 916)) << 8)
                   | (static_cast<unsigned int>(*statsByte(b, 912)) << 16);
        flushRenderTargetsSeam();
        device()->Clear(0, 0, 7, colour, 1.0f, 0);
    }

    b->inScene = 1;                                              // +0x100
    return true;
}


// The screenshot request and its two strings. [INFERRED] placement: the five functions sit
// between the frame bracket's helpers and endScene (0x10005640, RendDX9Draw.cpp per its
// __FILE__ string) in the shipped image.

// PE 0x10004FB0 - the screenshot directory, `renderer.screenDumpPath`'s read arm.
const std::string& rendererGetScreenDumpPath(void* renderer)
{
    return static_cast<RendDX9Base*>(renderer)->screenDumpPath;            // +0x3B0
}

// PE 0x10004FA0 - `renderer.screenDumpPath`'s write arm.
void rendererSetScreenDumpPath(void* renderer, const std::string& path)
{
    static_cast<RendDX9Base*>(renderer)->screenDumpPath = path;
}

// PE 0x10004F70 - `renderer.dumpScreen`: records the file name (empty for an automatically
// numbered capture) and requests the capture the next endScene performs.
void rendererRequestScreenDump(void* renderer, const std::string& name)
{
    RendDX9Base* b = static_cast<RendDX9Base*>(renderer);
    b->screenDumpName = name;                                               // +0x3CC
    b->screenDumpRequest = 1;                                               // +0x3E8
}

namespace {


// PE 0x10004E50 - the first "<directory>/screenNNN" for which neither the .png nor the .jpg
// exists, without extension and with every separator turned into a backslash.
std::string screenDumpNextName(const std::string& directory)
{
    int index = -1;
    bool taken;
    do
    {
        ++index;
        std::string png;
        png = formatString("%s/screen%03i.png", directory.c_str(), index);
        taken = ::dice::hfe::fileManager->fileExists(png);                  // +0x1C
        if (!taken)
        {
            std::string jpg;
            jpg = formatString("%s/screen%03i.jpg", directory.c_str(), index);
            taken = ::dice::hfe::fileManager->fileExists(jpg);
        }
    } while (taken);
    std::string name;
    name = formatString("%s/screen%03i", directory.c_str(), index);
    pathReplaceSeparators(name, '\\');                                      // sub_100751C0
    return name;
}

// PE 0x10005200 - the screenshot capture. Copies swap chain 0's back buffer into a scratch
// surface of the back-buffer size (retail: A8R8G8B8; here X8R8G8B8, see the retail fix below)
// and writes it twice, as <name>.png and <name>.jpg under
// the home directory: <screenDumpPath>/<requested name>, or the next free screenNNN. The
// file-manager open of the .png creates the directory. As shipped, no call's result is checked.
void rendererCaptureScreen(RendDX9Base* b)
{
    // [CHOSEN, not recovered] Retail fix "Screenshots are saved opaque instead of with the back
    // buffer's alpha" (docs/retail-fixes.md), first made for Linux under issue #36: retail
    // (0x1000521A) stages an A8R8G8B8 copy, so the .png keeps the back buffer's alpha. That alpha
    // is render-pass data, not transparency: the High terrain's low-detail pass leaves the
    // dynamic-shadow term in it, and the shadowed terrain came out as holes in the image.
    const D3DFORMAT captureFormat = D3DFMT_X8R8G8B8;
    IDirect3DSurface9* capture = 0;
    b->device->CreateOffscreenPlainSurface(b->pp.BackBufferWidth, b->pp.BackBufferHeight,
                                           captureFormat, D3DPOOL_SCRATCH, &capture, 0);   // +0x90
    IDirect3DSurface9* backBuffer = 0;
    b->swapChains[0]->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &backBuffer);               // +0x14
    // [CHOSEN, not recovered] Retail hands the multisampled back buffer to D3DX. With DXVK's d3d9.dll
    // that saves its upper left quarter, enlarged, so the samples are resolved first.
    IDirect3DSurface9* resolved = 0;
    D3DSURFACE_DESC desc;
    if (backBuffer->GetDesc(&desc) >= 0 && desc.MultiSampleType != D3DMULTISAMPLE_NONE
        && b->device->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE,
                                         &resolved, 0) >= 0
        && b->device->StretchRect(backBuffer, 0, resolved, 0, D3DTEXF_NONE) >= 0)
        D3DXLoadSurfaceFromSurface(capture, 0, 0, resolved, 0, 0, D3DX_FILTER_NONE, 0);
    else
        D3DXLoadSurfaceFromSurface(capture, 0, 0, backBuffer, 0, 0, D3DX_FILTER_NONE, 0);
    if (resolved)
        resolved->Release();

    std::string pngName;
    std::string jpgName;
    if (b->screenDumpName.size() != 0)                                       // +0x3E0
    {
        pngName = b->screenDumpPath + "/" + b->screenDumpName;
        jpgName = pngName + ".jpg";
    }
    else
    {
        pngName = screenDumpNextName(b->screenDumpPath);
        jpgName = pngName + ".jpg";
    }
    pngName += ".png";
    if (::renddx9abi::HostStream* const stream = ::dice::hfe::fileManager->open(
            pngName, static_cast<::renddx9abi::HostFileMode>(3),
            static_cast<::renddx9abi::HostFileAccess>(2), 0))                // +0x18
        stream->release();

    static const std::string home("@HOME@");                                // 0x1023B654
    if (pngName.find(home.c_str(), 0, home.size()) == 0)
        pngName.erase(0, home.size());
    if (jpgName.find(home.c_str(), 0, home.size()) == 0)
        jpgName.erase(0, home.size());

    const std::string pngPath = ::dice::hfe::fileManager->getHomeSubstitution() + pngName;  // +0x48
    D3DXSaveSurfaceToFileA(pngPath.c_str(), D3DXIFF_PNG, capture, 0, 0);
    const std::string jpgPath = ::dice::hfe::fileManager->getHomeSubstitution() + jpgName;
    D3DXSaveSurfaceToFileA(jpgPath.c_str(), D3DXIFF_JPG, capture, 0, 0);
    backBuffer->Release();
    capture->Release();
}

} // anonymous namespace


// [CHOSEN, not recovered] RendMisc/OverlayFrame.h: the frame is drawn, the interface included, and not presented yet.
// Hands it to the listeners of the client, with the back buffer as the render target.
static IDirect3DSurface9* s_offered = 0;        // the target of the frame that is being offered
static bool s_softened = false, s_filmed = false, s_fades = false;
static bool s_backed = false;                   // the picture behind a thing of a page has been softened, before this frame was offered

// docs/arsenal.md. Between the world and what is in the hands (BF2Render): what lies behind a thing that a page shows.
void rendererSoftenBehind()
{
    if (!::dice::hfe::eventManager)
        return;
    Backdrop back;
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kBackdropEvent, &back, 0.0f);
    IDirect3DSurface9* target = 0;
    if ((!(back.soft > 0.0f) && !back.feeds && back.keep < 0 && back.stills <= 0) || FAILED(device()->GetRenderTarget(0, &target)))
        return;
    s_backed = back.feeds ? geom::hudImageFeed(back.feed) : back.soft > 0.0f && soft::draw(device(), target, back.soft, 0, back.light);
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    const bool kept = back.keep >= 0 && soft::keep(device(), target, back.keep, back.part), shown = back.stills > 0 && soft::stills(device(), target, back.still, back.stills);
    static int s_told = 0;
    if (s_tells && (back.keep >= 0 || back.stills != s_told))
    {
        s_told = back.stills;
        ::renddx9abi::logf("Stills: keep %d %s; %d to show %s, the first is %d at %.0f/%.0f to %.0f/%.0f", back.keep, kept ? "done" : "no", back.stills, shown ? "done" : "no", back.still[0].place,
                           back.still[0].left, back.still[0].top, back.still[0].right, back.still[0].bottom);
    }
    s_backed = s_backed || kept || shown;
    target->Release();
}

static void softenOffered(float strength, const float* sheet)
{
    if (s_offered && soft::draw(device(), s_offered, strength, sheet))
        s_softened = true;
}

static void filmOffered()
{
    if (!s_offered)
        return;
    film::draw(device(), s_offered);
    s_filmed = true;
}

static bool keepOffered()
{
    const bool kept = s_offered && fade::keep(device(), s_offered);
    s_fades = s_fades || kept;
    return kept;
}

static void fadeOffered(float strength, float across, float larger)
{
    if (s_offered && fade::draw(device(), s_offered, strength, across, larger))
        s_fades = true;
}

static bool saveOffered(const char* file, int widest)
{
    D3DSURFACE_DESC desc;
    if (!s_offered || !file || widest <= 0 || FAILED(s_offered->GetDesc(&desc)))
        return false;
    // One sample for each pixel first; another size is a step of its own.
    IDirect3DSurface9* picture = 0;
    IDirect3DSurface9* smaller = 0;
    IDirect3DSurface9* plain = 0;
    bool done = SUCCEEDED(device()->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &picture, 0))
             && SUCCEEDED(device()->StretchRect(s_offered, 0, picture, 0, D3DTEXF_NONE));
    if (done && desc.Width > static_cast<UINT>(widest))
    {
        const UINT height = desc.Height * static_cast<UINT>(widest) / desc.Width;
        if (SUCCEEDED(device()->CreateRenderTarget(widest, height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &smaller, 0))
            && SUCCEEDED(device()->StretchRect(picture, 0, smaller, 0, D3DTEXF_LINEAR)))
        {
            desc.Width = widest;
            desc.Height = height;
        }
    }
    IDirect3DSurface9* const source = smaller && desc.Width == static_cast<UINT>(widest) ? smaller : picture;
    done = done && SUCCEEDED(device()->CreateOffscreenPlainSurface(desc.Width, desc.Height, D3DFMT_X8R8G8B8, D3DPOOL_SCRATCH, &plain, 0))
        && SUCCEEDED(D3DXLoadSurfaceFromSurface(plain, 0, 0, source, 0, 0, D3DX_FILTER_NONE, 0))
        && SUCCEEDED(D3DXSaveSurfaceToFileA(file, D3DXIFF_JPG, plain, 0, 0));
    for (IDirect3DSurface9* one : { picture, smaller, plain })
        if (one)
            one->Release();
    return done;
}

static bool readOffered(int side, unsigned* points)
{
    D3DSURFACE_DESC desc;
    if (!s_offered || !points || side <= 0 || FAILED(s_offered->GetDesc(&desc)) || desc.Width < static_cast<UINT>(side)
        || desc.Height < static_cast<UINT>(side))
        return false;
    IDirect3DSurface9* picture = 0;
    IDirect3DSurface9* plain = 0;
    const LONG left = static_cast<LONG>(desc.Width - side) / 2, top = static_cast<LONG>(desc.Height - side) / 2;
    const RECT middle = { left, top, left + side, top + side };
    D3DLOCKED_RECT lock;
    bool done = SUCCEEDED(device()->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &picture, 0))
             && SUCCEEDED(device()->StretchRect(s_offered, 0, picture, 0, D3DTEXF_NONE))
             && SUCCEEDED(device()->CreateOffscreenPlainSurface(side, side, D3DFMT_X8R8G8B8, D3DPOOL_SCRATCH, &plain, 0))
             && SUCCEEDED(D3DXLoadSurfaceFromSurface(plain, 0, 0, picture, 0, &middle, D3DX_FILTER_NONE, 0))
             && SUCCEEDED(plain->LockRect(&lock, 0, D3DLOCK_READONLY));
    if (done)
    {
        for (int row = 0; row < side; ++row)
        {
            const unsigned* const from = reinterpret_cast<const unsigned*>(static_cast<const char*>(lock.pBits) + row * lock.Pitch);
            for (int column = 0; column < side; ++column)
                points[row * side + column] = from[column] & 0xFFFFFFu;
        }
        plain->UnlockRect();
    }
    for (IDirect3DSurface9* one : { picture, plain })
        if (one)
            one->Release();
    return done;
}

bool rendererOfferOverlay(bool world)
{
    static OverlayFrame frame;
    RendDX9Base* const b = base();
    IDirect3DDevice9* const d3d = device();
    IDirect3DSurface9* back = 0;
    IDirect3DSurface9* target = 0;
    if (!b->inScene || !::dice::hfe::eventManager || FAILED(d3d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)))
        return false;
    frame.covers = false;
    D3DSURFACE_DESC desc;
    if (SUCCEEDED(back->GetDesc(&desc)) && SUCCEEDED(d3d->GetRenderTarget(0, &target)))
    {
        if (target != back)
            d3d->SetRenderTarget(0, back);
        frame.device = d3d;
        frame.width = static_cast<int>(desc.Width);
        frame.height = static_cast<int>(desc.Height);
        frame.world = world;
        frame.soften = &softenOffered;
        frame.film = &filmOffered;
        frame.keep = &keepOffered;
        frame.fade = &fadeOffered;
        frame.save = &saveOffered;
        frame.read = &readOffered;
        frame.open = true;
        s_offered = back;
        s_softened = s_filmed = s_fades = false;
        ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kOverlayFrameEvent, &frame, 0.0f);
        frame.open = false;
        s_offered = 0;
        if (!s_softened && !s_backed)
            soft::release();                    // no page is open: its copies go
        s_backed = false;
        if (!s_filmed)
            film::release();
        if (!s_fades)
            fade::release();
        if (target != back)
            d3d->SetRenderTarget(0, target);
        target->Release();
    }
    back->Release();
    return frame.covers;
}

// Ends the scene, clears frame flags and handles pending screenshot capture.
// PE 0x10005640.
bool rendererEndScene()
{
    RendDX9Base* b = base();
    if (!b->inScene)
        return false;

    // PE 0x10005659: dword_10247C58, the GeomMisc DebugTextWriterManager, draws its writers'
    // queued text before EndScene (manager slot +0x18).
    if (geom::g_DebugTextWriterManager)
        geom::debugTextWriterManagerDraw(geom::g_DebugTextWriterManager);

    if (device()->EndScene() < 0)
    {
        ::renddx9abi::Debug diagnostic(DebugTypeError, kDrawFile, 130, "");
        const bool inScene = b->inScene != 0;
        diagnostic << "Failed to end scene: FrameInProgress " << inScene;
        return false;
    }

    // PE 0x100056F3..0x10005711
    const bool capture = b->screenDumpRequest != 0;                         // +0x3E8
    b->framePresented = 0;
    b->inScene = 0;
    if (capture)
    {
        rendererCaptureScreen(b);
        b->screenDumpRequest = 0;
    }
    return true;
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
