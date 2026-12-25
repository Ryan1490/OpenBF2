// [CHOSEN, not recovered] See RendMisc/SecondView.h. The second view and the screens in the world: the pictures are the game's, the depth and what lies between are made when
// something is first asked for.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"
#include "Texture.h"
#include "../Core/EventManager.h"
#include "../Game/IEventListener.h"      // EventCategory
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/SecondView.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {
class MemeTexture;
void* memeTextureEngineTexture(const MemeTexture* texture);
bool  hudImageFilm(IDirect3DTexture9* from, IDirect3DSurface9* to, const Feed& look, int width, int height);              // HudImage.cpp
}
namespace dx9rend {

extern void* g_rendererBase;
bool rendererDrawSecond(const SecondView& wanted, IDirect3DSurface9* target, IDirect3DSurface9* depth, float* clip);         // BF2Render.cpp
namespace visions
{
// Vision.cpp: a finished small picture as somebody sees it at night or by warmth, with the depth that it was drawn with.
bool turnSecond(const VisionLook& look, const float* eye, const float* clip, IDirect3DTexture9* from, IDirect3DSurface9* fromSurface, IDirect3DSurface9* depth, IDirect3DSurface9* to);
}

namespace secondview {
namespace {

IDirect3DSurface9*  g_depth = 0;
int                 g_deep = 0, g_high = 0;
scenedepth::Picture g_raw = {};                 // the view before the lens
scenedepth::Picture g_seen = {};                // and at night or by warmth, before it too
int                 g_rawWide = 0, g_rawHigh = 0;
bool                g_failed = false;
scenedepth::Screen  g_shader("shaders/openbf2_hud");

IDirect3DDevice9* device() { return static_cast<RendDX9Base*>(g_rendererBase)->device; }

void release()
{
    if (g_depth)
        g_depth->Release();
    g_depth = 0;
    g_deep = g_high = 0;
    scenedepth::drop(g_raw);
    scenedepth::drop(g_seen);
    g_rawWide = g_rawHigh = 0;
    g_failed = false;
    g_shader.release();
}

class Lost final : public DeviceLostResetListener
{
public:
    void onDeviceLost() override { release(); }
    void onDeviceReset() override {}
    void onDeviceDestroy() override { release(); }
} s_lost;

bool ready(int width, int height, bool raw)
{
    static bool s_listens = false;
    if (!s_listens)
    {
        s_listens = true;
        registerDeviceLostResetListener(&s_lost, 1);
    }
    if (g_failed)
        return false;
    if (g_deep < width || g_high < height)
    {
        if (g_depth)
            g_depth->Release();
        g_depth = 0;
        g_deep = g_deep > width ? g_deep : width;
        g_high = g_high > height ? g_high : height;
        if (FAILED(device()->CreateDepthStencilSurface(g_deep, g_high, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &g_depth, 0)))
            return g_failed = true, false;
    }
    if (raw && (g_rawWide != width || g_rawHigh != height))
    {
        scenedepth::drop(g_raw);
        scenedepth::drop(g_seen);
        if (!scenedepth::make(g_raw, width, height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8) || !scenedepth::make(g_seen, width, height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8))
            return g_failed = true, false;
        g_rawWide = width;
        g_rawHigh = height;
    }
    return true;
}

EngineTexture* textureOf(geom::IMemeTexture* picture)
{
    EngineTexture* const own = picture ? static_cast<EngineTexture*>(geom::memeTextureEngineTexture(static_cast<const geom::MemeTexture*>(static_cast<const void*>(picture)))) : 0;
    return own && own->baseTexture ? own : 0;
}

} // anonymous namespace

void drawDue()
{
    SecondView wanted;
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kSecondViewEvent, &wanted, 0.0f);
    EngineTexture* const own = textureOf(wanted.onto);
    const bool turns = wanted.sees.kind > 0, raw = wanted.looks || turns;
    if (!own || wanted.width < 16 || wanted.height < 16 || wanted.width > 2048 || wanted.height > 2048 || !ready(wanted.width, wanted.height, raw))
        return;
    IDirect3DSurface9* const surface = textureGetLevelSurface(own, 0, 0x7FFFFFFFu);
    if (!surface)
        return;
    stateManagerUnbindTexture(own->baseTexture);
    float clip[16];
    if (rendererDrawSecond(wanted, raw ? g_raw.surface : surface, g_depth, clip) && raw)
    {
        const scenedepth::Picture* const now = turns && visions::turnSecond(wanted.sees, wanted.place, clip, g_raw.texture, g_raw.surface, g_depth, g_seen.surface) ? &g_seen : &g_raw;
        if (!wanted.looks || !geom::hudImageFilm(now->texture, surface, wanted.look, wanted.width, wanted.height))
            device()->StretchRect(now->surface, 0, surface, 0, D3DTEXF_NONE);
    }
    surface->Release();
}

// Between the solid world and all that one sees through, so that smoke goes before a screen.
void drawScreens()
{
    WorldScreens screens;
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kWorldScreensEvent, &screens, 0.0f);
    if (!screens.all || screens.count <= 0 || !g_shader.ready())
        return;
    IRenderView* const view = rendererGetRenderView();
    const float* const camera = view->getViewMatrixPtr()->m;
    const float* const clip = view->getViewProjectionMatrixPtr()->m;
    ID3DXEffect* const raw = g_shader.raw();
    const float        now = screens.time - std::floor(screens.time / 61.0f) * 61.0f;
    stateManagerPush();
    static const char* const rows[4] = { "HudClip0", "HudClip1", "HudClip2", "HudClip3" };
    static const char* const corners[4] = { "HudCorner0", "HudCorner1", "HudCorner2", "HudCorner3" };
    for (int i = 0; i < 4; ++i)
        g_shader.give(rows[i], clip + 4 * i);
    g_shader.give("fogColor", raShaderConstantsAt(0xBC));
    g_shader.give("fogRange", raShaderConstantsAt(0xA8));
    g_shader.give4("HudSize", 0.0f, 0.0f, 1.0f, now);
    for (int i = 0; i < screens.count; ++i)
    {
        const WorldScreen&   one = screens.all[i];
        EngineTexture* const own = textureOf(one.picture);
        if (!own && one.noise <= 0.0f)
            continue;                                           // it is dark: what the model has there is seen
        for (int k = 0; k < 4; ++k)
            g_shader.give4(corners[k], one.corners[k][0], one.corners[k][1], one.corners[k][2], 0.0f);
        g_shader.give4("HudEye", camera[12], camera[13], camera[14], own ? 1.0f : 0.0f);
        g_shader.give4("HudSignal", one.light, one.noise, one.torn, 1.0f);
        const float first = now * 7.13f + 0.37f * i, second = now * 3.71f + 0.61f * i;
        g_shader.give4("HudClock", first - std::floor(first), second - std::floor(second), 96.0f, one.torn);
        raw->SetTexture("HudPicture", own ? own->baseTexture : 0);
        g_shader.pass("HudDisplay");
        raw->SetTexture("HudPicture", 0);
    }
    stateManagerPop();
    flushRenderTargetsSeam();
}

} // namespace secondview
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
