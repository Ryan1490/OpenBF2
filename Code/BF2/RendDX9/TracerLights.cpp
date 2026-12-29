// [CHOSEN, not recovered] See TracerLights.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "TracerLights.h"
#include "SceneDepth.h"
#include "SmokeVolumes.h"

#include "RendDX9Base.h"

#include "../Core/EventManager.h"
#include "../Geom/Weather/WeatherFx.h"
#include "../Math/Vec3.h"
#include "../RendMisc/IRenderView.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace tracerlights {

namespace {

scenedepth::Screen g_screen("shaders/openbf2_tracers");
TracersAsk         g_ask;
void*              g_corners = 0;       // the vertex declaration

struct Corner { float tail[4], head[4], light[4], at[4]; };             // TracerIn of openbf2_tracers.fx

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
            { 0, 48, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 2 }, D3DDECL_END() };
        g_corners = vertexDeclarationCreate(corner);
    }
    return g_corners != 0;
}

// Into the space of the eye. False: all of it is behind, or beside the picture.
bool seen(const TracerView& view, const scenedepth::Frame& frame, float (&tail)[4], float (&head)[4])
{
    const float* const c = frame.camera;
    const float* const ends[2] = { view.tail, view.head };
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
        const float edge = k ? frame.up : frame.across, wide = 1.5f * view.halo + 0.02f * std::fabs(tail[2]);
        if ((tail[k] - wide > edge * tail[2] && head[k] - wide > edge * head[2]) || (-tail[k] - wide > edge * tail[2] && -head[k] - wide > edge * head[2]))
            return false;
    }
    tail[3] = view.core;
    head[3] = view.halo;
    return true;
}

} // anonymous namespace

const TracersAsk& now() { return g_ask; }

void ask()
{
    g_ask = TracersAsk();
    g_ask.draws = ready();
    if (eventManager)
        eventManager->postEvent(static_cast<EventCategory>(11), kTracersEvent, &g_ask, 0.0f);
    if (g_ask.size != sizeof(TracerView) || !g_ask.draws) { g_ask.count = 0; g_ask.views = 0; }      // the game is another build
}

void draw()
{
    if (!g_ask.count)
        return;
    scenedepth::Frame frame;
    if (!scenedepth::viewNow(frame) || !ready())
        return;
    static std::vector<Corner> corners;
    corners.clear();
    for (int i = 0; i < g_ask.count; ++i)
    {
        const TracerView& view = g_ask.views[i];
        float tail[4], head[4];
        if (!seen(view, frame, tail, head))
            continue;
        const Vec3  first = { view.tail[0], view.tail[1], view.tail[2] }, last = { view.head[0], view.head[1], view.head[2] };
        const float through[2] = { geom::weatherfx::throughMist(first) * smokevolumes::through(first), geom::weatherfx::throughMist(last) * smokevolumes::through(last) };
        if (!(through[0] + through[1] > 0.005f))
            continue;
        static const float kAt[6][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
        for (const float (&at)[2] : kAt)
        {
            const float clear = through[at[0] > 0.0f ? 1 : 0];
            const Corner one = { { tail[0], tail[1], tail[2], tail[3] }, { head[0], head[1], head[2], head[3] },
                                 { view.colour[0] * clear, view.colour[1] * clear, view.colour[2] * clear, view.haloBright }, { at[0], at[1], view.left, view.widest } };
            corners.push_back(one);
        }
    }
    if (corners.empty())
        return;
    const bool reads = scenedepth::readNow(frame);
    const float* const projection = rendererGetRenderView()->getProjectionMatrixPtr()->m;
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    g_screen.give4("TracerView", 1.0f / frame.across, 1.0f / frame.up, 1.0f / width, 1.0f / height);
    g_screen.give4("TracerDepth", frame.zero, frame.metres, projection[10], projection[14]);
    g_screen.give4("TracerPixel", 2.0f * frame.up / height, 0.0f, 0.0f, 0.0f);
    if (reads) g_screen.raw()->SetTexture("SceneDepth", frame.depth);
    g_screen.pass(reads ? "TracersRead" : "TracersHeld", g_corners, &corners[0], sizeof(Corner), static_cast<unsigned int>(corners.size() / 3));
    if (reads) g_screen.raw()->SetTexture("SceneDepth", 0);
}

void releaseDeviceObjects()
{
    g_screen.release();
    if (g_corners)
        vertexDeclarationRelease(g_corners);
    g_corners = 0;
}

} // namespace tracerlights
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
