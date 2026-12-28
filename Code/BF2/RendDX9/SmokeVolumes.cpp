// [CHOSEN, not recovered] See SmokeVolumes.h and docs/smoke-volume.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SmokeVolumes.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"

#include "../Core/EventManager.h"
#include "../Math/Vec3.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Game/Objects/Visual/LightSourceTemplate.h"
#include "../Geom/SunShadows.h"
#include "../Geom/Weather/CloudField.h"
#include "../Geom/XpLightManager.h"
#include "../RendMisc/SmokeViews.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace dice {
namespace hfe {
namespace geom { extern LightManager* g_LightManager; }          // ModuleGeom.cpp
namespace dx9rend {
namespace smokevolumes {
namespace {

struct Cells
{
    unsigned                 number;
    IDirect3DVolumeTexture9* texture;
    bool                     wanted;
};

struct State
{
    std::vector<Cells>       cells;
    IDirect3DVolumeTexture9* billows;
    scenedepth::Picture      halved;            // half as wide and high: the light of all the smoke, and what it leaves of the picture
    D3DSURFACE_DESC          made;
    bool                     failed;
};
State                g_state;
SmokeViewsAsk        g_ask;
bool                 g_draws = false;
scenedepth::Screen   g_screen("shaders/openbf2_smoke");

template <typename T> void releaseCom(T*& object)
{
    if (object) object->Release();
    object = 0;
}

// `bytes` to a texel.
IDirect3DVolumeTexture9* load(IDirect3DDevice9* device, const unsigned char* texels, int across, int high, int bytes, D3DFORMAT format)
{
    IDirect3DVolumeTexture9* mine = 0;
    IDirect3DVolumeTexture9* result = 0;
    if (FAILED(device->CreateVolumeTexture(across, high, across, 1, 0, format, D3DPOOL_SYSTEMMEM, &mine, 0)))
        return 0;
    D3DLOCKED_BOX box;
    if (SUCCEEDED(mine->LockBox(0, &box, 0, 0)))
    {
        const std::size_t row = static_cast<std::size_t>(across) * bytes;
        for (int z = 0; z < across; ++z)
            for (int y = 0; y < high; ++y)
                std::memcpy(static_cast<unsigned char*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch, texels + (static_cast<std::size_t>(z) * high + y) * row, row);
        mine->UnlockBox(0);
        if (SUCCEEDED(device->CreateVolumeTexture(across, high, across, 1, 0, format, D3DPOOL_DEFAULT, &result, 0)) && FAILED(device->UpdateTexture(mine, result)))
            releaseCom(result);
    }
    mine->Release();
    return result;
}

IDirect3DVolumeTexture9* cellsOf(IDirect3DDevice9* device, const SmokeView& view)
{
    for (Cells& one : g_state.cells)
        if (one.number == view.number)
        {
            one.wanted = true;
            return one.texture;
        }
    const Cells one = { view.number, load(device, view.texels, view.across, view.high, 4, D3DFMT_A8R8G8B8), true };
    g_state.cells.push_back(one);
    return one.texture;
}

bool ready(IDirect3DDevice9* device, const D3DSURFACE_DESC& target)
{
    if (!g_state.billows && !g_state.failed)
    {
        const geom::clouds::Volume& noise = geom::clouds::details();        // even everywhere, and it goes on at every side
        g_state.billows = load(device, &noise.texels[0], noise.across, noise.high, 1, D3DFMT_L8);
        g_state.failed = !g_state.billows;
    }
    if (g_state.made.Width == target.Width && g_state.made.Height == target.Height)
        return !g_state.failed;
    scenedepth::drop(g_state.halved);
    g_state.made = target;
    g_state.failed = !g_state.billows || !g_screen.ready()
        || !scenedepth::make(g_state.halved, (target.Width + 1) / 2, (target.Height + 1) / 2, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F);
    if (g_state.failed)
        ::renddx9abi::logf("Smoke: no room for its pictures, or shaders/openbf2_smoke.fx is missing; sprites stand for it");
    return !g_state.failed;
}

// The lamps, flashes and fires that count most in this smoke.
int lampsOf(const SmokeView& view, D3DXVECTOR4* places, D3DXVECTOR4* colours)
{
    enum { Most = 8 };
    static std::vector<world::LightSource*> lights;
    lights.clear();
    geom::g_LightManager->getVisibleLightsByMask(lights, 0u, 0u);
    const float half = 0.5f * view.across * view.cell, middle[3] = { view.low[0] + half, view.low[1] + 0.5f * view.high * view.cell, view.low[2] + half };
    float counts[Most] = {};
    int   found = 0;
    for (world::LightSource* const light : lights)
    {
        const world::LightSourceTemplate* const made = static_cast<const world::LightSourceTemplate*>(light->getTemplate());
        const float range = light->getAttenuationRange2();
        if (!made || made->getLightTypeEnum() == 0 || !light->getEnabled() || range < 0.5f)     // 0: the sun
            continue;
        const Vec3& colour = light->getColor();
        const Vec3& place = light->getAbsolutePosition();
        const float x = place.x - middle[0], y = place.y - middle[1], z = place.z - middle[2], away = std::sqrt(x * x + y * y + z * z);
        const float count = away < range + 14.0f ? (std::max)(colour.x, (std::max)(colour.y, colour.z)) * range / (range + away) : 0.0f;
        if (!(count > 0.02f) || (found == Most && count <= counts[found - 1]))
            continue;
        int at = found < Most ? found++ : found - 1;
        for (; at > 0 && counts[at - 1] < count; --at)
        {
            counts[at] = counts[at - 1];
            places[at] = places[at - 1];
            colours[at] = colours[at - 1];
        }
        counts[at] = count;
        places[at] = D3DXVECTOR4(place.x, place.y, place.z, 1.0f / range);
        colours[at] = D3DXVECTOR4(colour.x, colour.y, colour.z, 0.0f);
    }
    return found;
}

// Behind the camera altogether, or beyond the end of the view.
bool isSeen(const SmokeView& view, const scenedepth::Frame& frame)
{
    const float* const c = frame.camera;
    const float half = 0.5f * view.across * view.cell, high = 0.5f * view.high * view.cell;
    const float x = view.low[0] + half - c[12], y = view.low[1] + high - c[13], z = view.low[2] + half - c[14];
    const float size = (std::min)(std::sqrt(2.0f * half * half + high * high), view.front + 2.0f);
    return x * c[8] + y * c[9] + z * c[10] > -size;
}

} // anonymous namespace

void update()
{
    g_ask = SmokeViewsAsk();
    g_ask.draws = g_draws;
    eventManager->postEvent(static_cast<EventCategory>(11), kSmokeViewsEvent, &g_ask, 0.0f);
    if (g_ask.size != sizeof(SmokeView)) g_ask.count = 0;       // the game is another build
    if (!g_ask.count && !g_state.cells.empty())
    {
        for (Cells& one : g_state.cells) releaseCom(one.texture);
        g_state.cells.clear();
    }
}

bool draw()
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
    scenedepth::Frame frame;
    if (!g_ask.count)
    {
        if (!g_draws && scenedepth::readNow(frame)) g_draws = !g_state.failed;      // it could, before there is any
        return true;
    }
    if (!scenedepth::readNow(frame) || !geom::g_LightManager)
        return false;
    g_draws = ready(device, frame.picture);
    if (!g_draws)
        return false;
    const float* const c = frame.camera;
    // The farthest first.
    std::vector<const SmokeView*> views;
    for (int i = 0; i < g_ask.count; ++i)
        if (isSeen(g_ask.views[i], frame)) views.push_back(&g_ask.views[i]);
    const auto away = [&](const SmokeView* view) {
        const float half = 0.5f * view->across * view->cell, x = view->low[0] + half - c[12], y = view->low[1] + 5.0f - c[13], z = view->low[2] + half - c[14];
        return x * x + y * y + z * z;
    };
    std::sort(views.begin(), views.end(), [&](const SmokeView* a, const SmokeView* b) { return away(a) > away(b); });
    if (views.empty())
        return true;

    for (Cells& one : g_state.cells) one.wanted = false;
    const bool  shadows = geom::sunshadows::holdLevel();
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    const float smallX = 1.0f / ((frame.picture.Width + 1) / 2), smallY = 1.0f / ((frame.picture.Height + 1) / 2);
    const Vec3& sun = geom::g_LightManager->getEffectSunColor();
    const Vec3& shade = geom::g_LightManager->getEffectShadowColor();
    const Vec3  way = geom::g_LightManager->getSunDirection();                  // the way its light goes

    scenedepth::Bracket scene(frame);
    scene.select(g_state.halved.surface);
    device->Clear(0, 0, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
    ID3DXEffect* const raw = g_screen.raw();
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    g_screen.give4("SmokeSun", sun.x, sun.y, sun.z, 0.0f);
    g_screen.give4("SmokeShade", shade.x, shade.y, shade.z, 0.45f);
    g_screen.give4("SmokeSunWay", -way.x, -way.y, -way.z, shadows ? 1.0f : 0.0f);
    if (shadows) geom::sunshadows::applyTo(raw);
    raw->SetTexture("SceneDepth", frame.depth);
    raw->SetTexture("SmokeBillows", g_state.billows);
    g_screen.give4("SmokeSize", smallX, smallY, smallX, smallY);
    for (const SmokeView* const view : views)
    {
        IDirect3DVolumeTexture9* const cells = cellsOf(device, *view);
        if (!cells)
            continue;
        const D3DXVECTOR4 corners[4] = {
            D3DXVECTOR4(c[0] * frame.across, c[1] * frame.across, c[2] * frame.across, frame.zero),
            D3DXVECTOR4(c[4] * frame.up, c[5] * frame.up, c[6] * frame.up, frame.metres),
            D3DXVECTOR4(c[8], c[9], c[10], 4000.0f),
            D3DXVECTOR4(c[12], c[13], c[14], view->age) };
        raw->SetVectorArray("SmokeCorner", corners, 4);
        const float flat = 1.0f / (view->across * view->cell);
        g_screen.give4("SmokeBox", view->low[0], view->low[1], view->low[2], view->clear);
        g_screen.give4("SmokeCells", flat, 1.0f / (view->high * view->cell), flat, 255.0f * view->wayStep);
        g_screen.give4("SmokeNow", view->front, 1.0f / (std::max)(view->edge, 0.05f), view->thick, static_cast<float>(view->holes));
        D3DXVECTOR4 holeA[SmokeView::Holes], holeB[SmokeView::Holes], lamps[8], lights[8];
        std::memset(lamps, 0, sizeof(lamps));
        std::memset(lights, 0, sizeof(lights));
        for (int i = 0; i < SmokeView::Holes; ++i)
        {
            const SmokeHoleView& hole = view->hole[i < view->holes ? i : 0];
            holeA[i] = D3DXVECTOR4(hole.a[0], hole.a[1], hole.a[2], hole.radius);
            holeB[i] = D3DXVECTOR4(hole.b[0], hole.b[1], hole.b[2], i < view->holes ? hole.left : 0.0f);
        }
        const int lit = lampsOf(*view, lamps, lights);
        g_screen.give4("SmokeColour", view->colour[0], view->colour[1], view->colour[2], static_cast<float>(lit));
        raw->SetVectorArray("SmokeHoleA", holeA, SmokeView::Holes);
        raw->SetVectorArray("SmokeHoleB", holeB, SmokeView::Holes);
        raw->SetVectorArray("SmokeLamp", lamps, 8);
        raw->SetVectorArray("SmokeLampLight", lights, 8);
        raw->SetTexture("SmokeWays", cells);
        g_screen.pass("SmokeMarch");
    }
    raw->SetTexture("SmokeWays", 0);                        // the effect keeps no reference
    raw->SetTexture("SmokePicture", g_state.halved.texture);
    g_screen.give4("SmokeSize", 1.0f / width, 1.0f / height, smallX, smallY);
    scene.select(frame.target);
    g_screen.pass("SmokeApply");
    raw->SetTexture("SmokePicture", 0);
    raw->SetTexture("SmokeBillows", 0);
    raw->SetTexture("SceneDepth", 0);

    for (std::size_t i = 0; i < g_state.cells.size();)      // those of smoke that is gone, or out of the picture
        if (g_state.cells[i].wanted || g_state.cells.size() <= static_cast<std::size_t>(g_ask.count)) ++i;
        else
        {
            releaseCom(g_state.cells[i].texture);
            g_state.cells.erase(g_state.cells.begin() + i);
        }
    return true;
}

float through(const Vec3& place)
{
    (void)place;
    return 1.0f;
}

void releaseDeviceObjects()
{
    for (Cells& one : g_state.cells) releaseCom(one.texture);
    g_state.cells.clear();
    releaseCom(g_state.billows);
    scenedepth::drop(g_state.halved);
    g_screen.release();
    g_state.made = D3DSURFACE_DESC();
    g_state.failed = false;
}

} // namespace smokevolumes
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
