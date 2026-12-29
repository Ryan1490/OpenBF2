// [CHOSEN, not recovered] See RendMisc/FeelLook.h, docs/stun.md and docs/suppression.md. The finished world once more, out of focus, twice and with what the last pictures have left in it; and
// how far the weapon has been thrown, which is put into what it is drawn with. Everything here is made when something first asks for it.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"
#include "Feel.h"
#include "../Core/EventManager.h"
#include "../Game/IEventListener.h"      // EventCategory
#include "../RendMisc/FeelLook.h"
#include "../RendMisc/IRenderView.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>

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

namespace feels {
namespace {

struct State
{
    IDirect3DSurface9*  whole = 0;                              // of the picture without samples
    scenedepth::Picture scene = scenedepth::Picture(), soft[2] = {}, kept[2] = {};
    D3DSURFACE_DESC     made = D3DSURFACE_DESC();
    bool                failed = false, before = false;         // before: the last picture is there
    int                 now = 0;                                // of the two that are kept
};
State              g_state;
scenedepth::Screen g_shader("shaders/openbf2_feel"), g_soft("shaders/openbf2_hud");
FeelLook           g_look;

IDirect3DDevice9* device() { return static_cast<RendDX9Base*>(g_rendererBase)->device; }

void release(State& s)
{
    if (s.whole)
        s.whole->Release();
    scenedepth::Picture* const all[] = { &s.scene, &s.soft[0], &s.soft[1], &s.kept[0], &s.kept[1] };
    for (scenedepth::Picture* one : all)
        scenedepth::drop(*one);
    s = State();
}

class Lost final : public DeviceLostResetListener
{
public:
    void onDeviceLost() override
    {
        release(g_state);
        g_shader.release();
        g_soft.release();
    }
    void onDeviceReset() override {}
    void onDeviceDestroy() override { onDeviceLost(); }
} s_lost;

// Whoever loses the card gives all of it back, also when nothing has been drawn yet.
bool shaders()
{
    static bool s_listens = false;
    if (!s_listens)
    {
        s_listens = true;
        registerDeviceLostResetListener(&s_lost, 1);
    }
    const bool own = g_shader.ready(), soft = g_soft.ready();
    return own && soft;
}

bool ready(State& s, const D3DSURFACE_DESC& target)
{
    if (s.made.Width == target.Width && s.made.Height == target.Height && s.made.Format == target.Format && s.made.MultiSampleType == target.MultiSampleType &&
        s.made.MultiSampleQuality == target.MultiSampleQuality)
        return !s.failed && shaders();
    release(s);
    s.made = target;
    const unsigned int wide = std::max(1u, target.Width / 4), high = std::max(1u, target.Height / 4);
    const D3DFORMAT    format = target.Format == D3DFMT_X8R8G8B8 ? D3DFMT_A8R8G8B8 : target.Format;
    s.failed = !shaders() ||
               (target.MultiSampleType != D3DMULTISAMPLE_NONE && FAILED(device()->CreateRenderTarget(target.Width, target.Height, target.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &s.whole, 0))) ||
               !scenedepth::make(s.scene, target.Width, target.Height, D3DUSAGE_RENDERTARGET, format) || !scenedepth::make(s.kept[0], target.Width, target.Height, D3DUSAGE_RENDERTARGET, format) ||
               !scenedepth::make(s.kept[1], target.Width, target.Height, D3DUSAGE_RENDERTARGET, format) || !scenedepth::make(s.soft[0], wide, high, D3DUSAGE_RENDERTARGET, format) ||
               !scenedepth::make(s.soft[1], wide, high, D3DUSAGE_RENDERTARGET, format);
    if (s.failed)
    {
        ::renddx9abi::logf("Feel: no room for its pictures or no shader; a bomb and rounds that pass change nothing of what is seen");
        release(s);
        s.made = target;
        s.failed = true;
    }
    return !s.failed;
}

void soften(State& s, scenedepth::Bracket& bracket)
{
    ID3DXEffect* const raw = g_soft.raw();
    const float        x = 1.0f / std::max(1u, s.made.Width / 4), y = 1.0f / std::max(1u, s.made.Height / 4);
    g_soft.give4("HudSize", x, y, static_cast<float>(s.made.Width) / std::max(1u, s.made.Height), 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        const bool  down = (i & 1) != 0;
        const float wide = i < 2 ? 1.0f : 2.0f;
        raw->SetTexture("HudPicture", s.soft[down].texture);
        g_soft.give4("HudStep", down ? 0.0f : wide * x, down ? wide * y : 0.0f, 0.0f, 0.0f);
        bracket.select(s.soft[!down].surface);
        g_soft.pass("HudSoft");
        raw->SetTexture("HudPicture", 0);
    }
}

} // anonymous namespace

// Once in each picture, before anything of it is drawn.
void ask()
{
    g_look = FeelLook();
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kFeelEvent, &g_look, 0.0f);
    if (!g_look.covers())
        g_state.before = false;
    if (g_look.awaited)
        shaders();
}

// Over the finished world, before the HUD.
void drawFeel()
{
    if (!g_look.covers())
        return;
    geom::quadDrawerFlush(geom::g_QuadDrawer);
    State&            s = g_state;
    scenedepth::Frame frame = scenedepth::Frame();
    frame.target = stateManagerGetRenderTarget(0);
    if (!frame.target || FAILED(frame.target->GetDesc(&frame.picture)) || !ready(s, frame.picture))
        return;
    IDirect3DDevice9* const d3d = device();
    if ((s.whole && FAILED(d3d->StretchRect(frame.target, 0, s.whole, 0, D3DTEXF_NONE))) || FAILED(d3d->StretchRect(s.whole ? s.whole : frame.target, 0, s.scene.surface, 0, D3DTEXF_NONE)) ||
        FAILED(d3d->StretchRect(s.scene.surface, 0, s.soft[0].surface, 0, D3DTEXF_LINEAR)))
        return;
    ID3DXEffect* const  raw = g_shader.raw();
    scenedepth::Bracket bracket(frame);
    soften(s, bracket);
    // The same at 30 pictures a second as at 144: after the time of the trail a twentieth is left.
    const float stays = s.before && g_look.trail > 0.001f ? std::exp(-3.0f * std::max(0.0f, g_look.seconds) / g_look.trail) : 0.0f;
    const float shape = static_cast<float>(s.made.Width) / std::max(1u, s.made.Height);
    // Pressed alone leaves nothing behind and does not dazzle: one picture less to fill.
    const bool  atOnce = !(g_look.trail > 0.001f) && !(g_look.flash > 0.0f);
    const int   last = s.now;
    s.now ^= 1;
    g_shader.give4("FeelSize", 1.0f / s.made.Width, 1.0f / s.made.Height, shape, 0.0f);
    g_shader.give4("FeelStun", stays, g_look.blur, g_look.twice, g_look.grey);
    g_shader.give4("FeelFear", g_look.tunnel, g_look.flash, g_look.dark, g_look.black);
    raw->SetTexture("FeelPicture", s.scene.texture);
    raw->SetTexture("FeelBlurred", s.soft[0].texture);
    raw->SetTexture("FeelBefore", s.before ? s.kept[last].texture : s.scene.texture);
    bracket.select(atOnce ? frame.target : s.kept[s.now].surface);
    g_shader.pass("FeelMix");
    raw->SetTexture("FeelBefore", 0);
    raw->SetTexture("FeelBlurred", 0);
    s.before = !atOnce;
    if (atOnce)
    {
        raw->SetTexture("FeelPicture", 0);
        return;
    }
    raw->SetTexture("FeelPicture", s.kept[s.now].texture);
    bracket.select(frame.target);
    g_shader.pass("FeelShow");
    raw->SetTexture("FeelPicture", 0);
}

// From the world onto the screen, for what is seen in first person: rows, and the place on the screen comes out divided by the fourth.
void throwWeapon(float clip[16])
{
    if (!g_look.moves())
        return;
    const float turn = g_look.roll * 0.017453293f, c = std::cos(turn), s = std::sin(turn);
    IRenderView* const view = rendererGetRenderView();
    const float shape = view && view->getAspect() > 0.01f ? 1.0f / view->getAspect() : 1.7777778f;     // width by height
    // Around a place below the picture, where his shoulder is.
    const float pivot = -1.2f;
    for (int row = 0; row < 4; ++row)
    {
        float* const m = clip + 4 * row;
        const float  x = m[0] * shape, y = m[1] - pivot * m[3], w = m[3];
        m[0] = (c * x - s * y) / shape + 2.0f * g_look.across * w;
        m[1] = s * x + c * y + pivot * w + 2.0f * g_look.up * w;
    }
}

} // namespace feels
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
