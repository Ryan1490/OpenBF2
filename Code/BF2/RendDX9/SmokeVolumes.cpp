// [CHOSEN, not recovered] See SmokeVolumes.h and docs/smoke-volume.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SmokeVolumes.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"

#include "../Core/EventManager.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Game/Objects/Visual/LightSourceTemplate.h"
#include "../Geom/SunShadows.h"
#include "../Geom/Weather/CloudField.h"
#include "../Geom/XpLightManager.h"
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/SmokeViews.h"
#include "../Game/Smoke/SmokeVolume.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <future>
#include <memory>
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
    IDirect3DVolumeTexture9* light;
    IDirect3DVolumeTexture9* mine;              // where the light is written, for the card to fetch
    unsigned                 lightNumber;
    bool                     wanted;
};

// The heaps of the clouds, and in the next two bytes how much higher they are a little towards the sun, and upwards: made beside the game, for the sun as it stands.
struct Heaps
{
    std::vector<unsigned char> texels;
    Vec3                       sun;
    std::future<void>          work;            // waited for before the others go
    bool                       made;            // for this sun
};
Heaps g_heaps;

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

// For the sprites, which are made ready before the smoke is drawn.
struct Seen
{
    const unsigned char* texels;
    world::smoke::Moment moment;                // its holes alone
    world::smoke::Hole   holes[SmokeView::Holes];
    int                  across, high;
    float                cell, clear, low[3], boxLow[3], boxHigh[3];
    float                byWay[256];            // how thick it is so far from its source
};
std::vector<Seen>    g_seen;
Vec3                 g_eye;
scenedepth::Screen   g_screen("shaders/openbf2_smoke");

void heap(const geom::clouds::Volume& noise, const Vec3& sun, std::vector<unsigned char>& texels)
{
    const int   n = noise.across;
    const float aside = 0.07f * n;                // a third of the way from one large heap to the next
    const auto  around = [n](int i) { return ((i % n) + n) % n; };
    const auto  read = [&](float x, float y, float z) {
        const int   ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)), iz = static_cast<int>(std::floor(z));
        const float fx = x - ix, fy = y - iy, fz = z - iz;
        float       sum = 0.0f;
        for (int k = 0; k < 8; ++k)
            sum += (k & 1 ? fx : 1.0f - fx) * (k & 2 ? fy : 1.0f - fy) * (k & 4 ? fz : 1.0f - fz)
                 * noise.texels[(static_cast<std::size_t>(around(iz + (k >> 2))) * n + around(iy + (k >> 1 & 1))) * n + around(ix + (k & 1))];
        return sum;
    };
    const auto byteOf = [](float more) { return static_cast<unsigned char>((std::min)((std::max)(0.5f * more + 128.0f, 0.0f), 255.0f)); };
    texels.assign(noise.texels.size() * 4, 255);
    std::size_t to = 0;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x, to += 4)
            {
                const float here = noise.texels[to / 4];
                texels[to] = noise.texels[to / 4];
                texels[to + 1] = byteOf(read(x + sun.x * aside, y + sun.y * aside, z + sun.z * aside) - here);
                texels[to + 2] = byteOf(read(x + 0.0f, y + aside, z + 0.0f) - here);
            }
}

template <typename T> void releaseCom(T*& object)
{
    if (object) object->Release();
    object = 0;
}

void copy(IDirect3DVolumeTexture9* mine, const unsigned char* texels, int across, int high, int bytes)
{
    D3DLOCKED_BOX box;
    if (FAILED(mine->LockBox(0, &box, 0, 0)))
        return;
    const std::size_t row = static_cast<std::size_t>(across) * bytes;
    for (int z = 0; z < across; ++z)
        for (int y = 0; y < high; ++y)
            std::memcpy(static_cast<unsigned char*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch, texels + (static_cast<std::size_t>(z) * high + y) * row, row);
    mine->UnlockBox(0);
}

// `bytes` to a texel.
IDirect3DVolumeTexture9* load(IDirect3DDevice9* device, const unsigned char* texels, int across, int high, int bytes, D3DFORMAT format)
{
    IDirect3DVolumeTexture9* mine = 0;
    IDirect3DVolumeTexture9* result = 0;
    if (FAILED(device->CreateVolumeTexture(across, high, across, 1, 0, format, D3DPOOL_SYSTEMMEM, &mine, 0)))
        return 0;
    copy(mine, texels, across, high, bytes);
    if (SUCCEEDED(device->CreateVolumeTexture(across, high, across, 1, 0, format, D3DPOOL_DEFAULT, &result, 0)) && FAILED(device->UpdateTexture(mine, result)))
        releaseCom(result);
    mine->Release();
    return result;
}

void drop(Cells& one)
{
    releaseCom(one.texture);
    releaseCom(one.light);
    releaseCom(one.mine);
}

const Cells* cellsOf(IDirect3DDevice9* device, const SmokeView& view)
{
    Cells* its = 0;
    for (Cells& one : g_state.cells)
        if (one.number == view.number) its = &one;
    if (!its)
    {
        Cells one = { view.number, load(device, view.texels, view.across, view.high, 4, D3DFMT_A8R8G8B8), 0, 0, 0u, true };
        if (FAILED(device->CreateVolumeTexture(view.lightAcross, view.lightHigh, view.lightAcross, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &one.mine, 0))
            || FAILED(device->CreateVolumeTexture(view.lightAcross, view.lightHigh, view.lightAcross, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &one.light, 0)))
            releaseCom(one.mine);
        g_state.cells.push_back(one);
        its = &g_state.cells.back();
    }
    its->wanted = true;
    if (!its->texture || !its->light || !its->mine)
        return 0;
    if (its->lightNumber != view.lightNumber)
    {
        copy(its->mine, view.light, view.lightAcross, view.lightHigh, 4);
        device->UpdateTexture(its->mine, its->light);
        its->lightNumber = view.lightNumber;
    }
    return its;
}

// Heaps for the sun as it stands; those of before go on until the next are made.
bool heapsReady(IDirect3DDevice9* device, const Vec3& sun)
{
    if (g_heaps.work.valid())
    {
        if (g_state.billows ? g_heaps.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready : false)
            return true;
        g_heaps.work.get();
        g_heaps.made = true;
        releaseCom(g_state.billows);
    }
    const float turned = g_heaps.sun.x * sun.x + g_heaps.sun.y * sun.y + g_heaps.sun.z * sun.z;
    if (!g_heaps.made || turned < 0.9986f)                      // three degrees
    {
        const bool first = !g_heaps.made;
        g_heaps.sun = sun;
        if (first)
        {
            heap(geom::clouds::details(), sun, g_heaps.texels);
            g_heaps.made = true;
        }
        else if (g_state.billows)
        {
            g_heaps.work = std::async(std::launch::async, [sun] { heap(geom::clouds::details(), sun, g_heaps.texels); });
            return true;
        }
    }
    if (!g_state.billows)
    {
        const int across = geom::clouds::details().across;
        g_state.billows = load(device, &g_heaps.texels[0], across, across, 4, D3DFMT_A8R8G8B8);
    }
    return g_state.billows != 0;
}

// `slices`: a view whose depth cannot be read. It needs no picture beside the target.
bool ready(IDirect3DDevice9* device, const D3DSURFACE_DESC& target, const Vec3& sun, bool slices)
{
    if (g_state.failed)
        return false;
    g_state.failed = !g_screen.ready() || !heapsReady(device, sun);
    if (!g_state.failed && !slices && (g_state.made.Width != target.Width || g_state.made.Height != target.Height || !g_state.halved.surface))
    {
        scenedepth::drop(g_state.halved);
        g_state.made = target;
        g_state.failed = !scenedepth::make(g_state.halved, (target.Width + 1) / 2, (target.Height + 1) / 2, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F);
    }
    if (g_state.failed)
        ::renddx9abi::logf("Smoke: no room for its pictures, or shaders/openbf2_smoke.fx is missing; the effect of the mod plays instead");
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

// What of the picture it can be in, its shadow included, from -1 to 1.
struct Part
{
    float left, low, right, high;
    bool  none() const { return left >= right || low >= high; }
};

Part partOf(const SmokeView& view, const scenedepth::Frame& frame, const Vec3& toSun)
{
    const float* const c = frame.camera;
    Part part = { 1.0f, 1.0f, -1.0f, -1.0f };
    // Its shadow goes on as far as the light is known.
    const float falls = (view.boxHigh[1] - view.low[1]) / (std::max)(toSun.y, 0.2f);
    const float ends[3] = { view.low[0] + view.across * view.cell, view.low[1] + view.high * view.cell, view.low[2] + view.across * view.cell };
    const float sun[3] = { toSun.x, toSun.y, toSun.z };
    for (int i = 0; i < 16; ++i)
    {
        float place[3];
        for (int axis = 0; axis < 3; ++axis)
        {
            place[axis] = i >> axis & 1 ? view.boxHigh[axis] : view.boxLow[axis];
            if (i & 8) place[axis] = (std::min)((std::max)(place[axis] - sun[axis] * falls, view.low[axis]), ends[axis]);
            place[axis] -= c[12 + axis];
        }
        const float deep = place[0] * c[8] + place[1] * c[9] + place[2] * c[10];
        if (deep < 0.2f)
        {
            const Part all = { -1.0f, -1.0f, 1.0f, 1.0f };
            // Behind the camera altogether?
            const float x = 0.5f * (view.boxLow[0] + view.boxHigh[0]) - c[12], y = 0.5f * (view.boxLow[1] + view.boxHigh[1]) - c[13], z = 0.5f * (view.boxLow[2] + view.boxHigh[2]) - c[14];
            const float a = view.boxHigh[0] - view.boxLow[0], b = view.boxHigh[1] - view.boxLow[1], d = view.boxHigh[2] - view.boxLow[2], size = 0.5f * std::sqrt(a * a + b * b + d * d);
            if (x * c[8] + y * c[9] + z * c[10] < -size) { const Part none = { 0.0f, 0.0f, 0.0f, 0.0f }; return none; }
            return all;
        }
        const float x = (place[0] * c[0] + place[1] * c[1] + place[2] * c[2]) / (deep * frame.across), y = (place[0] * c[4] + place[1] * c[5] + place[2] * c[6]) / (deep * frame.up);
        part.left = (std::min)(part.left, x); part.right = (std::max)(part.right, x);
        part.low = (std::min)(part.low, y); part.high = (std::max)(part.high, y);
    }
    part.left = (std::max)(part.left - 0.01f, -1.0f); part.low = (std::max)(part.low - 0.01f, -1.0f);
    part.right = (std::min)(part.right + 0.01f, 1.0f); part.high = (std::min)(part.high + 0.01f, 1.0f);
    return part;
}

float thickThere(const SmokeView& view, const Vec3& at)
{
    const int x = static_cast<int>(std::floor((at.x - view.low[0]) / view.cell)), y = static_cast<int>(std::floor((at.y - view.low[1]) / view.cell)), z = static_cast<int>(std::floor((at.z - view.low[2]) / view.cell));
    if (x < 0 || y < 0 || z < 0 || x >= view.across || y >= view.high || z >= view.across)
        return 0.0f;
    const unsigned char* const texel = view.texels + ((static_cast<std::size_t>(z) * view.high + y) * view.across + x) * 4;
    return texel[1] ? (std::min)((std::max)((view.front - texel[0] * view.wayStep) / (std::max)(view.edge, 0.05f), 0.0f), 1.0f) * view.thick : 0.0f;
}

// Across the view, from the farthest to the nearest; the depth buffer stops them where a wall is.
void drawSlices(const SmokeView& view, const scenedepth::Frame& frame, bool fine)
{
    enum { Most = 24 };
    const float* const c = frame.camera;
    float nearest = 1.0e9f, farthest = 0.0f;
    for (int i = 0; i < 8; ++i)
    {
        const float x = (i & 1 ? view.boxHigh : view.boxLow)[0] - c[12], y = (i & 2 ? view.boxHigh : view.boxLow)[1] - c[13], z = (i & 4 ? view.boxHigh : view.boxLow)[2] - c[14];
        const float deep = x * c[8] + y * c[9] + z * c[10];
        nearest = (std::min)(nearest, deep);
        farthest = (std::max)(farthest, deep);
    }
    nearest = (std::max)(nearest, 0.15f);
    // From within thick smoke nobody sees the slices that are three times as far as one sees into it.
    if (thickThere(view, g_eye) > 0.8f && thickThere(view, Vec3{ g_eye.x + c[8], g_eye.y + c[9], g_eye.z + c[10] }) > 0.8f)
        farthest = (std::min)(farthest, nearest + 3.2f * view.clear);
    if (farthest <= nearest)
        return;
    const int   count = (std::min)((std::max)(static_cast<int>((farthest - nearest) / (fine ? 0.5f : 0.8f)) + 1, 4), fine ? static_cast<int>(Most) : 14);
    const float apart = (farthest - nearest) / count;
    float corners[Most * 6][3];
    static const float kSides[6][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };
    for (int i = 0; i < count; ++i)
        for (int k = 0; k < 6; ++k)
        {
            float* const corner = corners[i * 6 + k];
            corner[0] = kSides[k][0];
            corner[1] = kSides[k][1];
            corner[2] = farthest - (i + 0.5f) * apart;
        }
    const float* const projection = rendererGetRenderView()->getProjectionMatrixPtr()->m;
    g_screen.give4("SmokeSlices", apart, projection[10], projection[14], 0.0f);
    g_screen.pass("SmokeSlice", corners, count * 2);
}

void givePart(const Part& part)
{
    g_screen.give4("SmokePart", 0.5f * (part.left + part.right), 0.5f * (part.low + part.high), 0.5f * (part.right - part.left), 0.5f * (part.high - part.low));
}

} // anonymous namespace

void update()
{
    g_ask = SmokeViewsAsk();
    g_ask.draws = g_draws;
    if (geom::g_LightManager)
    {
        const Vec3& way = geom::g_LightManager->getSunDirection();              // the way its light goes
        g_ask.sun[0] = -way.x; g_ask.sun[1] = -way.y; g_ask.sun[2] = -way.z;
    }
    eventManager->postEvent(static_cast<EventCategory>(11), kSmokeViewsEvent, &g_ask, 0.0f);
    if (g_ask.size != sizeof(SmokeView)) { g_ask.count = 0; g_ask.on = false; }     // the game is another build
    g_seen.resize(g_ask.count);
    for (int i = 0; i < g_ask.count; ++i)
    {
        const SmokeView& view = g_ask.views[i];
        Seen&            one = g_seen[i];
        one.texels = view.texels;
        one.across = view.across;
        one.high = view.high;
        one.cell = view.cell;
        one.clear = view.clear;
        for (int axis = 0; axis < 3; ++axis)
        {
            one.low[axis] = view.low[axis];
            one.boxLow[axis] = view.boxLow[axis];
            one.boxHigh[axis] = view.boxHigh[axis];
        }
        for (int way = 0; way < 256; ++way)
        {
            const float share = (std::min)((std::max)((view.front - way * view.wayStep) / (std::max)(view.edge, 0.05f), 0.0f), 1.0f);
            one.byWay[way] = share * share * (3.0f - 2.0f * share) * view.thick;
        }
        for (int k = 0; k < view.holes; ++k)
        {
            const SmokeHoleView& hole = view.hole[k];
            const world::smoke::Hole its = { Vec3{ hole.a[0], hole.a[1], hole.a[2] }, Vec3{ hole.b[0], hole.b[1], hole.b[2] }, hole.radius, hole.left, 0.0f };
            one.holes[k] = its;
        }
        one.moment.holes = one.holes;
        one.moment.holeCount = view.holes;
    }
    const Mat4& camera = *rendererGetRenderView()->getViewMatrixPtr();
    g_eye = Vec3{ camera.m[12], camera.m[13], camera.m[14] };
    if (!g_ask.count && !g_state.cells.empty())
    {
        for (Cells& one : g_state.cells) drop(one);
        g_state.cells.clear();
    }
}

bool draw(bool fine)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
    scenedepth::Frame frame;
    if (!g_ask.on)
        return true;
    if (!geom::g_LightManager)
        return false;
    const bool slices = !scenedepth::readNow(frame);            // Direct3D 9
    if (slices && !scenedepth::viewNow(frame))
        return false;
    const Vec3 toSun = { g_ask.sun[0], g_ask.sun[1], g_ask.sun[2] };
    g_draws = ready(device, frame.picture, toSun, slices);      // before there is any, too
    if (!g_draws || !g_ask.count)
        return g_draws;
    const float* const c = frame.camera;
    // The farthest first.
    struct Drawn { const SmokeView* view; Part part; float away; };
    std::vector<Drawn> views;
    Part whole = { 1.0f, 1.0f, -1.0f, -1.0f };
    for (int i = 0; i < g_ask.count; ++i)
    {
        const SmokeView& view = g_ask.views[i];
        const Drawn one = { &view, partOf(view, frame, toSun), 0.0f };
        if (one.part.none())
            continue;
        const float x = view.from[0] - c[12], y = view.from[1] - c[13], z = view.from[2] - c[14];
        views.push_back(one);
        views.back().away = x * x + y * y + z * z;
        whole.left = (std::min)(whole.left, one.part.left); whole.low = (std::min)(whole.low, one.part.low);
        whole.right = (std::max)(whole.right, one.part.right); whole.high = (std::max)(whole.high, one.part.high);
    }
    std::sort(views.begin(), views.end(), [](const Drawn& a, const Drawn& b) { return a.away > b.away; });
    if (views.empty())
        return true;

    for (Cells& one : g_state.cells) one.wanted = false;
    const bool  shadows = geom::sunshadows::holdLevel();
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    const float smallX = 1.0f / ((frame.picture.Width + 1) / 2), smallY = 1.0f / ((frame.picture.Height + 1) / 2);
    const Vec3& sun = geom::g_LightManager->getEffectSunColor();
    const Vec3& shade = geom::g_LightManager->getEffectShadowColor();

    std::unique_ptr<scenedepth::Bracket> scene;
    if (!slices)
    {
        scene.reset(new scenedepth::Bracket(frame));
        scene->select(g_state.halved.surface);
        device->Clear(0, 0, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
    }
    ID3DXEffect* const raw = g_screen.raw();
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    g_screen.give4("SmokeSun", sun.x, sun.y, sun.z, fine ? 0.17f : 0.28f);
    // The mod says how dark an effect gets, for thin smoke. In thick white smoke light goes to and fro: its dark side has some of the sun as well.
    const float share = 0.28f;
    g_screen.give4("SmokeShade", shade.x + share * (sun.x - shade.x), shade.y + share * (sun.y - shade.y), shade.z + share * (sun.z - shade.z), 0.45f);
    g_screen.give4("SmokeSunWay", toSun.x, toSun.y, toSun.z, shadows ? 1.0f : 0.0f);
    if (shadows) geom::sunshadows::applyTo(raw);
    raw->SetTexture("SceneDepth", frame.depth);
    raw->SetTexture("SmokeBillows", g_state.billows);
    g_screen.give4("SmokeSize", slices ? 1.0f / width : smallX, slices ? 1.0f / height : smallY, smallX, smallY);
    for (const Drawn& one : views)
    {
        const SmokeView* const view = one.view;
        const Cells* const     cells = cellsOf(device, *view);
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
        // The edge that is drawn is sharper than the one that hides, about the same middle.
        const float edge = (std::max)(view->edge, 0.05f), sharp = 0.55f * edge;
        g_screen.give4("SmokeNow", view->front - 0.5f * (edge - sharp), 1.0f / sharp, view->thick, static_cast<float>(view->holes));
        g_screen.give4("SmokeLow", view->boxLow[0], view->boxLow[1], view->boxLow[2], 0.85f / (std::max)(view->steep, 1.0f));
        g_screen.give4("SmokeHigh", view->boxHigh[0], view->boxHigh[1], view->boxHigh[2], 0.7f * (std::max)(view->reach + 0.9f - view->front, 0.4f) / (std::max)(view->steep, 1.0f));
        g_screen.give4("SmokeFrom", view->from[0], view->from[1], view->from[2], std::pow((std::max)(view->reach, 0.8f) / (std::max)(view->front, 0.8f), 0.6f));
        givePart(one.part);
        D3DXVECTOR4 holeA[SmokeView::Holes], holeB[SmokeView::Holes], lamps[8], lights[8];
        std::memset(lamps, 0, sizeof(lamps));
        std::memset(lights, 0, sizeof(lights));
        for (int i = 0; i < SmokeView::Holes; ++i)
        {
            const SmokeHoleView& hole = view->hole[i < view->holes ? i : 0];
            holeA[i] = D3DXVECTOR4(hole.a[0], hole.a[1], hole.a[2], hole.radius);
            holeB[i] = D3DXVECTOR4(hole.b[0], hole.b[1], hole.b[2], i < view->holes ? hole.left + 2.0f * std::floor(8.0f * hole.glow) : 0.0f);
        }
        const int lit = lampsOf(*view, lamps, lights);
        g_screen.give4("SmokeColour", view->colour[0], view->colour[1], view->colour[2], static_cast<float>(lit));
        raw->SetVectorArray("SmokeHoleA", holeA, SmokeView::Holes);
        raw->SetVectorArray("SmokeHoleB", holeB, SmokeView::Holes);
        raw->SetVectorArray("SmokeLamp", lamps, 8);
        raw->SetVectorArray("SmokeLampLight", lights, 8);
        raw->SetTexture("SmokeWays", cells->texture);
        raw->SetTexture("SmokeLight", cells->light);
        if (slices) drawSlices(*view, frame, fine);
        else g_screen.pass("SmokeMarch");
    }
    raw->SetTexture("SmokeWays", 0);                        // the effect keeps no reference
    raw->SetTexture("SmokeLight", 0);
    if (!slices)
    {
        givePart(whole);
        raw->SetTexture("SmokePicture", g_state.halved.texture);
        g_screen.give4("SmokeSize", 1.0f / width, 1.0f / height, smallX, smallY);
        scene->select(frame.target);
        g_screen.pass("SmokeApply");
        raw->SetTexture("SmokePicture", 0);
    }
    raw->SetTexture("SmokeBillows", 0);
    raw->SetTexture("SceneDepth", 0);

    for (std::size_t i = 0; i < g_state.cells.size();)      // those of smoke that is gone, or out of the picture
        if (g_state.cells[i].wanted || g_state.cells.size() <= static_cast<std::size_t>(g_ask.count)) ++i;
        else
        {
            drop(g_state.cells[i]);
            g_state.cells.erase(g_state.cells.begin() + i);
        }
    return true;
}

// Thousands of sprites ask for it: some twelve looks into the cells for each that has smoke before it, and none for the others.
float through(const Vec3& place)
{
    if (!g_draws || g_seen.empty())
        return 1.0f;
    float left = 1.0f;
    const float from[3] = { g_eye.x, g_eye.y, g_eye.z }, d[3] = { place.x - g_eye.x, place.y - g_eye.y, place.z - g_eye.z };
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (const Seen& one : g_seen)
    {
        float begin = 0.0f, end = 1.0f;
        for (int axis = 0; axis < 3 && begin < end; ++axis)
        {
            if (std::fabs(d[axis]) < 1.0e-5f)
            {
                if (from[axis] < one.boxLow[axis] || from[axis] > one.boxHigh[axis]) end = 0.0f;
                continue;
            }
            const float a = (one.boxLow[axis] - from[axis]) / d[axis], b = (one.boxHigh[axis] - from[axis]) / d[axis];
            begin = (std::max)(begin, (std::min)(a, b));
            end = (std::min)(end, (std::max)(a, b));
        }
        if (begin >= end)
            continue;
        const int   parts = (std::min)(static_cast<int>((end - begin) * length / 0.8f) + 2, 16);
        const float step = (end - begin) / parts;
        float       sum = 0.0f;
        for (int i = 0; i < parts; ++i)
        {
            const float at = begin + (i + 0.5f) * step;
            const Vec3  here = { from[0] + d[0] * at, from[1] + d[1] * at, from[2] + d[2] * at };
            const int   x = static_cast<int>((here.x - one.low[0]) / one.cell), y = static_cast<int>((here.y - one.low[1]) / one.cell), z = static_cast<int>((here.z - one.low[2]) / one.cell);
            if (x < 0 || y < 0 || z < 0 || x >= one.across || y >= one.high || z >= one.across)
                continue;
            const unsigned char* const texel = one.texels + ((static_cast<std::size_t>(z) * one.high + y) * one.across + x) * 4;
            const float thick = texel[1] ? one.byWay[texel[0]] : 0.0f;
            sum += thick > 0.0f && one.moment.holeCount ? thick * world::smoke::leftByHoles(here, one.moment) : thick;
        }
        left *= world::smoke::leftOf(sum * step * length, one.clear);
        if (left < 0.01f)
            return 0.0f;
    }
    return left;
}

void releaseDeviceObjects()
{
    for (Cells& one : g_state.cells) drop(one);
    g_state.cells.clear();
    if (g_heaps.work.valid()) { g_heaps.work.get(); g_heaps.made = true; }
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
