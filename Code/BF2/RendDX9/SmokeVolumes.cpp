// [CHOSEN, not recovered] See SmokeVolumes.h and docs/smoke-volume.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SmokeVolumes.h"
#include "SceneDepth.h"
#include "SmokeNoise.h"

#include "RendDX9Base.h"

#include "../Core/EventManager.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Game/Objects/Visual/LightSourceTemplate.h"
#include "../Geom/ParticleSystem/GroundColour.h"
#include "../Geom/SunShadows.h"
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

// One smoke: how far it is to each cell of its volume, and the block of cells that is drawn, one floor beside the other in a picture.
struct Block
{
    unsigned                 number;
    IDirect3DVolumeTexture9* ways;
    scenedepth::Picture      lit;
    float                    age;               // of the smoke, when it was made last; below 0: not yet
    float                    about;             // how thick it is about the eye, as eyes get used to that
    float                    seen;              // of the smoke, when they last did
    float                    colour[3];
    bool                     wanted;
};
enum { kBlock = 1024 };                         // openbf2_smokelook.fxh: 128 by 128 cells, 64 floors

// Made beside the game, once.
struct Noise
{
    enum { Side = 64 };
    std::vector<unsigned char> texels;
    std::future<void>          work;            // waited for before the others go
};
Noise g_noise;

struct State
{
    std::vector<Block>       blocks;
    IDirect3DVolumeTexture9* noise;
    scenedepth::Picture      filled;            // the first of the two steps of a block, of whichever smoke
    scenedepth::Picture      little[2];        // a part as wide and high: the light of all the smoke, and what it leaves of the picture; and smoothed
    unsigned int             across, high;
    scenedepth::Picture      layers[2];         // where the depth cannot be read: layers of one smoke, one beside the other, and smoothed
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

template <typename T> void releaseCom(T*& object)
{
    if (object) object->Release();
    object = 0;
}

// Four bytes to a texel.
IDirect3DVolumeTexture9* load(IDirect3DDevice9* device, const unsigned char* texels, int across, int high)
{
    IDirect3DVolumeTexture9* mine = 0;
    IDirect3DVolumeTexture9* result = 0;
    D3DLOCKED_BOX            box;
    if (FAILED(device->CreateVolumeTexture(across, high, across, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &mine, 0)))
        return 0;
    if (SUCCEEDED(mine->LockBox(0, &box, 0, 0)))
    {
        const std::size_t row = static_cast<std::size_t>(across) * 4;
        for (int z = 0; z < across; ++z)
            for (int y = 0; y < high; ++y)
                std::memcpy(static_cast<unsigned char*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch, texels + (static_cast<std::size_t>(z) * high + y) * row, row);
        mine->UnlockBox(0);
        if (SUCCEEDED(device->CreateVolumeTexture(across, high, across, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &result, 0)) && FAILED(device->UpdateTexture(mine, result)))
            releaseCom(result);
    }
    mine->Release();
    return result;
}

void drop(Block& one)
{
    releaseCom(one.ways);
    scenedepth::drop(one.lit);
}

Block* blockOf(IDirect3DDevice9* device, const SmokeView& view)
{
    for (Block& one : g_state.blocks)
        if (one.number == view.number) return one.ways && one.lit.surface ? &one : 0;
    Block one = { view.number, load(device, view.texels, view.across, view.high), { 0, 0 }, -1.0f, 0.0f, view.age, { view.colour[0], view.colour[1], view.colour[2] }, true };
    // As bright as it is said to be, in the colour of the ground.
    float ground[3];
    if (view.ground > 0.0f && geom::groundcolour::at(view.from[0], view.from[2], ground))
    {
        const float bright = (view.colour[0] + view.colour[1] + view.colour[2]) / (std::max)(ground[0] + ground[1] + ground[2], 0.06f);
        for (int k = 0; k < 3; ++k) one.colour[k] += view.ground * ((std::min)(ground[k] * bright, 1.0f) - one.colour[k]);
    }
    if (!scenedepth::make(one.lit, kBlock, kBlock, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8)) scenedepth::drop(one.lit);
    g_state.blocks.push_back(one);
    return one.ways && one.lit.surface ? &g_state.blocks.back() : 0;
}

// False while it is still being made, half a second after the start of a level that has such smoke.
bool noiseReady(IDirect3DDevice9* device)
{
    if (g_state.noise)
        return true;
    if (g_noise.texels.empty() && !g_noise.work.valid())
        g_noise.work = std::async(std::launch::async, [] { smokenoise::make(Noise::Side, g_noise.texels); });
    if (g_noise.work.valid())
    {
        if (g_noise.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        g_noise.work.get();
    }
    g_state.noise = load(device, &g_noise.texels[0], Noise::Side, Noise::Side);
    g_state.failed = !g_state.noise;
    return g_state.noise != 0;
}

enum { kTileAcross = 512, kTileHigh = 256, kTiles = 4 };         // a layer, and how many of them are side by side: openbf2_smoke.fx, SMOKE_TILES

// `slices`: a view whose depth cannot be read.
bool ready(IDirect3DDevice9* device, const D3DSURFACE_DESC& target, bool slices)
{
    if (g_state.failed || !noiseReady(device))
        return false;
    g_state.failed = !g_screen.ready();
    if (!g_state.failed && !g_state.filled.surface)
        g_state.failed = !scenedepth::make(g_state.filled, kBlock, kBlock, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8);
    if (!g_state.failed && slices && !g_state.layers[0].surface)
        for (scenedepth::Picture& one : g_state.layers)
            g_state.failed = g_state.failed || !scenedepth::make(one, kTiles * kTileAcross, kTiles * kTileHigh, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8);
    if (!g_state.failed && !slices && (g_state.made.Width != target.Width || g_state.made.Height != target.Height || !g_state.little[0].surface))
    {
        // Some five hundred points from top to bottom are enough for smoke, whatever the screen has.
        const unsigned int part = (std::max)((target.Height + 250) / 500, 2u);
        g_state.made = target;
        g_state.across = (target.Width + part - 1) / part;
        g_state.high = (target.Height + part - 1) / part;
        for (scenedepth::Picture& one : g_state.little)
        {
            scenedepth::drop(one);
            g_state.failed = g_state.failed || !scenedepth::make(one, g_state.across, g_state.high, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F);
        }
    }
    if (g_state.failed)
        ::renddx9abi::logf("Smoke: no room for its pictures, or shaders/openbf2_smoke.fx is missing; smoke that fills rooms is not drawn");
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
    // Its shadow goes on down to the lowest cell.
    const float falls = (view.boxHigh[1] - view.low[1]) / (std::max)(toSun.y, 0.2f);
    const float sun[3] = { toSun.x, toSun.y, toSun.z };
    for (int i = 0; i < 16; ++i)
    {
        float place[3];
        for (int axis = 0; axis < 3; ++axis)
        {
            place[axis] = i >> axis & 1 ? view.boxHigh[axis] : view.boxLow[axis];
            if (i & 8) place[axis] -= sun[axis] * falls;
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

// How thick it is so many steps of way from its source.
float thickWay(const SmokeView& view, int steps)
{
    const float share = (std::min)((view.front - steps * view.wayStep) / (std::max)(view.edge, 0.05f), 1.0f);
    return world::smoke::thickOf(world::smoke::torn(share, view.lasts)) * view.lasts * view.thick;
}

float thickThere(const SmokeView& view, const Vec3& at)
{
    const int x = static_cast<int>(std::floor((at.x - view.low[0]) / view.cell)), y = static_cast<int>(std::floor((at.y - view.low[1]) / view.cell)), z = static_cast<int>(std::floor((at.z - view.low[2]) / view.cell));
    if (x < 0 || y < 0 || z < 0 || x >= view.across || y >= view.high || z >= view.across)
        return 0.0f;
    const unsigned char* const texel = view.texels + ((static_cast<std::size_t>(z) * view.high + y) * view.across + x) * 4;
    return texel[1] ? thickWay(view, texel[0]) : 0.0f;
}

void givePart(const Part& part)
{
    g_screen.give4("SmokePart", 0.5f * (part.left + part.right), 0.5f * (part.low + part.high), 0.5f * (part.right - part.left), 0.5f * (part.high - part.low));
}

// Where the depth cannot be read. What a ray meets is worked out in layers across the view, small, each in a tile of its own; then they are drawn from the farthest to the nearest, and the depth
// buffer stops them where a wall is. Layers are thin where they are near, for there one sees where a wall cuts them off.
void drawLayers(ID3DXEffect* raw, const SmokeView& view, const Part& part, const scenedepth::Frame& frame, bool fine)
{
    enum { Most = kTiles * kTiles };
    const float        kNear = 4.0f;                        // openbf2_smoke.fx, SMOKE_NEAR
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
    // From within thick smoke nobody sees the layers that are three times as far as one sees into it.
    if (thickThere(view, g_eye) > 0.8f && thickThere(view, Vec3{ g_eye.x + c[8], g_eye.y + c[9], g_eye.z + c[10] }) > 0.8f)
        farthest = (std::min)(farthest, nearest + 3.2f * view.clear);
    if (farthest <= nearest)
        return;
    const int count = (std::min)((std::max)(static_cast<int>((farthest - nearest) / (fine ? 0.6f : 1.0f)) + 1, 4), fine ? static_cast<int>(Most) : 10);
    float corners[Most * 6][3];
    static const float kSides[6][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };
    for (int i = 0; i < count; ++i)
        for (int k = 0; k < 6; ++k)
        {
            float* const corner = corners[i * 6 + k];
            corner[0] = kSides[k][0];
            corner[1] = kSides[k][1];
            corner[2] = static_cast<float>(count - 1 - i);
        }
    // No more of a tile than a third of what the smoke covers on the screen.
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    const float across = std::floor((std::min)((std::max)(0.5f * (part.right - part.left) * width / 3.0f, 8.0f), static_cast<float>(kTileAcross)));
    const float up = std::floor((std::min)((std::max)(0.5f * (part.high - part.low) * height / 3.0f, 8.0f), static_cast<float>(kTileHigh)));
    const float* const projection = rendererGetRenderView()->getProjectionMatrixPtr()->m;
    g_screen.give4("SmokeSlices", std::log((farthest + kNear) / (nearest + kNear)) / (std::log(2.0f) * count), projection[10], projection[14], nearest + kNear);
    g_screen.give4("SmokeTile", across / kTileAcross, up / kTileHigh, 1.0f / across, 1.0f / up);
    g_screen.give4("SmokeSize", 1.0f / (kTiles * kTileAcross), 1.0f / (kTiles * kTileHigh), 1.0f / width, 1.0f / height);
    {
        scenedepth::Bracket aside(frame);
        raw->SetTexture("SmokeLayers", 0);
        aside.select(g_state.layers[0].surface);
        g_screen.pass("SmokeTiles", corners, count * 2);
        raw->SetTexture("SmokePicture", g_state.layers[0].texture);
        aside.select(g_state.layers[1].surface);
        g_screen.pass("SmokeSoft", corners, count * 2);
        raw->SetTexture("SmokePicture", 0);
    }
    raw->SetTexture("SmokeLayers", g_state.layers[1].texture);
    g_screen.pass("SmokeSlice", corners, count * 2);
    raw->SetTexture("SmokeLayers", 0);
}

// What both steps of its block and the picture need to know of a smoke. How many tracers glow in it.
int giveSmoke(ID3DXEffect* raw, const SmokeView& view, const Block& block, const scenedepth::Frame& frame)
{
    const float* const c = frame.camera;
    const D3DXVECTOR4  corners[4] = {
        D3DXVECTOR4(c[0] * frame.across, c[1] * frame.across, c[2] * frame.across, frame.zero),
        D3DXVECTOR4(c[4] * frame.up, c[5] * frame.up, c[6] * frame.up, frame.metres),
        D3DXVECTOR4(c[8], c[9], c[10], 4000.0f),
        D3DXVECTOR4(c[12], c[13], c[14], 0.0f) };
    raw->SetVectorArray("SmokeCorner", corners, 4);
    const float flat = 1.0f / (view.across * view.cell);
    g_screen.give4("SmokeBox", view.low[0], view.low[1], view.low[2], 0.0f);
    g_screen.give4("SmokeCells", flat, 1.0f / (view.high * view.cell), flat, 255.0f * view.wayStep);
    g_screen.give4("SmokeNow", view.front, 1.0f / (std::max)(view.edge, 0.05f), 3.0f * view.thick / ((std::max)(view.clear, 0.1f) * world::smoke::kDrawn), view.lasts);
    g_screen.give4("SmokeAll", view.allLow[0], view.allLow[1], view.allLow[2], 0.0f);
    g_screen.give4("SmokeAllSize", view.allHigh[0] - view.allLow[0], view.allHigh[1] - view.allLow[1], view.allHigh[2] - view.allLow[2], 0.0f);
    g_screen.give4("SmokeLow", view.boxLow[0], view.boxLow[1], view.boxLow[2], 0.0f);
    g_screen.give4("SmokeHigh", view.boxHigh[0], view.boxHigh[1], view.boxHigh[2], 0.0f);
    g_screen.give4("SmokeFrom", view.from[0], view.from[1], view.from[2], view.age);
    g_screen.give4("SmokeWind", view.wind[0], view.wind[1], block.about, view.rises);
    enum { Glows = 4 };
    D3DXVECTOR4 holeA[SmokeView::Holes], holeB[SmokeView::Holes], glowA[Glows], glowB[Glows];
    std::memset(glowA, 0, sizeof(glowA));
    std::memset(glowB, 0, sizeof(glowB));
    int glows = 0;
    for (int i = 0; i < SmokeView::Holes; ++i)
    {
        const SmokeHoleView& hole = view.hole[i < view.holes ? i : 0];
        holeA[i] = D3DXVECTOR4(hole.a[0], hole.a[1], hole.a[2], hole.radius);
        holeB[i] = D3DXVECTOR4(hole.b[0], hole.b[1], hole.b[2], i < view.holes ? hole.left : 0.0f);
        if (i >= view.holes || !(hole.glow > 0.05f) || glows == Glows)
            continue;
        glowA[glows] = D3DXVECTOR4(hole.a[0], hole.a[1], hole.a[2], hole.glow);
        glowB[glows++] = D3DXVECTOR4(hole.b[0], hole.b[1], hole.b[2], 0.0f);
    }
    raw->SetVectorArray("SmokeHoleA", holeA, SmokeView::Holes);
    raw->SetVectorArray("SmokeHoleB", holeB, SmokeView::Holes);
    raw->SetVectorArray("SmokeGlowA", glowA, Glows);
    raw->SetVectorArray("SmokeGlowB", glowB, Glows);
    g_screen.give4("SmokeStep", 0.1f, 1.0f / 80.0f, static_cast<float>(view.holes), 0.0f);
    raw->SetTexture("SmokeWays", block.ways);
    return glows;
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
        for (int way = 0; way < 256; ++way) one.byWay[way] = thickWay(view, way);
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
    if (!g_ask.count && !g_state.blocks.empty())
    {
        for (Block& one : g_state.blocks) drop(one);
        g_state.blocks.clear();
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
    g_draws = ready(device, frame.picture, slices);             // before there is any, too
    if (!g_draws || !g_ask.count)
        return g_draws;
    const float* const c = frame.camera;
    // The farthest first.
    struct Drawn { const SmokeView* view; Part part; float away; Block* block; };
    std::vector<Drawn> views;
    Part whole = { 1.0f, 1.0f, -1.0f, -1.0f };
    for (int i = 0; i < g_ask.count; ++i)
    {
        const SmokeView& view = g_ask.views[i];
        const Drawn one = { &view, partOf(view, frame, toSun), 0.0f, 0 };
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

    for (Block& one : g_state.blocks) one.wanted = false;
    g_state.blocks.reserve(g_state.blocks.size() + views.size());           // they stay where they are while they are drawn
    for (Drawn& one : views)
        if ((one.block = blockOf(device, *one.view)) != 0)
        {
            one.block->wanted = true;
            const float passed = (std::min)((std::max)(one.view->age - one.block->seen, 0.0f), 0.25f);
            one.block->about += 4.0f * passed * ((std::min)(thickThere(*one.view, g_eye), 1.0f) - one.block->about);
            one.block->seen = one.view->age;
        }
    views.erase(std::remove_if(views.begin(), views.end(), [](const Drawn& one) { return !one.block; }), views.end());
    const bool  shadows = geom::sunshadows::holdLevel();
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    const float smallX = slices ? 1.0f : 1.0f / g_state.across, smallY = slices ? 1.0f : 1.0f / g_state.high;
    const Vec3& sun = geom::g_LightManager->getEffectSunColor();
    const Vec3& shade = geom::g_LightManager->getEffectShadowColor();

    ID3DXEffect* const raw = g_screen.raw();
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    g_screen.give4("SmokeSun", sun.x, sun.y, sun.z, 0.0f);
    g_screen.give4("SmokeShade", shade.x, shade.y, shade.z, 0.5f);
    g_screen.give4("SmokeSunWay", toSun.x, toSun.y, toSun.z, shadows ? 1.0f : 0.0f);
    if (shadows) geom::sunshadows::applyTo(raw);
    raw->SetTexture("SmokeNoise", g_state.noise);

    // Smoke moves slowly: a block is good for a thirtieth of a second, or for one picture while more of it comes out. The oldest first, and no more than three in a picture.
    {
        std::vector<Drawn*> old;
        for (Drawn& one : views)
        {
            const float since = one.block->age < 0.0f ? 1.0e6f : std::fabs(one.view->age - one.block->age);
            if (since > (one.view->front < one.view->reach - 0.01f ? 0.012f : 0.033f)) old.push_back(&one);
        }
        std::sort(old.begin(), old.end(), [](const Drawn* a, const Drawn* b) { return a->view->age - a->block->age > b->view->age - b->block->age; });
        std::size_t most = 3;
        for (const Drawn* one : old) most += one->block->age < 0.0f ? 1 : 0;            // new ones at once
        if (old.size() > most) old.resize(most);
        if (!old.empty())
        {
            scenedepth::Bracket aside(frame);
            const Part          all = { -1.0f, -1.0f, 1.0f, 1.0f };
            givePart(all);
            g_screen.give4("SmokeSize", 1.0f / kBlock, 1.0f / kBlock, 1.0f / kBlock, 1.0f / kBlock);
            for (Drawn* const one : old)
            {
                giveSmoke(raw, *one->view, *one->block, frame);
                raw->SetTexture("SmokeBlock", 0);
                aside.select(g_state.filled.surface);
                g_screen.pass("FillBlock");
                raw->SetTexture("SmokeBlock", g_state.filled.texture);
                aside.select(one->block->lit.surface);
                g_screen.pass("LightBlock");
                one->block->age = one->view->age;
            }
            raw->SetTexture("SmokeBlock", 0);
        }
    }

    std::unique_ptr<scenedepth::Bracket> scene;
    if (!slices)
    {
        scene.reset(new scenedepth::Bracket(frame));
        scene->select(g_state.little[0].surface);
        device->Clear(0, 0, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
    }
    raw->SetTexture("SceneDepth", frame.depth);
    g_screen.give4("SmokeSize", smallX, smallY, smallX, smallY);
    for (const Drawn& one : views)
    {
        if (one.block->age < 0.0f)
            continue;
        const SmokeView* const view = one.view;
        const int              glows = giveSmoke(raw, *view, *one.block, frame);
        givePart(one.part);
        D3DXVECTOR4 lamps[8], lights[8];
        std::memset(lamps, 0, sizeof(lamps));
        std::memset(lights, 0, sizeof(lights));
        const int lit = lampsOf(*view, lamps, lights);
        g_screen.give4("SmokeColour", one.block->colour[0], one.block->colour[1], one.block->colour[2], static_cast<float>(lit));
        g_screen.give4("SmokeStep", fine ? 0.16f : 0.24f, fine ? 1.0f / 60.0f : 1.0f / 40.0f, static_cast<float>(view->holes), static_cast<float>(glows));
        raw->SetVectorArray("SmokeLamp", lamps, 8);
        raw->SetVectorArray("SmokeLampLight", lights, 8);
        raw->SetTexture("SmokeBlock", one.block->lit.texture);
        if (slices) drawLayers(raw, *view, one.part, frame, fine);
        else g_screen.pass("SmokeMarch");
    }
    raw->SetTexture("SmokeWays", 0);                        // the effect keeps no reference
    raw->SetTexture("SmokeBlock", 0);
    if (!slices)
    {
        // What the steps of a ray leave to chance is gone after this, then it goes into the picture.
        givePart(whole);
        raw->SetTexture("SmokePicture", g_state.little[0].texture);
        scene->select(g_state.little[1].surface);
        device->Clear(0, 0, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.0f, 0);
        g_screen.pass("SmokeSmooth");
        raw->SetTexture("SmokePicture", g_state.little[1].texture);
        g_screen.give4("SmokeSize", 1.0f / width, 1.0f / height, smallX, smallY);
        scene->select(frame.target);
        g_screen.pass("SmokeApply");
        raw->SetTexture("SmokePicture", 0);
    }
    raw->SetTexture("SmokeNoise", 0);
    raw->SetTexture("SceneDepth", 0);

    for (std::size_t i = 0; i < g_state.blocks.size();)     // those of smoke that is gone, or out of the picture
        if (g_state.blocks[i].wanted || g_state.blocks.size() <= static_cast<std::size_t>(g_ask.count)) ++i;
        else
        {
            drop(g_state.blocks[i]);
            g_state.blocks.erase(g_state.blocks.begin() + i);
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
    for (Block& one : g_state.blocks) drop(one);
    g_state.blocks.clear();
    if (g_noise.work.valid()) g_noise.work.get();
    releaseCom(g_state.noise);
    scenedepth::drop(g_state.filled);
    for (scenedepth::Picture& one : g_state.little) scenedepth::drop(one);
    for (scenedepth::Picture& one : g_state.layers) scenedepth::drop(one);
    g_screen.release();
    g_state.made = D3DSURFACE_DESC();
    g_state.failed = false;
}

} // namespace smokevolumes
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
