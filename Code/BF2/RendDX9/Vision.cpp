// [CHOSEN, not recovered] See RendMisc/VisionLook.h and docs/visions.md. What is warm is drawn once more, onto a picture of its own against the depth of the scene; once the world
// and the weapon in his hands are there, the picture is turned into the one that he sees. Everything here is made when something first asks for it.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"
#include "ShaderParameter.h"
#include "../Core/EventManager.h"
#include "../Game/IEventListener.h"      // EventCategory
#include "../Core/DepthMode.h"
#include "../Geom/HeatDraw.h"
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/VisionLook.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
extern IBase* g_QuadDrawer;
void quadDrawerFlush(void* drawer);                             // QuadDrawer.cpp
}
namespace dx9rend {

extern void* g_rendererBase;
extern void* g_shaderManager;
void* effectD3dxHandle(void* effect);

namespace visions {
namespace {

enum { Day, Night, Thermal, ThermalBlack, Fusion };             // Kind of Game/Vision/VisionBook.h

struct State
{
    IDirect3DSurface9*   samples;                               // of the warmth, where the depth of the scene has samples
    scenedepth::Picture  heat;
    IDirect3DSurface9*   whole;                                 // of the picture without samples
    scenedepth::Picture  scene, soft[2];
    D3DSURFACE_DESC      made;
    bool                 failed, drawn;                         // the warmth of this picture is there
};
State               g_state, g_second;                          // of the player's own picture; of a camera's (SecondView.cpp)
scenedepth::Screen  g_shader("shaders/openbf2_vision"), g_soft("shaders/openbf2_hud");
VisionLook          g_look;
std::vector<HeatThing> g_things;

IDirect3DDevice9* device() { return static_cast<RendDX9Base*>(g_rendererBase)->device; }

template <class T> void dropObject(T*& what)
{
    if (what)
        what->Release();
    what = 0;
}

void release(State& s)
{
    dropObject(s.samples);
    dropObject(s.whole);
    scenedepth::Picture* const all[] = { &s.heat, &s.scene, &s.soft[0], &s.soft[1] };
    for (scenedepth::Picture* one : all)
        scenedepth::drop(*one);
    s.made = D3DSURFACE_DESC();
    s.failed = s.drawn = false;
}

class Lost final : public DeviceLostResetListener
{
public:
    void onDeviceLost() override
    {
        release(g_state);
        release(g_second);
        g_shader.release();
        g_soft.release();
    }
    void onDeviceReset() override {}
    void onDeviceDestroy() override { onDeviceLost(); }
} s_lost;

bool ready(State& s, const D3DSURFACE_DESC& target)
{
    static bool s_listens = false;
    if (!s_listens)
    {
        s_listens = true;
        registerDeviceLostResetListener(&s_lost, 1);
    }
    if (s.made.Width == target.Width && s.made.Height == target.Height && s.made.Format == target.Format && s.made.MultiSampleType == target.MultiSampleType &&
        s.made.MultiSampleQuality == target.MultiSampleQuality)
        return !s.failed && g_shader.ready() && g_soft.ready();
    release(s);
    s.made = target;
    const bool         samples = target.MultiSampleType != D3DMULTISAMPLE_NONE;
    const unsigned int wide = std::max(1u, target.Width / 4), high = std::max(1u, target.Height / 4);
    const D3DFORMAT    format = target.Format == D3DFMT_X8R8G8B8 ? D3DFMT_A8R8G8B8 : target.Format;
    s.failed = !g_shader.ready() || !g_soft.ready() ||
               (samples && (FAILED(device()->CreateRenderTarget(target.Width, target.Height, D3DFMT_A8R8G8B8, target.MultiSampleType, target.MultiSampleQuality, FALSE, &s.samples, 0)) ||
                            FAILED(device()->CreateRenderTarget(target.Width, target.Height, target.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &s.whole, 0)))) ||
               !scenedepth::make(s.heat, target.Width, target.Height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8) || !scenedepth::make(s.scene, target.Width, target.Height, D3DUSAGE_RENDERTARGET, format) ||
               !scenedepth::make(s.soft[0], wide, high, D3DUSAGE_RENDERTARGET, format) || !scenedepth::make(s.soft[1], wide, high, D3DUSAGE_RENDERTARGET, format);
    if (s.failed)
    {
        ::renddx9abi::logf("Vision: no room for its pictures or no shader; seen as by day");
        const D3DSURFACE_DESC tried = s.made;
        release(s);
        s.made = tried;
        s.failed = true;
    }
    return !s.failed;
}

ShaderParameter* parameter(const char* semantic) { return effectGetShaderParameterBorrowedTyped(g_shader.effect(), std::string(semantic)); }

void soften(State& s)
{
    ID3DXEffect* const raw = g_soft.raw();
    const float        x = 1.0f / std::max(1u, s.made.Width / 4), y = 1.0f / std::max(1u, s.made.Height / 4);
    g_soft.give4("HudSize", x, y, static_cast<float>(s.made.Width) / std::max(1u, s.made.Height), 0.0f);
    scenedepth::Frame frame = scenedepth::Frame();
    frame.target = stateManagerGetRenderTarget(0);
    scenedepth::Bracket bracket(frame);
    for (int i = 0; i < 4; ++i)
    {
        const bool down = (i & 1) != 0;
        raw->SetTexture("HudPicture", s.soft[down].texture);
        g_soft.give4("HudStep", down ? 0.0f : x, down ? y : 0.0f, 0.0f, 0.0f);
        bracket.select(s.soft[!down].surface);
        g_soft.pass("HudSoft");
        raw->SetTexture("HudPicture", 0);
    }
}

// All that is warm, onto the picture for it, against a depth that was drawn from the same place. `camera`: its rows, the eye is the fourth; `clip`: from the world onto the screen.
void paintHeat(State& s, const VisionLook& look, const float* camera, const float* clip)
{
    IDirect3DDevice9* const  d3d = device();
    IDirect3DSurface9* const onto = s.samples ? s.samples : s.heat.surface;
    stateManagerSetRenderTarget(0, onto);
    flushRenderTargetsSeam();
    d3d->Clear(0, 0, D3DCLEAR_TARGET, 0x00000000u, 1.0f, 0);
    static const char* const places[kHeatSpots] = { "HeatPlace0", "HeatPlace1", "HeatPlace2", "HeatPlace3" };
    g_shader.give("HeatClip", clip);
    // The third column of `clip` is so many of the fourth and a number on top: that one, over the distance, is what depth tells distances apart by.
    const double across = double(clip[3]) * clip[3] + double(clip[7]) * clip[7] + double(clip[11]) * clip[11];
    const double along = across > 0.0 ? (double(clip[2]) * clip[3] + double(clip[6]) * clip[7] + double(clip[10]) * clip[11]) / across : 0.0;
    g_shader.give4("HeatHair", across > 0.0 ? static_cast<float>(clip[14] - along * clip[15]) : 0.0f, 0.0f, 0.0f, 0.0f);
    g_shader.give4("HeatEye", camera[12], camera[13], camera[14], std::max(1.0f, look.range));
    const float bias = geom::heatBias(bf2depth::reversed());
    DWORD       biased;
    std::memcpy(&biased, &bias, sizeof(biased));
    stateManagerSetRenderState(195u, biased);                   // D3DRS_DEPTHBIAS
    const geom::HeatPass pass = { g_shader.effect(), parameter("HeatBones"), parameter("HeatWorld"), parameter("HeatUnpack"), parameter("HeatWhole"),
                                   reinterpret_cast<const Mat4*>(clip) };
    for (int at = 0; look.things && at < look.count; ++at)
    {
        const HeatThing&               one = look.things[at];
        const geom::HeatDrawer* const drawer = one.geometry ? static_cast<const geom::HeatDrawer*>(static_cast<IBase*>(one.geometry)->queryInterface(geom::kHeatQuery)) : 0;
        if (!drawer || !pass.bones || !pass.world || !pass.unpack)
            continue;
        float more[kHeatSpots] = {};
        for (int i = 0; i < kHeatSpots; ++i)
        {
            const bool there = i < one.spots;
            more[i] = there ? one.spot[i].heat : 0.0f;
            g_shader.give4(places[i], there ? one.spot[i].place[0] : 0.0f, there ? one.spot[i].place[1] : 0.0f, there ? one.spot[i].place[2] : 0.0f, there ? one.spot[i].radius : 0.01f);
        }
        g_shader.give("HeatMore", more);
        g_shader.give4("HeatOf", one.heat, 0.0f, 0.0f, 0.0f);
        effectSetTechniqueByName(g_shader.effect(), std::string(drawer->skinned ? "HeatOfBodies" : "HeatOfParts"));
        effectBegin(g_shader.effect());
        effectBeginPass(g_shader.effect(), 0);
        drawer->draw(one.geometry, pass);
        effectEnd(g_shader.effect());
    }
    stateManagerSetRenderState(195u, 0u);
    if (s.samples)
        d3d->StretchRect(s.samples, 0, s.heat.surface, 0, D3DTEXF_NONE);
    s.drawn = true;
}

// The finished picture, as he sees it. `bracket`: the target is his.
void paintPicture(State& s, const VisionLook& look, IDirect3DTexture9* from, IDirect3DSurface9* to, scenedepth::Bracket& bracket)
{
    ID3DXEffect* const raw = g_shader.raw();
    g_shader.give4("VisionSize", 1.0f / s.made.Width, 1.0f / s.made.Height, static_cast<float>(s.made.Width) / std::max(1u, s.made.Height),
                   look.time - std::floor(look.time / 600.0f) * 600.0f);
    g_shader.give4("VisionHow", look.kind == ThermalBlack ? 1.0f : 0.0f, look.cover, static_cast<float>(look.way), look.weak);
    g_shader.give4("VisionTint", 0.36f, 1.0f, 0.46f, 1.0f);
    raw->SetTexture("VisionPicture", from);
    raw->SetTexture("VisionBlurred", s.soft[0].texture);
    if (!s.drawn)
    {
        bracket.select(s.heat.surface);
        device()->Clear(0, 0, D3DCLEAR_TARGET, 0x00000000u, 1.0f, 0);
    }
    raw->SetTexture("VisionHeat", s.heat.texture);
    bracket.select(to);
    g_shader.pass(look.kind == Night ? "VisionNight" : look.kind == Fusion ? "VisionFusion" : look.kind <= Day ? "VisionPlain" : "VisionWarm");
    raw->SetTexture("VisionPicture", 0);
    raw->SetTexture("VisionBlurred", 0);
    raw->SetTexture("VisionHeat", 0);
}

bool shows(int kind) { return kind >= Thermal && kind <= Fusion; }

} // anonymous namespace

// Once in each picture, before anything of it is drawn.
void ask()
{
    g_state.drawn = false;
    g_look = VisionLook();
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kVisionEvent, &g_look, 0.0f);
    g_things.assign(g_look.things, g_look.things + (g_look.things ? g_look.count : 0));
    g_look.things = g_things.data();
}

// After the solid world: the depth of the scene is that of what one sees.
void drawHeat()
{
    if (!shows(g_look.kind))
        return;
    flushRenderTargetsSeam();
    IDirect3DSurface9* const target = stateManagerGetRenderTarget(0);
    IDirect3DSurface9* const depth = rendererDepthStencilSurface();
    D3DSURFACE_DESC          desc, deep;
    if (!target || !depth || FAILED(target->GetDesc(&desc)) || FAILED(depth->GetDesc(&deep)) || desc.Width != deep.Width || desc.Height != deep.Height || !ready(g_state, desc))
        return;
    D3DVIEWPORT9 viewport;
    device()->GetViewport(&viewport);
    target->AddRef();
    stateManagerPush();
    IRenderView* const view = rendererGetRenderView();
    paintHeat(g_state, g_look, view->getViewMatrixPtr()->m, view->getViewProjectionMatrixPtr()->m);
    stateManagerPop();
    stateManagerSetRenderTarget(0, target);
    flushRenderTargetsSeam();
    device()->SetViewport(&viewport);
    target->Release();
}

// Over the finished world, before the HUD.
void drawVision()
{
    const bool changes = g_look.cover > 0.002f;
    if (g_look.kind <= Day && !changes)
        return;
    geom::quadDrawerFlush(geom::g_QuadDrawer);
    State&             s = g_state;
    scenedepth::Frame  frame = scenedepth::Frame();
    frame.target = stateManagerGetRenderTarget(0);
    if (!frame.target || FAILED(frame.target->GetDesc(&frame.picture)) || !ready(s, frame.picture))
        return;
    IDirect3DDevice9* const d3d = device();
    if ((s.whole && FAILED(d3d->StretchRect(frame.target, 0, s.whole, 0, D3DTEXF_NONE))) || FAILED(d3d->StretchRect(s.whole ? s.whole : frame.target, 0, s.scene.surface, 0, D3DTEXF_NONE)) ||
        FAILED(d3d->StretchRect(s.scene.surface, 0, s.soft[0].surface, 0, D3DTEXF_LINEAR)))
        return;
    soften(s);
    scenedepth::Bracket bracket(frame);
    paintPicture(s, g_look, s.scene.texture, frame.target, bracket);
}

// A camera of the level or of a vehicle: SecondView.cpp has drawn its picture without samples, outside of the scene of the player.
bool turnSecond(const VisionLook& look, const float* eye, const float* clip, IDirect3DTexture9* from, IDirect3DSurface9* fromSurface, IDirect3DSurface9* depth, IDirect3DSurface9* to)
{
    State&                  s = g_second;
    IDirect3DDevice9* const d3d = device();
    D3DSURFACE_DESC         desc;
    if (!from || !fromSurface || !depth || !to || FAILED(fromSurface->GetDesc(&desc)) || !ready(s, desc) ||
        FAILED(d3d->StretchRect(fromSurface, 0, s.soft[0].surface, 0, D3DTEXF_LINEAR)) || FAILED(d3d->BeginScene()))
        return false;
    s.drawn = false;
    soften(s);                                                  // before the bracket: its own one ends with the depth of the player's picture, which has another size
    scenedepth::Frame frame = scenedepth::Frame();
    frame.target = stateManagerGetRenderTarget(0);
    {
        scenedepth::Bracket bracket(frame);
        if (shows(look.kind))
        {
            bracket.select(s.heat.surface);
            stateManagerSetDepthStencilSurface(depth);
            paintHeat(s, look, eye, clip);
            stateManagerSetDepthStencilSurface(0);
        }
        paintPicture(s, look, from, to, bracket);
    }
    d3d->EndScene();
    return true;
}

} // namespace visions
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
