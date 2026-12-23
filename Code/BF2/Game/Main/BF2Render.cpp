// Client renderer lifecycle, frame, and display-mode wrappers. Console screen-mode
// commands and Alt+Enter use this class; video-options apply goes through VideoSettings.

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "BF2ClientSeams.h"
#include "../../../Instrumentation/Hooks.h" // [CHOSEN, not recovered] Ryan1490/OpenBF2#1
#ifdef OPENBF2_INSTRUMENTATION
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include <cstring>
#endif
#include "BF2Engine.h"
#include "BF2Window.h"
#include "IVideoOptions.h"

#include "../../Core/ClassManager.h"
#include "../../Core/Debug.h"                    // setDisplayMode's "ScreenMode out of range" (line 460)
#include "../../Core/EventManager.h"             // eventManager - the two ECRenderer posts
#include "../../Core/IBase.h"
#include "../../Core/IProfilerClient.h"
#include "../../Core/PluginDll.h"
#include "../../Core/SettingsRepostitory.h"
#include "../Utility/BuildNrUtil.h"
#include "../IGameLogic.h"
#include "../../../RendDX9Abi/DisplayModeAbi.h"
#if defined(__APPLE__)
#include "../../Platform/macOS/FullscreenMode.h"
#endif

// render's own collaborators.
#include "../../Math/Mat4.h"
#include "../../RendMisc/IRenderer.h"
#include "../../RendMisc/IRenderView.h"          // the view `render` configures every frame
#include "../../Scene/Object/PlayerManager.h"    // world::playerManager (ds:0xA08F60)
#include "../DemoRecorder/DemoConfig.h"          // getFOV / getAspect on the embedded config
#include "../DemoRecorder/DemoRecorder.h"
#include "../Objects/ICameraObject.h"            // getTransformation(float) at +0x10
#include "../Objects/IPlayer.h"                  // getCamera (+0x17C) and getFov (+0x8C)
#include "../../Physics/LatencyCompensation.h"   // the two frame-telemetry words render publishes
#include "../../Physics/CollisionManager.h"
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_VIEW) && BF2_ANIM_VIEW
#include "../Objects/Game/FirstPersonMotion.h"
#endif

#include <algorithm>                              // std::find - listScreenModes' discarded search
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>                               // [CHOSEN, not recovered] getpid for the title
#endif

namespace dice {
namespace hfe {

extern ClassManager*        classManager;
extern SettingsRepostitory* settings;
extern BF2Engine*           bf2Engine;      // Shared engine owner.
extern IProfilerClient*     profilerClient; // ds:0x9A5C6C, published by Core Module::init (PE 0x68CC5F)

// Frame telemetry is owned by LatencyCompensation and written only by rendering.
// Its product supplies the clamped render-ahead latency.

#if defined(_WIN32)
namespace {
// [CHOSEN, not recovered] Windows: RendDX9.dll and TextureAtlasBuilder.dll delay-load d3dx9_25.dll
// (Code/Build/renddx9.cmd, textureatlasbuilder.cmd), so a missing or wrong-bitness D3DX runtime no
// longer stops the loader with a system error before the game can say anything. This loads it the
// way the delay-load helper will (the same name and search order) and keeps it loaded, so the
// plugins bind this module. RendDX9.dll also loads d3dx9_24.dll, by name, to read the mesh shaders'
// .mfx files, whether or not the effect cache is filled, and crashes when it is missing
// (Ra/RaShaderPermutator.cpp, MetaFx::generate). If either is missing: one message box, then the
// process ends with code 1.
void requireD3dxRuntime()
{
    const bool has24 = ::LoadLibraryA("d3dx9_24.dll") != 0;
    const bool has25 = ::LoadLibraryA("d3dx9_25.dll") != 0;
    if (has24 && has25)
        return;

    std::string text("The DirectX 9 runtime (");
    text += has25 ? "d3dx9_24.dll" : has24 ? "d3dx9_25.dll" : "d3dx9_24.dll and d3dx9_25.dll";
#if defined(_WIN64)
    text += ", 64-bit) is missing; run the ";
#else
    text += ", 32-bit) is missing; run the ";
#endif
    if (has24)                                        // the installer has d3dx9_25.dll only
        text += "OpenBF2 installer or the ";
    text += "Microsoft DirectX End-User Runtime.";
    ::MessageBoxA(0, text.c_str(), "OpenBF2", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    ::ExitProcess(1);
}
} // namespace
#endif

BF2Render* g_bf2Render               = 0; // ds:0x9A5580
IBase*     g_geometryTemplateManager = 0; // ds:0x9A5578

namespace {

// Pauses or resumes VTune around repeated demo-frame rendering: ds:0x9A5C6C (profilerClient, set
// from the "Profiler" singleton by Core Module::init, PE 0x68CC5F) +0x2C, dereferenced unguarded as
// in BF2.exe 0x45342B / 0x4534DC.
void profilerSetSuspended(bool suspended)
{
    profilerClient->pauseVTune(suspended);
}

// Releases collision debug geometry before the renderer module is unloaded.
void notifyCollisionManagerRendererShutdown(IBase* manager)
{
    static_cast<world::ICollisionManager*>(manager)->destroyDebugCollisionMeshes();
}

// The attested __FILE__ setDisplayMode's Debug() site carries (BF2.exe ds:0x89C538) - the same
// literal this file's Path line cites.
const char kSourcePath[] =
    "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Game\\Main\\BF2Render.cpp";

// RendDX9's plugin-owned display modes: the std::vector of display-mode records Renderer +0x3C
// returns (DisplayModeAbi.h; retail: a VC7.1 vector of 40-byte records). Both images share the STL
// (issue #7). The retail display-mode carrier embeds one record at offset 4.
typedef renddx9abi::DisplayModeRecord              RendererDisplayMode;
typedef std::vector<renddx9abi::DisplayModeRecord> RendererDisplayModes;

// size(). Retail open-codes it with VC7.1's arithmetic (0 while _First is null, else a signed
// pointer difference over 40 - the imul / sar / shr-add sequence at 0x453849 and 0x454970).
int rendererModeCount(const RendererDisplayModes& modes)
{
    return static_cast<int>(modes.size());
}

const RendererDisplayMode& rendererModeAt(const RendererDisplayModes& modes, unsigned int index)
{
    return modes[index];
}

// Requests modes with all three filter flags enabled. Renderer caching means
// an earlier VideoOptions query can already have populated the list with its filter.
const RendererDisplayModes& rendererDisplayModes(dx9rend::IRenderer* renderer)
{
    dx9rend::DisplayModeFilter filter;
    filter.aspect4by3                = true;                  // [ebp-4]
    filter.crossCheckDisplaySettings = true;                  // [ebp-3]
    filter.minimumResolution         = true;                  // [ebp-2]
    return *static_cast<const RendererDisplayModes*>(renderer->slot_0x3C(&filter));
}

// Requires a nonempty depth-format list; init and setDisplayMode retain one entry.
// Returns a borrowed reference.
const unsigned int& carrierDepthFront(const renddx9abi::HostDisplayMode& carrier)
{
    return *renddx9abi::hostDepthFirst(carrier);
}

} // anonymous namespace

// BF2.exe 0x00453060.
BF2Render::BF2Render(BF2Engine* engine)
    : m_engine(engine)
    , m_window(0)
    , m_rendererDll(0)
    , m_renderer(0)
    , m_postProductionFrameWork(0)
    , m_displayModeCarrier(0)
    , m_displayModeIndex(-1)
{
    // : the constructor publishes itself and the shipped destructor does not clear it.
    g_bf2Render = this;
}

// BF2.exe 0x004548B0.
BF2Render::~BF2Render()
{
    shutdown();
}

// BF2.exe 0x004530A0.
void BF2Render::beforeFrame()
{
    // Retail checks the DLL handle but does not check the renderer pointer here.
    if (m_rendererDll && (!gameLogic || gameLogic->isLevelLoaded()))
        m_renderer->beginFrame();
}

// BF2.exe 0x004530D0.
void BF2Render::update(double frameTime)
{
    if (m_rendererDll && m_renderer && (!gameLogic || gameLogic->isLevelLoaded()))
        m_renderer->update(frameTime);
}

int BF2Render::getDisplayModeIndex() const { return m_displayModeIndex; }
IBase* BF2Render::getPostProductionFrameWork() { return m_postProductionFrameWork; }
// BF2.exe 0x00453110.
bool BF2Render::rendererSlot0x14() // unguarded tail dispatch
{ return m_renderer->slot_0x14(); }
bool BF2Render::rendererSlot0x18() // unguarded tail dispatch
{ return m_renderer->slot_0x18(); }

// BF2.exe 0x004531B0.
IBase* BF2Render::getRenderView()
{
    return m_renderer->getRenderView();
}

// BF2.exe 0x00454370.
bool BF2Render::init()
{
#if defined(_WIN32)
    requireD3dxRuntime();   // [CHOSEN, not recovered] before the window exists; see above
#endif
    m_window = m_engine->getWindow();
    assert(m_window && "create a window");              // BF2Render.cpp:166

    // [CHOSEN, not recovered] The "-LC" branding stays in the window title. It used to be part
    // of BuildNrUtil::getBuildNrString, which is protocol - the GameSpy buildNr key and the
    // gamever filter clause - so a branded stamp cut the rebuilt client off from every real server.
    // A window title reaches nothing but the taskbar.
    std::ostringstream title;
    title << "BF2 (v" << BuildNrUtil::getBuildNrString() << "-LC"
#if defined(_WIN32)
          << ", pid: " << ::GetCurrentProcessId() << ")";
#else
          << ", pid: " << static_cast<unsigned long>(::getpid()) << ")";
#endif

    const bool fullscreen = settings->boolGet("GSFullScreen", false);
    const int width        = settings->intGet("GSWindowSizeX", 800);
    const int height       = settings->intGet("GSWindowSizeY", 600);

    if (!m_window->isCreated()
        && !m_window->open(title.str(), width, height,
                                         fullscreen, fullscreen, -1))
        return false;

    assert(m_window->getHwnd() && "window not created"); // BF2Render.cpp:188

    m_displayModeCarrier = new renddx9abi::HostDisplayMode();
    m_displayModeCarrier->fullscreen = fullscreen ? 1 : 0;
    m_displayModeCarrier->mode.width       = static_cast<unsigned short>(width);
    m_displayModeCarrier->mode.height      = static_cast<unsigned short>(height);
    m_displayModeCarrier->mode.refresh   = static_cast<unsigned short>(
        settings->intGet("GSRefresh", 85));
    m_displayModeCarrier->mode.bpp         = 32;
    m_displayModeCarrier->vsync       = 0;

    m_displayModeCarrier->mode.depthFormats.push_back(75u); // D3DFMT_D24S8
    m_displayModeCarrier->windows.push_back(
        reinterpret_cast<void*>(m_window->getHwnd()));

    if (fullscreen)
        m_window->toggleFullscreenStyle();

    SingletonRegInfo temporaryWindow;
    temporaryWindow.name     = "hWndBf2TempSlt";
    temporaryWindow.instance = reinterpret_cast<IBase**>(&m_displayModeCarrier);
    temporaryWindow.iid      = 0;
    temporaryWindow.classId  = 0;
    temporaryWindow.flags    = 4;
    classManager->registerSingleton(temporaryWindow);

    m_rendererDll = LoadLibraryBf("RendDX9.dll");
    if (!m_rendererDll)
    {
        // Shipped behavior: failure returns without unregistering the temporary singleton. The
        // carrier is likewise only destroyed when a renderer DLL handle exists in shutdown().
        return false;
    }

    g_geometryTemplateManager = classManager->getSingleton("GeometryTemplateManager");
    m_renderer = static_cast<dx9rend::IRenderer*>(classManager->getSingleton("Renderer"));
    g_renderer                = m_renderer;

    // Unchecked in BF2.exe: a successfully initialized plugin is required to publish Renderer.
    m_renderer->initialize();

    m_postProductionFrameWork = classManager->getSingleton("PostProductionFrameWork");
    classManager->unregisterSingleton("hWndBf2TempSlt");

    // Two result-discarded virtual calls at 0x4547BD/0x4547C2, preserved in order.
    (void)m_window->getHasFocus();
    (void)m_window->isCreated();
    return true;
}

void BF2Render::shutdown()
{
    IBase* collisionManager = classManager->getSingleton("CollisionManager");
    if (collisionManager)
        notifyCollisionManagerRendererShutdown(collisionManager);

    if (m_rendererDll)
    {
        if (m_displayModeCarrier)
        {
            delete m_displayModeCarrier;
        }

        FreeLibraryBf(m_rendererDll, "Renderer");
    }
}

// Configures the frame's camera and view distance, then drives renderer output.
// A renderer module must be loaded. Active paths require player manager, render view,
// video options and profiler services; those dependencies are not null-checked.
// [TEMP] [CHOSEN, not recovered] the last playback camera matrix, for BF2_PLAY_TRACE's demo arm.
Mat4 g_demoTraceCameraMatrix;
bool g_demoTraceCameraValid = false;
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_VIEW) && BF2_ANIM_VIEW
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. The DLL calls this
// on the render thread for its FOV override only. Never return pointers
// into the soldier or write through the source view.
extern "C" __declspec(dllexport) bool BF2_WeaponViewV1(const float* src,float* dst) {
    if (!firstview::enabled() || !src || !dst || src==dst) return false;
    const auto& o=firstview::local().out;
    if (!o.x && !o.y && !o.z) return false;
    std::memcpy(dst,src,16*sizeof(float));
    firstview::offsetWeapon(dst,o);
    return true;
}

static void composeFirstPerson(world::IPlayer* player,float dt,float fov,float* matrix) {
    auto& film=firstview::local();
    auto& in=film.in;
    static const bool scripted=std::getenv("BF2_INPUT_SCRIPT")!=nullptr;
    const auto* owner=film.fresh && player->hasFirstPersonView() ? player->getVehicle() : nullptr;
    if (scripted && film.fresh &&
        (!owner || owner!=in.owner || !film.observed || film.observed!=in.camera)) {
        static unsigned rejected=0;
        if ((rejected++%120)==0)
            std::fprintf(stderr,"BF2_VIEW_SKIP owner=%d observed=%d camera=%d\n",
                         int(owner==in.owner),int(film.observed!=nullptr),int(film.observed==in.camera));
    }
    if (!film.consume(owner)) return;
    const float nativeFov=player->getCamera()->getActiveFOV();
    in.zoom=in.zoom || (nativeFov>0 && fov<nativeFov-.001f);
    const auto& o=film.out=film.state.step(in,matrix,dt,firstview::tuning());
    firstview::rollView(matrix,o.roll);
    if (scripted) {
        static unsigned n=0;
        if ((n++%5)==0)
            std::fprintf(stderr,"BF2_VIEW n=%u dt=%.5f pose=%u speed=%.2f air=%d zoom=%d reload=%d hp=%.3f raw=%.4f roll=%.4f mm=%.3f/%.3f/%.3f\n",
                n,dt,in.pose,in.speed,int(in.air),int(in.zoom),int(in.reload),in.health,
                in.nativeRoll,o.roll,o.x*1000,o.y*1000,o.z*1000);
    }
}

// Expire both snapshots even for unloaded levels, demos and missing
// cameras. A nested renderScene (menu/preview) never asks for an offset.
struct FirstPersonFrame {
    firstview::Local* film;
    FirstPersonFrame():film(firstview::enabled()?&firstview::local():nullptr) {
        if (film) film->begin();
    }
    ~FirstPersonFrame() {
        if (film) film->end();
    }
};
#endif

// BF2.exe 0x00453270.
bool BF2Render::render(double frameTime, DemoRecorder* recorder)
{
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_VIEW) && BF2_ANIM_VIEW
    FirstPersonFrame viewFrame;
#endif
    // : the module handle decides, not the renderer pointer.
    if (!m_rendererDll)
        return false;

    // : nothing is drawn until the level is in - and that counts as a rendered frame.
    if (gameLogic && !gameLogic->isLevelLoaded())
        return true;

#ifdef OPENBF2_INSTRUMENTATION
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Local observations, no player names.
    if (world::playerManager && obf2diag::botsDue()) {
        unsigned count=0;
        for (auto* bot : world::playerManager->getPlayers()) {
            if (!bot || !bot->getIsAIPlayer()) continue;
            if (++count>128) break;
            auto* object=bot->getVehicle();
            if (object) {
                for (unsigned i=0; i<16 && object->getParent(); ++i) object=object->getParent();
                const auto& p=object->getAbsolutePosition();
                const float xyz[]={p.x,p.y,p.z};
                const auto* t=object->getTemplate();
                obf2diag::bot(bot->getId(),bot->getTeam(),bot->getIsAlive(),object->getObjectId(),
                              t ? t->getName().c_str() : "",xyz);
            } else {
                obf2diag::bot(bot->getId(),bot->getTeam(),bot->getIsAlive(),0,"",nullptr);
            }
        }
    }
#endif

    if (recorder && recorder->isOpenForPlayback())
    {
        // BF2.exe 0x4532BB: the identity Mat4 constructor (0x440B20), then
        // DemoRecorder::getPlaybackMatrixAndFOV (0x54BC20) with no FOV out-parameter.
        Mat4 transform = Mat4::getIdentity();
        recorder->getPlaybackMatrixAndFOV(&transform, 0);
        g_demoTraceCameraMatrix = transform;     // [TEMP] BF2_PLAY_TRACE's demo arm (BF2Engine.cpp)
        g_demoTraceCameraValid = true;
        const float fov    = recorder->demoConfig.getFOV();
        const float aspect = recorder->demoConfig.getAspect();
        m_renderer->getRenderView()->setFov(fov);                  // +0x1C
        m_renderer->getRenderView()->setViewMatrix(transform.m);   // +0x60
        m_renderer->getRenderView()->setAspect(aspect);            // +0x40
    }
    else if (world::playerManager->getLocalHumanPlayer())
    {
        // : retail asks the manager again here and a third time below, and asks the player
        // for its camera twice. Both repeats are preserved.
        world::IPlayer* player = world::playerManager->getLocalHumanPlayer();
        if (player->getCamera())
        {
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_VIEW) && BF2_ANIM_VIEW
            if (viewFrame.film && viewFrame.film->fresh)
                viewFrame.film->requested=player->getCamera();
#endif
            Mat4 transform(world::playerManager->getLocalHumanPlayer()->getCamera()
                               ->getTransformation(static_cast<float>(frameTime)));
            const float fov = player->getFov();                          // +0x8C
#ifdef OPENBF2_INSTRUMENTATION
            // [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Copy values only.
            const bool sample = obf2diag::beginView();
            if (sample || obf2diag::controlEnabled()) {
                auto* controlled = player->getVehicle();
                if (controlled) {
                    const auto& p = controlled->getAbsolutePosition();
                    const float xyz[] = {p.x,p.y,p.z};
                    const auto* t = controlled->getTemplate();
                    obf2diag::control(controlled->getObjectId(),t ? t->getName().c_str() : "",xyz);
                    if (sample) obf2diag::camera(transform.m,fov,xyz);
                } else {
                    obf2diag::control(0,"",nullptr);
                    if (sample) obf2diag::camera(transform.m,fov,nullptr);
                }
            }
#endif
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_VIEW) && BF2_ANIM_VIEW
            if (viewFrame.film)
                composeFirstPerson(player,static_cast<float>(frameTime),fov,transform.m);
#endif
            m_renderer->getRenderView()->setAdjustedFov(fov);       // +0x18
            m_renderer->getRenderView()->setViewMatrix(transform.m);// +0x60
        }
    }

    // : the far plane, reached on every path - including the two that set no view at all.
    const int         viewDistanceDefault = 500;                    // 0x1F4
    const std::string viewDistanceName("GSViewDistance");
    IVideoOptions* videoOptions = m_renderer->getVideoOptions();    // +0x74, before the settings read
    const int& viewDistance = settings->intGet(viewDistanceName, viewDistanceDefault);
    const float farPlane = videoOptions->getViewDistanceScale() * viewDistance;
    m_renderer->getRenderView()->setFarPlane(farPlane);             // +0x38
#ifdef OPENBF2_INSTRUMENTATION
    obf2diag::renderRange(farPlane,static_cast<float>(viewDistance));
#endif

    // : ordinarily one pass. A demo carrying the VTune flag suspends the profiler around
    // the loop and repeats the same frame vtuneRepeatCount times. The `config` null test retail
    // emits is dead - the pointer is the address of an embedded member - but it is what the
    // instructions do, so it stays.
    const DemoConfig* config = 0;
    if (recorder)
        config = &recorder->demoConfig;

    int passes = 1;
    if (recorder && recorder->byte84)
    {
        profilerSetSuspended(false);
        passes = config ? config->vtuneRepeatCount : 1;
    }

    // : the first pass gets the real frame time and every repeat gets 0.0 (ds:0x880F08), so
    // the scene is redrawn without advancing. `result` starts true, so a zero count answers true.
    double passFrameTime = frameTime;
    bool result = true;
    while (passes-- != 0)
    {
        // Pass the clamped main-loop delta to rendering and HUD animation.
        result = m_renderer->renderFrame(passFrameTime, bf2Engine->mainLoopDeltaTime); // +0x28
#ifdef OPENBF2_INSTRUMENTATION
        if (result && obf2diag::sampling() && obf2diag::terrainEnabled()) {
            // Same native stats block as TerrainDraw.cpp terrainRendererStat(612).
            // RendDX9Draw.cpp statsBeginFrame resets this range each frame.
            const auto* stats = static_cast<const unsigned char*>(m_renderer->getRenderStats());
            if (stats) {
                unsigned batches;
                std::memcpy(&batches,stats+612,sizeof(batches));
                obf2diag::terrain(batches);
            }
        }
        obf2diag::endView();
#endif
        OBF2_FRAME(result);
        passFrameTime = 0.0;
        if (!result)
            break;
    }

    // : the telemetry pair, published only when the value is strictly positive. Retail
    // fetches +0xA0 twice - once to test it, once to divide - and that is kept.
    if (m_renderer->getFrameRate() > 0.0)                           // ds:0x93C850 is 0.0
    {
        rendererInverseFrameTime = static_cast<float>(1.0 / m_renderer->getFrameRate());
        rendererFrameCount = static_cast<int>(m_renderer->getRenderAheadLimit());
    }

    if (recorder && recorder->byte84)
        profilerSetSuspended(true);

    return result;
}

// Intentionally empty virtual slot; its original name remains [UNRESOLVED].
void BF2Render::slot0x10()
{
}

// Toggles window style and renderer fullscreen state, updates settings, then posts the event.
// Requires window, carrier, renderer, settings and event manager. Renderer refusal is ignored.
// The event payload contains height alone; consumers expecting packed dimensions observe width zero.
// [UNRESOLVED] The source return type is unknown; the declared unsigned result preserves postEvent's value.
// BF2.exe 0x453130: the carrier is reused and only event 1 is posted (height alone).
unsigned int BF2Render::toggleFullscreen()
{
    m_window->toggleFullscreenStyle();                                          // +0x48
    m_displayModeCarrier->fullscreen = (m_displayModeCarrier->fullscreen == 0);
#if defined(__APPLE__)
    // [CHOSEN, not recovered] Cocoa never changes the display mode. The startup carrier can
    // predate profile application; use the renderer's applied mode and AA, then resize the
    // host before Reset so its drawable, pointer mapping and restored window agree.
    dx9rend::prepareMacFullscreenMode(m_renderer, *m_displayModeCarrier);
    m_window->resize(m_displayModeCarrier->mode.width, m_displayModeCarrier->mode.height);
    eventManager->postEvent(static_cast<EventCategory>(11), 3, 0, 0.0f);
#endif
    m_renderer->setDisplayMode(*m_displayModeCarrier);                          // +0x10
#if defined(__APPLE__)
    // [CHOSEN, not recovered] As on video-options apply, notify menu layout after Reset.
    // The retail toggle event below does not reach BF2Engine's resolution handler.
    unsigned int packedSize = (static_cast<unsigned int>(m_displayModeCarrier->mode.width) << 16)
                              | m_displayModeCarrier->mode.height;
    eventManager->postEvent(static_cast<EventCategory>(11), 2, &packedSize, 0.0f);
#endif

    settings->boolSet(std::string("GSFullScreen"),                              // +0x54
                      reinterpret_cast<const bool&>(m_displayModeCarrier->fullscreen));

    long long payload = static_cast<int>(m_displayModeCarrier->mode.height);         // movzx / cdq
    return eventManager->postEvent(static_cast<EventCategory>(11), 1,          // ECRenderer,
                                   &payload, 0.0f);                             //   REToggleFullscreen
}

// Ensures display modes are collected and checks their depth formats. Produces no
// listing because the original print path is absent. [INFERRED] Method spelling.
// BF2.exe 0x00453810.
void BF2Render::listScreenModes()
{
    const RendererDisplayModes& modes = rendererDisplayModes(m_renderer);       // +0x3C
    for (unsigned int i = 0; i < static_cast<unsigned int>(rendererModeCount(modes)); ++i)
    {
        const RendererDisplayMode& mode = rendererModeAt(modes, i);
        (void)std::find(mode.depthFormats.begin(), mode.depthFormats.end(),
                        carrierDepthFront(*m_displayModeCarrier));              // discarded
    }
}

// Selects a display mode; an out-of-range index is a fatal error.
// Preserves the current depth format, clears multisampling, resizes the window and
// posts REChangeResolution after applying the mode. No pre-change event is posted.
// Requires the renderer, mode carrier, window and event manager; renderer refusal is ignored.
// [PLATFORM] Native vector operations retain their own allocation semantics.
// BF2.exe 0x00454930.
void BF2Render::setDisplayMode(int index)
{
    const RendererDisplayModes& modes = rendererDisplayModes(m_renderer);       // +0x3C
    if (index < 0 || index >= rendererModeCount(modes))
    {
        Debug(DebugTypeError, kSourcePath, 460, "") << "ScreenMode out of range";
        return;
    }

    const unsigned int depthFormat = carrierDepthFront(*m_displayModeCarrier);
    m_displayModeCarrier->mode = rendererModeAt(modes, index);
    m_displayModeCarrier->mode.depthFormats.clear();
    m_displayModeCarrier->mode.depthFormats.push_back(depthFormat);
    m_displayModeCarrier->mode.multiSample.clear();

    m_window->resize(m_displayModeCarrier->mode.width,                         // +0x44
                           m_displayModeCarrier->mode.height);
    m_renderer->setDisplayMode(*m_displayModeCarrier);                          // +0x10
    m_displayModeIndex = index;

    // `shl ecx, 10h / add ecx, edx` (0x454A27..0x454A2A). Unsigned here only so a width above
    // 0x7FFF cannot overflow a signed shift; the dword is bit-identical.
    unsigned int packed = (static_cast<unsigned int>(m_displayModeCarrier->mode.width) << 16)
                        + m_displayModeCarrier->mode.height;
    eventManager->postEvent(static_cast<EventCategory>(11), 2, &packed, 0.0f); // ECRenderer,
}                                                                               //   REChangeResolution

} // namespace hfe
} // namespace dice

#endif // !dedicated
