// [CHOSEN, not recovered] See TracerLights.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "TracerLights.h"
#include "SceneDepth.h"
#include "SmokeVolumes.h"

#include "RendDX9Base.h"

#include "../Core/EventManager.h"
#include "../Geom/Weather/WeatherFx.h"
#include "../Geom/XpLightManager.h"
#include "../Math/Vec3.h"
#include "../RendMisc/IRenderView.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace geom { extern LightManager* g_LightManager; }          // ModuleGeom.cpp
namespace dx9rend {
namespace tracerlights {

namespace {

scenedepth::Screen g_screen("shaders/openbf2_tracers");
TracersAsk         g_ask;
void*              g_corners = 0;       // the vertex declaration

// The glow of all of them, small: openbf2_tracers.fx.
struct Small
{
    scenedepth::Picture picture;
    unsigned int        across, high, ofAcross, ofHigh;         // its size, that of the picture it is for
    bool                failed;
};
Small g_small = {};

bool smallReady(const D3DSURFACE_DESC& target)
{
    if (g_small.failed || (g_small.picture.surface && g_small.ofAcross == target.Width && g_small.ofHigh == target.Height))
        return !g_small.failed;
    const unsigned int part = (std::max)((target.Height + 180) / 360, 2u);
    scenedepth::drop(g_small.picture);
    g_small.ofAcross = target.Width;
    g_small.ofHigh = target.Height;
    g_small.across = (target.Width + part - 1) / part;
    g_small.high = (target.Height + part - 1) / part;
    g_small.failed = !scenedepth::make(g_small.picture, g_small.across, g_small.high, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F);
    if (g_small.failed)
        ::renddx9abi::logf("Tracers: no room for the picture of their glow (%ux%u); they are drawn without it", g_small.across, g_small.high);
    return !g_small.failed;
}

struct Corner { float tail[4], head[4], light[4], at[4], glow[4]; };            // TracerIn of openbf2_tracers.fx

const float kNear = 0.08f;              // metres deep: what is nearer to the eye than that is left out

bool ready()
{
    if (!g_screen.ready())
        return false;
    if (!g_corners)
    {
        const D3DVERTEXELEMENT9 corner[] = {
            { 0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
            { 0, 16, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
            { 0, 32, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 },
            { 0, 48, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 2 },
            { 0, 64, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 3 }, D3DDECL_END() };
        g_corners = vertexDeclarationCreate(corner);
    }
    return g_corners != 0;
}

// Into the space of the eye. False: all of it is behind, or beside the picture.
bool seen(const float* last, const float* first, float core, float halo, float spills, const scenedepth::Frame& frame, float (&tail)[4], float (&head)[4])
{
    const float* const c = frame.camera;
    const float* const ends[2] = { last, first };
    float* const       to[2] = { tail, head };
    for (int i = 0; i < 2; ++i)
    {
        const float x = ends[i][0] - c[12], y = ends[i][1] - c[13], z = ends[i][2] - c[14];
        for (int row = 0; row < 3; ++row) to[i][row] = x * c[row * 4] + y * c[row * 4 + 1] + z * c[row * 4 + 2];
    }
    if (tail[2] < kNear && head[2] < kNear)
        return false;
    if (tail[2] < kNear || head[2] < kNear)
    {
        float* const out = tail[2] < kNear ? tail : head;
        const float* const in = tail[2] < kNear ? head : tail;
        const float share = (kNear - out[2]) / (in[2] - out[2]);
        for (int k = 0; k < 3; ++k) out[k] += (in[k] - out[k]) * share;
    }
    for (int k = 0; k < 2; ++k)                         // beyond one edge with both ends
    {
        const float edge = k ? frame.up : frame.across, wide = 1.5f * halo + (std::max)(0.02f, spills) * std::fabs(tail[2]);
        if ((tail[k] - wide > edge * tail[2] && head[k] - wide > edge * head[2]) || (-tail[k] - wide > edge * tail[2] && -head[k] - wide > edge * head[2]))
            return false;
    }
    tail[3] = core;
    head[3] = halo;
    return true;
}

// How far its glow is seen about it, metres one metre away: openbf2_tracers.fx, Spills. More for a thick one that is near.
float spillsOf(const TracerView& view, const scenedepth::Frame& frame, float day)
{
    const float full = (std::max)(view.colour[0], (std::max)(view.colour[1], view.colour[2]));
    float       nearest = 1.0e9f;
    for (int end = 0; end < 2; ++end)
    {
        const float* const at = end ? view.head : view.tail;
        const float x = at[0] - frame.camera[12], y = at[1] - frame.camera[13], z = at[2] - frame.camera[14];
        nearest = (std::min)(nearest, std::sqrt(x * x + y * y + z * z));
    }
    const float high = 2.0f * frame.up, slim = std::pow((std::min)((std::max)(view.core / ((std::max)(nearest, 0.01f) * high * 0.0011f), 0.12f), 1.6f), 0.55f);
    const float shines = 400.0f * view.glow * full * slim * (1.0f + 0.7f * day), wide = 0.0675f * view.glowSize;
    return high * (std::min)((std::max)(wide * std::log((std::max)(0.128f * shines, 1.0f)), 0.34f * wide * std::log((std::max)(0.21f * shines, 1.0f))), 0.4f);
}

// What of the picture the glows can be in, from -1 to 1.
struct Part { float left, low, right, high; };
void widen(Part& part, const float (&tail)[4], const float (&head)[4], float spills, const scenedepth::Frame& frame)
{
    for (int end = 0; end < 2; ++end)
    {
        const float* const at = end ? head : tail;
        const float x = at[0] / at[2], y = at[1] / at[2], reach = 1.5f * spills;                // the corners stand out by a half more
        part.left = (std::min)(part.left, (x - reach) / frame.across);
        part.right = (std::max)(part.right, (x + reach) / frame.across);
        part.low = (std::min)(part.low, (y - reach) / frame.up);
        part.high = (std::max)(part.high, (y + reach) / frame.up);
    }
}

} // anonymous namespace

const TracersAsk& now() { return g_ask; }

void ask()
{
    g_ask = TracersAsk();
    g_ask.draws = ready();
    if (eventManager)
        eventManager->postEvent(static_cast<EventCategory>(11), kTracersEvent, &g_ask, 0.0f);
    if (g_ask.size != sizeof(TracerView) || !g_ask.draws) { g_ask.count = g_ask.threads = 0; g_ask.views = 0; }      // the game is another build
}

void draw()
{
    if (!g_ask.count && !g_ask.threads)
        return;
    scenedepth::Frame frame;
    if (!scenedepth::viewNow(frame) || !ready())
        return;
    static const float kAt[6][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
    static std::vector<Corner> corners;
    corners.clear();
    // The threads of smoke first: what burns shines before them.
    for (int i = 0; i < g_ask.threads; ++i)
    {
        const TracerSmoke& one = g_ask.smokes[i];
        float tail[4], head[4];
        if (!seen(one.old, one.young, one.thin, one.wide, 0.0f, frame, tail, head))
            continue;
        const Vec3 middle = { 0.5f * (one.old[0] + one.young[0]), 0.5f * (one.old[1] + one.young[1]), 0.5f * (one.old[2] + one.young[2]) };
        const float clear = geom::weatherfx::throughMist(middle) * smokevolumes::through(middle);
        for (const float (&at)[2] : kAt)
        {
            const Corner corner = { { tail[0], tail[1], tail[2], tail[3] }, { head[0], head[1], head[2], head[3] }, { one.ages[0], one.ages[1], one.covers * clear, 0.0f }, { at[0], at[1], 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
            corners.push_back(corner);
        }
    }
    const std::size_t threads = corners.size();
    // 0 in the night, 1 in the middle of the day.
    Vec3  light = { 0.0f, 0.0f, 0.0f };
    float day = 0.0f;
    if (geom::g_LightManager)
    {
        const Vec3& sun = geom::g_LightManager->getEffectSunColor();
        const Vec3& shade = geom::g_LightManager->getEffectShadowColor();
        light = Vec3{ 0.4f * (sun.x + shade.x), 0.4f * (sun.y + shade.y), 0.4f * (sun.z + shade.z) };
        day = (std::min)((std::max)(((std::max)(light.x, (std::max)(light.y, light.z)) - 0.2f) / 0.6f, 0.0f), 1.0f);
    }
    // The first look at the depth of a picture of another size lets the effects of all passes go, this one too.
    const bool reads = scenedepth::readNow(frame);
    if (!ready())
        return;
    const bool glows = reads && smallReady(frame.picture);
    Part part = { 1.0f, 1.0f, -1.0f, -1.0f };
    for (int i = 0; i < g_ask.count; ++i)
    {
        const TracerView& view = g_ask.views[i];
        float tail[4], head[4];
        // Only where one can look what stands before it: elsewhere the ground would cut the glow in half.
        const float spills = glows && view.glow > 0.0f ? spillsOf(view, frame, day) : 0.0f;
        if (!seen(view.tail, view.head, view.core, view.halo, spills, frame, tail, head))
            continue;
        const Vec3  first = { view.tail[0], view.tail[1], view.tail[2] }, last = { view.head[0], view.head[1], view.head[2] };
        const float through[2] = { geom::weatherfx::throughMist(first) * smokevolumes::through(first), geom::weatherfx::throughMist(last) * smokevolumes::through(last) };
        if (!(through[0] + through[1] > 0.005f))
            continue;
        if (spills > 0.0f) widen(part, tail, head, spills, frame);
        for (const float (&at)[2] : kAt)
        {
            const float clear = through[at[0] > 0.0f ? 1 : 0];
            const Corner one = { { tail[0], tail[1], tail[2], tail[3] }, { head[0], head[1], head[2], head[3] },
                                 { view.colour[0] * clear, view.colour[1] * clear, view.colour[2] * clear, view.haloBright }, { at[0], at[1], view.left, view.widest },
                                 { spills > 0.0f ? view.glow : 0.0f, (std::max)(view.glowSize, 0.1f), spills, 0.0f } };
            corners.push_back(one);
        }
    }
    if (corners.empty())
        return;
    const float* const projection = rendererGetRenderView()->getProjectionMatrixPtr()->m;
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    g_screen.give4("TracerView", 1.0f / frame.across, 1.0f / frame.up, 1.0f / width, 1.0f / height);
    g_screen.give4("TracerDepth", frame.zero, frame.metres, projection[10], projection[14]);
    g_screen.give4("TracerPixel", 2.0f * frame.up / height, 0.0f, 2.0f * frame.up, 0.0f);
    if (reads) g_screen.raw()->SetTexture("SceneDepth", frame.depth);
    g_screen.give4("TracerDay", light.x, light.y, light.z, day);
    if (threads)
        g_screen.pass(reads ? "ThreadsRead" : "ThreadsHeld", g_corners, &corners[0], sizeof(Corner), static_cast<unsigned int>(threads / 3));
    const unsigned int lines = static_cast<unsigned int>((corners.size() - threads) / 3);
    if (part.left < part.right)
    {
        const float across = static_cast<float>(g_small.across), high = static_cast<float>(g_small.high);
        g_screen.give4("TracerSmall", 1.0f / across, 1.0f / high, across, high);
        const float left = (std::max)(part.left, -1.0f), right = (std::min)(part.right, 1.0f), low = (std::max)(part.low, -1.0f), top = (std::min)(part.high, 1.0f);
        const float whole[6][3] = { { left, top, 0 }, { right, top, 0 }, { left, low, 0 }, { left, low, 0 }, { right, top, 0 }, { right, low, 0 } };
        scenedepth::Bracket scene(frame);
        scene.select(g_small.picture.surface);
        static_cast<IDirect3DDevice9*>(renderDevice())->Clear(0, 0, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
        g_screen.pass("TracersGlow", g_corners, &corners[threads], sizeof(Corner), lines);
        g_screen.raw()->SetTexture("TracerGlow", g_small.picture.texture);
        scene.select(frame.target);
        g_screen.pass("TracersLay", whole, 2);
        g_screen.raw()->SetTexture("TracerGlow", 0);
    }
    if (lines)
        g_screen.pass(reads ? "TracersRead" : "TracersHeld", g_corners, &corners[threads], sizeof(Corner), lines);
    if (reads) g_screen.raw()->SetTexture("SceneDepth", 0);
}

void releaseDeviceObjects()
{
    g_screen.release();
    scenedepth::drop(g_small.picture);
    g_small = Small();
    if (g_corners)
        vertexDeclarationRelease(g_corners);
    g_corners = 0;
}

} // namespace tracerlights
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
