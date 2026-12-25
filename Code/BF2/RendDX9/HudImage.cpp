// [CHOSEN, not recovered] See GeomMisc/MenuRend/HudImage.h. The pictures here are made when something first asks for them: a HUD without such a line has none.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"
#include "../GeomMisc/MenuRend/HudImage.h"
#include "../RendMisc/ShownThing.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace dx9rend { extern void* g_rendererBase; }
namespace geom {

extern IBase* g_QuadDrawer;
extern unsigned int g_nametagsHidden;                           // NametagManager.cpp
void quadDrawerFlush(void* drawer);                             // QuadDrawer.cpp

namespace {

using dx9rend::scenedepth::Picture;

struct State
{
    IDirect3DSurface9* whole;                                   // without samples, for a target that has them
    Picture            scene, soft[2];                          // the world, and a quarter as wide and high
    Picture            hud, light[2];                           // the HUD, likewise
    D3DSURFACE_DESC    made;                                    // the target all this is for
    bool               failed, softened;
};
State                       g_state;
dx9rend::scenedepth::Screen g_screen("shaders/openbf2_hud");
IDirect3DSurface9*          g_target = 0;                       // of the world, while the HUD goes onto its own picture
D3DVIEWPORT9                g_viewport;

IDirect3DDevice9* device() { return static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device; }

void release()
{
    State& s = g_state;
    if (s.whole)
        s.whole->Release();
    s.whole = 0;
    Picture* const all[] = { &s.scene, &s.soft[0], &s.soft[1], &s.hud, &s.light[0], &s.light[1] };
    for (Picture* one : all)
        dx9rend::scenedepth::drop(*one);
    s.made = D3DSURFACE_DESC();
    s.failed = s.softened = false;
}

// The device takes nothing of the default pool with it.
class Lost final : public dx9rend::DeviceLostResetListener
{
public:
    void onDeviceLost() override { release(); g_screen.release(); }
    void onDeviceReset() override {}
    void onDeviceDestroy() override { onDeviceLost(); }
} s_lost;

bool ready(const D3DSURFACE_DESC& target)
{
    static bool s_listens = false;
    if (!s_listens)
    {
        s_listens = true;
        dx9rend::registerDeviceLostResetListener(&s_lost, 1);
    }
    State& s = g_state;
    if (s.made.Width == target.Width && s.made.Height == target.Height && s.made.Format == target.Format && s.made.MultiSampleType == target.MultiSampleType)
        return !s.failed && g_screen.ready();
    release();
    s.made = target;
    const unsigned int wide = std::max(1u, target.Width / 4), high = std::max(1u, target.Height / 4);
    const D3DFORMAT    format = target.Format == D3DFMT_X8R8G8B8 ? D3DFMT_A8R8G8B8 : target.Format;
    s.failed = !g_screen.ready() ||
               (target.MultiSampleType != D3DMULTISAMPLE_NONE && FAILED(device()->CreateRenderTarget(target.Width, target.Height, target.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &s.whole, 0))) ||
               !make(s.scene, target.Width, target.Height, D3DUSAGE_RENDERTARGET, format) || !make(s.soft[0], wide, high, D3DUSAGE_RENDERTARGET, format) ||
               !make(s.soft[1], wide, high, D3DUSAGE_RENDERTARGET, format);
    if (s.failed)
    {
        ::renddx9abi::logf("HudImage: no room for the pictures or no shader; not drawn");
        const D3DSURFACE_DESC tried = s.made;
        release();
        s.made = tried;
        s.failed = true;
    }
    return !s.failed;
}

// What is drawn now, its target known.
struct Now
{
    IDirect3DSurface9*         target;
    dx9rend::scenedepth::Frame frame;
    bool                       there;

    Now() : target(dx9rend::stateManagerGetRenderTarget(0)), frame(), there(false)
    {
        quadDrawerFlush(g_QuadDrawer);
        frame.target = target;
        there = target && SUCCEEDED(target->GetDesc(&frame.picture)) && ready(frame.picture);
    }
};

void size(float x, float y, float time)
{
    const D3DSURFACE_DESC& made = g_state.made;
    g_screen.give4("HudSize", x, y, static_cast<float>(made.Width) / std::max(1u, made.Height), time - std::floor(time / 600.0f) * 600.0f);
}

void giveFeed(const Feed& look, float shape, float lines)
{
    const float now = look.time - std::floor(look.time / 61.0f) * 61.0f;         // once more a number from 0 to 1 for each picture; the hundredths of a second do for it
    g_screen.give4("HudLens", look.lens, shape * 0.62f, look.fringe, look.corners);
    g_screen.give4("HudFilm", look.grey, look.grain, look.lines, look.light);
    g_screen.give4("HudClock", now * 7.13f - std::floor(now * 7.13f), now * 3.71f - std::floor(now * 3.71f), lines, look.torn);
    g_screen.give("HudTint", look.tint);
}

// `pictures[0]` is there already, small; twice over it, across and down.
void soften(dx9rend::scenedepth::Bracket& scene, Picture (&pictures)[2])
{
    ID3DXEffect* const raw = g_screen.raw();
    const float        x = 1.0f / std::max(1u, g_state.made.Width / 4), y = 1.0f / std::max(1u, g_state.made.Height / 4);
    size(x, y, 0.0f);
    const int times = g_state.made.Height > 1200 ? 3 : 2;
    for (int i = 0; i < 2 * times; ++i)
    {
        const bool down = (i & 1) != 0;
        raw->SetTexture("HudPicture", pictures[down].texture);
        g_screen.give4("HudStep", down ? 0.0f : x, down ? y : 0.0f, 0.0f, 0.0f);
        scene.select(pictures[!down].surface);
        g_screen.pass("HudSoft");
        raw->SetTexture("HudPicture", 0);
    }
}

bool copyScene(const Now& now, bool soft)
{
    State&                   s = g_state;
    IDirect3DDevice9* const  d3d = device();
    if (s.whole && FAILED(d3d->StretchRect(now.target, 0, s.whole, 0, D3DTEXF_NONE)))
        return false;
    if (FAILED(d3d->StretchRect(s.whole ? s.whole : now.target, 0, s.scene.surface, 0, D3DTEXF_NONE)))
        return false;
    if (!soft)
        return true;
    if (FAILED(d3d->StretchRect(s.scene.surface, 0, s.soft[0].surface, 0, D3DTEXF_LINEAR)))
        return false;
    dx9rend::scenedepth::Bracket scene(now.frame);
    soften(scene, s.soft);
    return true;
}

bool scene(const HudScene& look)
{
    if (!look.any())
        return false;
    const Now now;
    if (!now.there || !copyScene(now, true))
        return false;
    dx9rend::scenedepth::Bracket bracket(now.frame);
    ID3DXEffect* const           raw = g_screen.raw();
    size(1.0f / g_state.made.Width, 1.0f / g_state.made.Height, look.time);
    g_screen.give4("HudBlow", look.blur, look.grey, look.heat, look.dark);
    g_screen.give("HudTint", look.tint);
    g_screen.give4("HudVisor", look.drops, look.dust, 0.0f, 0.0f);
    raw->SetTexture("HudPicture", g_state.scene.texture);
    raw->SetTexture("HudBlurred", g_state.soft[0].texture);
    bracket.select(now.target);
    g_screen.pass(look.drops > 0.002f || look.dust > 0.002f ? "HudWetScene" : "HudScene");
    raw->SetTexture("HudPicture", 0);
    raw->SetTexture("HudBlurred", 0);
    return true;
}

// What a camera shows: the page of the commander (RendDX9Draw.cpp) lies over the world as one sees it from there.
bool feed(const Feed& look)
{
    const Now now;
    if (!now.there || !copyScene(now, false))
        return false;
    dx9rend::scenedepth::Bracket bracket(now.frame);
    ID3DXEffect* const           raw = g_screen.raw();
    size(1.0f / g_state.made.Width, 1.0f / g_state.made.Height, look.time);
    giveFeed(look, static_cast<float>(g_state.made.Width) / std::max(1u, g_state.made.Height), g_state.made.Height / 4.0f);
    raw->SetTexture("HudPicture", g_state.scene.texture);
    bracket.select(now.target);
    g_screen.pass("HudFeed");
    raw->SetTexture("HudPicture", 0);
    return true;
}

bool plates(const HudPlate* all, int count)
{
    if (!all || count <= 0)
        return false;
    const Now now;
    if (!now.there || !copyScene(now, true))
        return false;
    dx9rend::scenedepth::Bracket bracket(now.frame);
    ID3DXEffect* const           raw = g_screen.raw();
    size(1.0f / g_state.made.Width, 1.0f / g_state.made.Height, 0.0f);
    raw->SetTexture("HudPicture", g_state.scene.texture);
    raw->SetTexture("HudBlurred", g_state.soft[0].texture);
    bracket.select(now.target);
    for (int i = 0; i < count; ++i)
    {
        const HudPlate& one = all[i];
        if (one.right <= one.left || one.foot <= one.top || one.strong <= 0.0f)
            continue;
        g_screen.give4("HudPlace", one.left, one.top, one.right, one.foot);
        g_screen.give4("HudShape", std::max(0.0f, std::min(one.radius, 0.5f * (one.foot - one.top))), one.strong, one.dark * one.strong, one.border);
        g_screen.give4("HudTint", one.tint[0], one.tint[1], one.tint[2], 1.0f);
        g_screen.pass("HudPlate");
    }
    raw->SetTexture("HudPicture", 0);
    raw->SetTexture("HudBlurred", 0);
    return true;
}

bool begin()
{
    if (g_target)
        return false;
    const Now now;
    State&    s = g_state;
    if (!now.there)
        return false;
    if (!s.hud.surface)
    {
        const unsigned int wide = std::max(1u, s.made.Width / 4), high = std::max(1u, s.made.Height / 4);
        if (!make(s.hud, s.made.Width, s.made.Height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8) || !make(s.light[0], wide, high, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8) ||
            !make(s.light[1], wide, high, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8))
        {
            release();
            s.made = now.frame.picture;
            s.failed = true;
            return false;
        }
    }
    g_target = now.target;
    g_target->AddRef();
    device()->GetViewport(&g_viewport);
    dx9rend::stateManagerSetRenderTarget(0, s.hud.surface);
    dx9rend::stateManagerSetDepthStencilSurface(0);
    dx9rend::stateManagerPreDrawApply();
    IDirect3DDevice9* const d3d = device();
    d3d->Clear(0, 0, D3DCLEAR_TARGET, 0x00000000u, 1.0f, 0);
    // The alpha is how much of the world is covered: it adds up by itself (QuadDrawer.cpp, flush, says so for light that is added).
    d3d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
    d3d->SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
    d3d->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
    d3d->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);
    d3d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    return true;
}

void end(const HudLook& look)
{
    if (!g_target)
        return;
    quadDrawerFlush(g_QuadDrawer);
    IDirect3DDevice9* const d3d = device();
    d3d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    dx9rend::stateManagerSetDepthStencilSurface(dx9rend::rendererDepthStencilSurface());
    dx9rend::stateManagerSetRenderTarget(0, g_target);
    dx9rend::stateManagerPreDrawApply();
    d3d->SetViewport(&g_viewport);
    dx9rend::scenedepth::Frame frame = dx9rend::scenedepth::Frame();
    frame.target = g_target;
    {
        State&                       s = g_state;
        dx9rend::scenedepth::Bracket bracket(frame);
        ID3DXEffect* const           raw = g_screen.raw();
        if (look.glow > 0.002f || look.shadow > 0.002f)
        {
            d3d->StretchRect(s.hud.surface, 0, s.light[0].surface, 0, D3DTEXF_LINEAR);
            soften(bracket, s.light);
        }
        size(1.0f / s.made.Width, 1.0f / s.made.Height, look.time);
        g_screen.give4("HudGlass", look.curve, look.glow, look.fringe, look.shadow);
        raw->SetTexture("HudPicture", s.hud.texture);
        raw->SetTexture("HudBlurred", s.light[0].texture);
        bracket.select(g_target);
        g_screen.pass("HudLook");
        raw->SetTexture("HudPicture", 0);
        raw->SetTexture("HudBlurred", 0);
    }
    g_target->Release();
    g_target = 0;
}

void hide(unsigned int signs) { g_nametagsHidden = signs; }

const HudImage g_image = { &scene, &plates, &begin, &end, &hide };

} // anonymous namespace

const HudImage* hudImage() { return &g_image; }
bool            hudImageFeed(const Feed& look) { return feed(look); }

// The same of a small picture: a second view (SecondView.cpp), outside of the scene of the player.
bool hudImageFilm(IDirect3DTexture9* from, IDirect3DSurface9* to, const Feed& look, int width, int height)
{
    if (!from || !to || !g_screen.ready() || FAILED(device()->BeginScene()))
        return false;
    dx9rend::scenedepth::Frame frame = dx9rend::scenedepth::Frame();
    frame.target = dx9rend::stateManagerGetRenderTarget(0);
    {
        dx9rend::scenedepth::Bracket bracket(frame);
        g_screen.give4("HudSize", 1.0f / width, 1.0f / height, static_cast<float>(width) / height, 0.0f);
        giveFeed(look, static_cast<float>(width) / height, height / 3.0f);
        g_screen.raw()->SetTexture("HudPicture", from);
        bracket.select(to);
        g_screen.pass("HudFeed");
        g_screen.raw()->SetTexture("HudPicture", 0);
    }
    device()->EndScene();
    return true;
}

// Of a batch of quads that is drawn now: light that is added covers nothing.
void hudImageBlends(unsigned int destination)
{
    if (!g_target)
        return;
    IDirect3DDevice9* const d3d = device();
    const bool              adds = destination == D3DBLEND_ONE;
    d3d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
    d3d->SetRenderState(D3DRS_SRCBLENDALPHA, adds ? D3DBLEND_ZERO : D3DBLEND_ONE);
    d3d->SetRenderState(D3DRS_DESTBLENDALPHA, adds ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
