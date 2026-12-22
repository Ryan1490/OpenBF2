// [CHOSEN, not recovered] See WeatherFx.h and docs/weather.md: the maps of the roofs, the sky, rain, snow and lightning.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "WeatherFx.h"

#include "../SunShadows.h"
#include "../XpLightManager.h"

#include "../../Game/Objects/IPlayer.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/ShaderParameter.h"
#include "../../RendDX9/Texture.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginEntry.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
extern IBase* playerManager;
namespace dx9rend {
extern void* g_raShaderConstants;       // RenderQueues.cpp
extern void* g_rendererBase;
extern void* g_shaderManager;
void  vertexDeclarationBind(void* wrapper);
void* effectD3dxHandle(void* effect);
void  rendererDrawPrimitive(unsigned int primCount, unsigned int type, unsigned int startVertex);
void  rendererDrawPrimitiveUP(unsigned int primCount, const void* data, unsigned int stride, unsigned int type);
}
namespace geom {
namespace weatherfx {

void forgetState();                     // WeatherFx.cpp

namespace {

const unsigned int kRoofSampler = 12;   // openbf2_weather.fxh
const unsigned int kDropSampler = 11;
const int    kConstants  = 6;           // WeatherData
const int    kRoofSide   = 2048;        // texels of each of the two maps, which lie side by side
const float  kNearHalf   = 96.0f;       // metres around the camera; the furthest drop is 55 away
const float  kNearSlack  = 24.0f;       // metres the camera goes before it is drawn again
const double kLevelEvery = 8.0;         // seconds between two drawings of the level's map after something was destroyed
const int    kDropSide   = 256;
const int    kDrops      = 9000;        // of a layer at most
const D3DFORMAT kNoColour = static_cast<D3DFORMAT>(MAKEFOURCC('N', 'U', 'L', 'L'));

struct DropCorner
{
    float corner[3];
    float seed[4];                      // where in the box; its turn when more fall
};

struct BoltCorner
{
    float from[3], to[3], side[3];
};

struct Roof
{
    bool  valid;
    float centre[2], half;
};

struct State
{
    State() : failed(false), colour(0), depth(0), depthTexture(0), drops(0), corners(0), effect(0), dropDeclaration(0),
              boltDeclaration(0), quadDeclaration(0), levelChanges(0), levelDrawn(0.0), top(0.0f), depthScale(0.001f), known(false),
              time(0.0), serial(0), any(false), eyeKnown(false), began(0), mix(1.0f)
    {
        std::memset(roofs, 0, sizeof(roofs));
        std::memset(constants, 0, sizeof(constants));
        std::memset(fallen, 0, sizeof(fallen));
        std::memset(drift, 0, sizeof(drift));
        std::memset(from, 0, sizeof(from));
        std::memset(to, 0, sizeof(to));
    }

    bool                    failed;
    IDirect3DSurface9*      colour;
    IDirect3DSurface9*      depth;
    IDirect3DTexture9*      depthTexture;
    IDirect3DTexture9*      drops;
    IDirect3DVertexBuffer9* corners;
    dx9rend::Effect*        effect;
    void*                   dropDeclaration;
    void*                   boltDeclaration;
    void*                   quadDeclaration;
    Roof                    roofs[2];       // near, level
    unsigned int            levelChanges;
    double                  levelDrawn;
    float                   top, depthScale;
    bool                    known;          // the two above are of this level
    double                  time;
    float                   constants[kConstants][4];
    unsigned int            serial;
    bool                    any;            // some effect has been given something else than zeros
    std::unordered_map<void*, unsigned int> applied;

    bool                    eyeKnown;
    Vec3                    eye, eyeSpeed;
    double                  fallen[3];      // metres that the drops have gone, along each axis
    double                  drift[2];       // of the clouds
    uint32_t                began;          // of the change the sky shows
    float                   from[5], to[5]; // before, after, passed, and where from
    float                   mix;
} g_draw;

inline IDirect3DDevice9* device()
{
    return dx9rend::g_rendererBase ? static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device : 0;
}
template <typename T> void releaseCom(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}
inline float bounded(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

float chance(unsigned int& state)
{
    state = state * 1664525u + 1013904223u;
    return static_cast<float>((state ^ (state >> 13)) >> 8 & 0xFFFFFF) / 16777216.0f;
}

// ---- what is made once ----------------------------------------------------------------------------------

float lattice(int x, int y, int cells)
{
    unsigned int n = static_cast<unsigned int>((x + cells) % cells) * 374761393u + static_cast<unsigned int>((y + cells) % cells) * 668265263u
                   + static_cast<unsigned int>(cells) * 2246822519u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
}

// Clouds of any size that go on at the edges.
float noise(float u, float v)
{
    float sum = 0.0f, share = 0.5f, all = 0.0f;
    for (int cells = 4; cells <= 64; cells *= 2, share *= 0.55f)
    {
        const float x = u * cells, y = v * cells;
        const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
        float fx = x - cx, fy = y - cy;
        fx = fx * fx * (3.0f - 2.0f * fx);
        fy = fy * fy * (3.0f - 2.0f * fy);
        const float low = lattice(cx, cy, cells) + (lattice(cx + 1, cy, cells) - lattice(cx, cy, cells)) * fx;
        const float high = lattice(cx, cy + 1, cells) + (lattice(cx + 1, cy + 1, cells) - lattice(cx, cy + 1, cells)) * fx;
        sum += share * (low + (high - low) * fy);
        all += share;
    }
    return bounded((sum / all - 0.5f) * 1.7f + 0.5f, 0.0f, 1.0f);
}

bool makeDrops()
{
    struct Texel { float lean[2], drop, cloud; };
    std::vector<Texel> texels(kDropSide * kDropSide);
    for (int y = 0; y < kDropSide; ++y)
        for (int x = 0; x < kDropSide; ++x)
        {
            Texel& one = texels[y * kDropSide + x];
            one.lean[0] = one.lean[1] = one.drop = 0.0f;
            one.cloud = noise(static_cast<float>(x) / kDropSide, static_cast<float>(y) / kDropSide);
        }
    unsigned int seed = 14;
    for (int i = 0; i < 420; ++i)
    {
        const float cx = chance(seed) * kDropSide, cy = chance(seed) * kDropSide;
        const float size = chance(seed);
        const float radius = 1.6f + 7.0f * size * size * size;
        const int reach = static_cast<int>(radius) + 1;
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx)
            {
                const int px = static_cast<int>(cx) + dx, py = static_cast<int>(cy) + dy;
                const float ax = (px + 0.5f - cx) / radius, ay = (py + 0.5f - cy) / radius;
                const float away = std::sqrt(ax * ax + ay * ay);
                if (away >= 1.0f)
                    continue;
                Texel& one = texels[((py + kDropSide) % kDropSide) * kDropSide + (px + kDropSide) % kDropSide];
                one.lean[0] = ax;
                one.lean[1] = ay;
                one.drop = bounded((1.0f - away) * 3.0f, 0.0f, 1.0f);
            }
    }

    if (FAILED(device()->CreateTexture(kDropSide, kDropSide, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_draw.drops, 0)))
        return false;
    int side = kDropSide;
    for (unsigned int level = 0; level < g_draw.drops->GetLevelCount(); ++level, side = std::max(1, side / 2))
    {
        D3DLOCKED_RECT locked;
        if (FAILED(g_draw.drops->LockRect(level, &locked, 0, 0)))
            return false;
        for (int y = 0; y < side; ++y)
        {
            unsigned int* const row = reinterpret_cast<unsigned int*>(static_cast<unsigned char*>(locked.pBits) + y * locked.Pitch);
            for (int x = 0; x < side; ++x)
            {
                const Texel& one = texels[y * side + x];
                const unsigned int r = static_cast<unsigned int>(bounded(one.lean[0] * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f);
                const unsigned int g = static_cast<unsigned int>(bounded(one.lean[1] * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f);
                const unsigned int b = static_cast<unsigned int>(one.drop * 255.0f + 0.5f);
                const unsigned int a = static_cast<unsigned int>(one.cloud * 255.0f + 0.5f);
                row[x] = a << 24 | r << 16 | g << 8 | b;
            }
        }
        g_draw.drops->UnlockRect(level);
        if (side > 1)                       // the next one: four of these make one
        {
            const int half = side / 2;
            std::vector<Texel> smaller(half * half);
            for (int y = 0; y < half; ++y)
                for (int x = 0; x < half; ++x)
                {
                    const Texel* const four[4] = { &texels[2 * y * side + 2 * x], &texels[2 * y * side + 2 * x + 1],
                                                   &texels[(2 * y + 1) * side + 2 * x], &texels[(2 * y + 1) * side + 2 * x + 1] };
                    Texel sum = Texel();
                    for (int k = 0; k < 4; ++k)
                    {
                        sum.lean[0] += 0.25f * four[k]->lean[0];
                        sum.lean[1] += 0.25f * four[k]->lean[1];
                        sum.drop += 0.25f * four[k]->drop;
                        sum.cloud += 0.25f * four[k]->cloud;
                    }
                    smaller[y * half + x] = sum;
                }
            texels.swap(smaller);
        }
    }
    return true;
}

bool makeCorners()
{
    if (FAILED(device()->CreateVertexBuffer(kDrops * 6 * sizeof(DropCorner), D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, &g_draw.corners, 0)))
        return false;
    void* room = 0;
    if (FAILED(g_draw.corners->Lock(0, 0, &room, 0)))
        return false;
    static const float kAcross[6] = { -1, 1, -1, -1, 1, 1 }, kAlong[6] = { -1, -1, 1, 1, -1, 1 };
    DropCorner* corner = static_cast<DropCorner*>(room);
    unsigned int seed = 7;
    for (int i = 0; i < kDrops; ++i)
    {
        const float place[3] = { chance(seed), chance(seed), chance(seed) };
        for (int k = 0; k < 6; ++k, ++corner)
        {
            corner->corner[0] = kAcross[k];
            corner->corner[1] = kAlong[k];
            corner->corner[2] = 0.0f;
            std::memcpy(corner->seed, place, sizeof(place));
            corner->seed[3] = static_cast<float>(i) / kDrops;
        }
    }
    g_draw.corners->Unlock();
    return true;
}

bool makeRoofs()
{
    IDirect3DDevice9* const d3d = device();
    if (FAILED(d3d->CreateRenderTarget(2 * kRoofSide, kRoofSide, kNoColour, D3DMULTISAMPLE_NONE, 0, FALSE, &g_draw.colour, 0))
        && FAILED(d3d->CreateRenderTarget(2 * kRoofSide, kRoofSide, D3DFMT_R5G6B5, D3DMULTISAMPLE_NONE, 0, FALSE, &g_draw.colour, 0)))
        return false;
    return SUCCEEDED(d3d->CreateTexture(2 * kRoofSide, kRoofSide, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24X8, D3DPOOL_DEFAULT,
                                        &g_draw.depthTexture, 0))
        && SUCCEEDED(g_draw.depthTexture->GetSurfaceLevel(0, &g_draw.depth));
}

bool readyEffect()
{
    if (!g_draw.effect)
    {
        g_draw.effect = static_cast<dx9rend::Effect*>(
            dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_weather"));
        const D3DVERTEXELEMENT9 drops[] = {
            { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
            { 0, 12, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
            D3DDECL_END()
        };
        const D3DVERTEXELEMENT9 bolts[] = {
            { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
            { 0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
            { 0, 24, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 },
            D3DDECL_END()
        };
        const D3DVERTEXELEMENT9 quad[] = { drops[0], D3DDECL_END() };
        g_draw.dropDeclaration = dx9rend::vertexDeclarationCreate(drops);
        g_draw.boltDeclaration = dx9rend::vertexDeclarationCreate(bolts);
        g_draw.quadDeclaration = dx9rend::vertexDeclarationCreate(quad);
    }
    return g_draw.effect && dx9rend::effectD3dxHandle(g_draw.effect) && g_draw.dropDeclaration && g_draw.boltDeclaration
        && g_draw.quadDeclaration;
}

bool ready()
{
    if (g_draw.failed || !device())
        return false;
    if (!readyEffect() || (!g_draw.drops && !makeDrops()) || (!g_draw.corners && !makeCorners()) || (!g_draw.depth && !makeRoofs()))
    {
        g_draw.failed = true;               // until the device is reset or the level ends
        ::renddx9abi::logf("Weather: the graphics card has no room for it, or its shaders are missing; it is not drawn");
    }
    return !g_draw.failed;
}

// ---- the roofs --------------------------------------------------------------------------------------------

// `side` 0 for the left half of the texture, 1 for the right one.
void drawRoof(int side)
{
    Roof& roof = g_draw.roofs[side];
    const float half = roof.half, shift = side ? 0.5f : -0.5f;
    Mat4 matrix = Mat4::getIdentity();
    matrix.m[0] = 0.5f / half;
    matrix.m[5] = 0.0f;
    matrix.m[6] = -g_draw.depthScale;
    matrix.m[9] = 1.0f / half;
    matrix.m[10] = 0.0f;
    matrix.m[12] = shift - 0.5f * roof.centre[0] / half;
    matrix.m[13] = -roof.centre[1] / half;
    matrix.m[14] = g_draw.top * g_draw.depthScale;

    const D3DRECT all = { side * kRoofSide, 0, (side + 1) * kRoofSide, kRoofSide };
    const RECT whole = { all.x1, all.y1, all.x2, all.y2 };
    device()->SetScissorRect(&whole);           // the one of the other half would hold back the clearing
    dx9rend::stateManagerClear(D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0, 1, &all);
    const RECT inside = { all.x1 + 2, 2, all.x2 - 2, kRoofSide - 2 };
    device()->SetScissorRect(&inside);
    const float low[2] = { roof.centre[0] - half, roof.centre[1] - half };
    const float high[2] = { roof.centre[0] + half, roof.centre[1] + half };
    sunshadows::drawFromAbove(matrix, low, high, 2.0f * half / kRoofSide, g_draw.depthScale);
    roof.valid = true;
}

void placeRoofs(const Vec3& eye)
{
    if (!g_draw.known)
    {
        float low[3], high[3];
        if (!sunshadows::readyFromAbove() || !sunshadows::groundOf(low, high))
        {
            low[0] = low[2] = -2048.0f;
            high[0] = high[2] = 2048.0f;
            low[1] = -200.0f;
            high[1] = 1200.0f;
        }
        g_draw.top = high[1] + 20.0f;
        g_draw.depthScale = 1.0f / (g_draw.top - low[1] + 100.0f);
        Roof& level = g_draw.roofs[1];
        level.centre[0] = 0.5f * (low[0] + high[0]);
        level.centre[1] = 0.5f * (low[2] + high[2]);
        level.half = 0.5f * std::max(high[0] - low[0], high[2] - low[2]) + 8.0f;
        level.valid = g_draw.roofs[0].valid = false;
        g_draw.known = true;
    }
    Roof& near1 = g_draw.roofs[0];
    if (!near1.valid || std::fabs(eye.x - near1.centre[0]) > kNearSlack || std::fabs(eye.z - near1.centre[1]) > kNearSlack)
    {
        near1.half = kNearHalf;
        const float step = 4.0f * kNearHalf / kRoofSide;
        near1.centre[0] = std::floor(eye.x / step + 0.5f) * step;
        near1.centre[1] = std::floor(eye.z / step + 0.5f) * step;
        near1.valid = false;
    }
}

void bindMaps()
{
    IDirect3DDevice9* const d3d = device();
    d3d->SetTexture(kRoofSampler, g_draw.depthTexture);
    d3d->SetSamplerState(kRoofSampler, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(kRoofSampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(kRoofSampler, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d3d->SetSamplerState(kRoofSampler, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d3d->SetSamplerState(kRoofSampler, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d3d->SetTexture(kDropSampler, g_draw.drops);
    d3d->SetSamplerState(kDropSampler, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(kDropSampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(kDropSampler, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(kDropSampler, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d3d->SetSamplerState(kDropSampler, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}

void fillConstants()
{
    float (&c)[kConstants][4] = g_draw.constants;
    for (int side = 0; side < 2; ++side)
    {
        const Roof& roof = g_draw.roofs[side];
        c[side][0] = 0.25f / roof.half;
        c[side][1] = -0.5f / roof.half;
        c[side][2] = (side ? 0.75f : 0.25f) + 0.25f / kRoofSide - 0.25f * roof.centre[0] / roof.half;
        c[side][3] = 0.5f + 0.5f / kRoofSide + 0.5f * roof.centre[1] / roof.half;
    }
    c[2][0] = -g_draw.depthScale;
    c[2][1] = g_draw.top * g_draw.depthScale;
    c[2][2] = 0.5f / kRoofSide;
    c[2][3] = 1.0f;
    c[3][0] = g_look.levels.rain;
    c[3][1] = g_look.levels.snow;
    c[3][2] = settings().surfaces ? g_look.wet : 0.0f;
    c[3][3] = settings().surfaces ? g_look.cover : 0.0f;
    c[4][0] = static_cast<float>(std::fmod(g_draw.time, 1000.0));
    c[4][1] = g_look.windX;
    c[4][2] = g_look.windZ;
    c[4][3] = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(444));    // what cameraIsUnderWater goes by
    for (int k = 0; k < 3; ++k)
        c[5][k] = g_look.haze[k];
    c[5][3] = (1.0f + 2.5f * g_draw.roofs[1].half / kRoofSide) * g_draw.depthScale;
}

// ---- the parameters of the effect ----------------------------------------------------------------------------

void give(const char* name, const void* value)
{
    if (dx9rend::ShaderParameter* const parameter = dx9rend::effectGetShaderParameterBorrowedTyped(g_draw.effect, std::string(name)))
        parameter->setValue(value, 0);
}

void give4(const char* name, float x, float y, float z, float w)
{
    const float value[4] = { x, y, z, w };
    give(name, value);
}

void giveView(dx9rend::IRenderView* view)
{
    const Mat4& camera = *view->getViewMatrixPtr();
    const Mat4& projection = *view->getProjectionMatrixPtr();
    give("WeatherView", view->getViewProjectionMatrixPtr());
    D3DSURFACE_DESC target;
    float height = 1080.0f;
    if (IDirect3DSurface9* const surface = dx9rend::stateManagerGetRenderTarget(0))
        if (SUCCEEDED(surface->GetDesc(&target)))
            height = static_cast<float>(target.Height);
    give4("WeatherEye", camera.m[12], camera.m[13], camera.m[14], 2.0f / (projection.m[5] * height));
    ID3DXEffect* const raw = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_draw.effect));
    const float across = 1.0f / projection.m[0], up = 1.0f / projection.m[5];
    const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(camera.m[0] * across, camera.m[1] * across, camera.m[2] * across, 0.0f),
                                  D3DXVECTOR4(camera.m[4] * up, camera.m[5] * up, camera.m[6] * up, 0.0f),
                                  D3DXVECTOR4(camera.m[8], camera.m[9], camera.m[10], 0.0f) };
    raw->SetVectorArray("WeatherRays", rays, 3);
    give("fogColor", dx9rend::raShaderConstantsAt(0xBC));
    give("fogRange", dx9rend::raShaderConstantsAt(0xA8));
}

// The sky shows one change of the weather at a time. When another takes its place, it goes over to that one by itself.
void followSky()
{
    const weather::State& state = current()->state();
    if (state.began != g_draw.began || g_draw.to[4] == 0.0f)
    {
        const bool first = g_draw.to[4] == 0.0f;
        // Halfway from one to the next already: what is seen most stays.
        if (g_draw.mix > 0.5f)
            std::memcpy(g_draw.from, g_draw.to, sizeof(g_draw.from));
        g_draw.began = state.began;
        g_draw.mix = first ? 1.0f : 0.0f;
    }
    g_draw.mix = std::min(1.0f, g_draw.mix + static_cast<float>(g_look.seconds) / 8.0f);
    const float angle = state.after.from * 3.14159265f / 180.0f;
    g_draw.to[0] = state.before.cloud;
    g_draw.to[1] = state.after.cloud;
    g_draw.to[2] = current()->front();
    g_draw.to[3] = std::sin(angle);
    g_draw.to[4] = std::cos(angle);
    if (g_draw.to[4] == 0.0f)
        g_draw.to[4] = 1.0e-6f;
}

// ---- lightning --------------------------------------------------------------------------------------------------

void addPiece(std::vector<BoltCorner>& corners, const Vec3& a, const Vec3& b, float width, float light)
{
    static const float kSide[6] = { -1, 1, -1, -1, 1, 1 };
    static const bool kFar[6] = { false, false, true, true, false, true };
    for (int k = 0; k < 6; ++k)
    {
        const Vec3& here = kFar[k] ? b : a;
        BoltCorner one = { { here.x, here.y, here.z }, { here.x + b.x - a.x, here.y + b.y - a.y, here.z + b.z - a.z },
                           { kSide[k], width, light } };
        corners.push_back(one);
    }
}

// From a to b in `depth` halvings, each bent aside, with arms that grow out of the first ones.
void addBranch(std::vector<BoltCorner>& corners, const Vec3& a, const Vec3& b, int depth, float width, float light, unsigned int& seed,
               int arms)
{
    if (depth == 0)
    {
        addPiece(corners, a, b, width, light);
        return;
    }
    const float length = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
    const float bend = 0.16f * length;
    const Vec3 middle = { 0.5f * (a.x + b.x) + (2.0f * chance(seed) - 1.0f) * bend,
                          0.5f * (a.y + b.y) + (chance(seed) - 0.5f) * 0.3f * bend,
                          0.5f * (a.z + b.z) + (2.0f * chance(seed) - 1.0f) * bend };
    addBranch(corners, a, middle, depth - 1, width, light, seed, arms);
    addBranch(corners, middle, b, depth - 1, width, light, seed, arms);
    if (arms > 0 && depth >= 3 && chance(seed) < 0.6f)
    {
        const float reach = 0.45f + 0.4f * chance(seed);
        const Vec3 end = { middle.x + (middle.x - a.x) * reach + (2.0f * chance(seed) - 1.0f) * 0.35f * length,
                           middle.y - 0.5f * std::fabs(b.y - a.y) * reach,
                           middle.z + (middle.z - a.z) * reach + (2.0f * chance(seed) - 1.0f) * 0.35f * length };
        addBranch(corners, middle, end, depth - 2, 0.55f * width, 0.45f * light, seed, arms - 1);
    }
}

void drawBolts(dx9rend::IRenderView* view)
{
    static std::vector<BoltCorner> corners;
    corners.clear();
    const Vec3 eye = *reinterpret_cast<const Vec3*>(&view->getViewMatrixPtr()->m[12]);
    const float furthest = 0.8f * view->getFarPlane();
    for (size_t i = 0; i < bolts().size(); ++i)
    {
        const Bolt& bolt = bolts()[i];
        if (bolt.inside)
            continue;
        unsigned int seed = bolt.number;
        Vec3 low = bolt.place, high = bolt.place;
        low.y = g_draw.top - 1.0f / g_draw.depthScale + 60.0f;      // the ground hides what is under it
        high.y = std::max(g_draw.top + 150.0f, eye.y + 450.0f);
        high.x += (chance(seed) - 0.5f) * 260.0f;
        high.z += (chance(seed) - 0.5f) * 260.0f;
        const float x = low.x - eye.x, z = low.z - eye.z;
        const float distance = std::sqrt(x * x + z * z + 1.0f);
        const float haze = 0.35f + 0.65f * std::exp(-distance / 1500.0f);
        const size_t first = corners.size();
        addBranch(corners, high, low, 6, 5.0f, bolt.light * haze, seed, 2);
        // Beyond the furthest that is drawn, it is brought near along the line of sight.
        const float nearer = distance > furthest ? furthest / distance : 1.0f;
        for (size_t k = first; k < corners.size() && nearer < 1.0f; ++k)
            for (int axis = 0; axis < 3; ++axis)
            {
                const float at = axis == 0 ? eye.x : axis == 1 ? eye.y : eye.z;
                corners[k].from[axis] = at + (corners[k].from[axis] - at) * nearer;
                corners[k].to[axis] = at + (corners[k].to[axis] - at) * nearer;
            }
    }
    if (corners.empty())
        return;
    dx9rend::effectSetTechniqueByName(g_draw.effect, std::string("WeatherBolt"));
    dx9rend::vertexDeclarationBind(g_draw.boltDeclaration);
    dx9rend::effectBegin(g_draw.effect);
    dx9rend::effectBeginPass(g_draw.effect, 0);
    dx9rend::rendererDrawPrimitiveUP(static_cast<unsigned int>(corners.size() / 3), &corners[0], sizeof(BoltCorner), D3DPT_TRIANGLELIST);
    dx9rend::effectEnd(g_draw.effect);
}

// ---- rain and snow --------------------------------------------------------------------------------------------------

struct Layer
{
    float box[3];
    int   drops;
    float width;                        // half of it, metres
    float solid;
};
const Layer kRain[3] = { { { 14, 10, 14 }, 5000, 0.0016f, 0.32f }, { { 42, 24, 42 }, 9000, 0.0035f, 0.3f }, { { 110, 50, 110 }, 9000, 0.010f, 0.24f } };
const Layer kSnow[3] = { { { 12, 9, 12 }, 3500, 0.008f, 0.85f }, { { 38, 22, 38 }, 9000, 0.014f, 0.8f }, { { 104, 46, 104 }, 9000, 0.032f, 0.7f } };

// 0 on foot, 1 inside a vehicle, 2 from outside.
int seenFrom()
{
    world::IPlayer* const player =
        playerManager ? reinterpret_cast<world::PlayerManager*>(playerManager)->getLocalHumanPlayer() : 0;
    if (!player || !player->hasFirstPersonView())
        return 2;
    return player->getVehicle() && player->getVehicle() != player->getDefaultVehicle() ? 1 : 0;
}

void drawLayers(const Vec3& eye, bool snow, float amount, int from)
{
    const float share = snow ? 1.0f + 1.4f * g_look.levels.wind / 14.0f : 1.0f;
    const Vec3 fall = { g_look.windX * (snow ? 0.8f : 0.55f), snow ? -1.4f * share : -9.0f, g_look.windZ * (snow ? 0.8f : 0.55f) };
    const float taken = snow ? 0.006f : 0.021f;     // seconds that the picture is exposed
    const Vec3 streak = { (fall.x - g_draw.eyeSpeed.x) * taken, (fall.y - g_draw.eyeSpeed.y) * taken, (fall.z - g_draw.eyeSpeed.z) * taken };
    const Layer* const layers = snow ? kSnow : kRain;
    float shade[3];
    for (int k = 0; k < 3; ++k)
        shade[k] = std::min(1.0f, g_look.haze[k] * (snow ? 1.12f : 0.95f) + (snow ? 0.06f : 0.07f));
    // Fewer drops are drawn thicker, and hide as much.
    const float shareDrawn = bounded(settings().drops, 0.25f, 1.0f);
    static const float kNearest[3] = { 0.25f, 2.2f, 0.7f }, kWhole[3] = { 0.8f, 3.6f, 1.6f };
    for (int i = 0; i < 3; ++i)
    {
        const Layer& layer = layers[i];
        const double at[3] = { eye.x, eye.y, eye.z };
        float shift[3];
        for (int axis = 0; axis < 3; ++axis)
        {
            const double turns = (g_draw.fallen[axis] - at[axis]) / layer.box[axis];
            shift[axis] = static_cast<float>(turns - std::floor(turns));
        }
        give4("WeatherFallBox", layer.box[0], layer.box[1], layer.box[2], snow ? 1.0f : 0.0f);
        give4("WeatherFallShift", shift[0], shift[1], shift[2], static_cast<float>(std::fmod(g_draw.time, 5000.0)));
        give4("WeatherFallStreak", streak.x, streak.y, streak.z, layer.width / std::sqrt(shareDrawn));
        give4("WeatherFallShade", shade[0], shade[1], shade[2], std::min(1.0f, layer.solid / std::sqrt(shareDrawn)));
        const float reach = amount * shareDrawn * (1.0f + 1.0f / 12.0f);
        give4("WeatherFallReach", reach, i ? std::max(kNearest[from], 0.2f * layer.box[0]) : kNearest[from],
              i ? std::max(kWhole[from], 0.35f * layer.box[0]) : kWhole[from], g_draw.roofs[0].valid ? 1.0f : 0.0f);
        const int drops = std::min(layer.drops, static_cast<int>(reach * layer.drops) + 1);
        dx9rend::effectBegin(g_draw.effect);
        dx9rend::effectBeginPass(g_draw.effect, 0);
        dx9rend::rendererDrawPrimitive(static_cast<unsigned int>(2 * drops), D3DPT_TRIANGLELIST, 0);
        dx9rend::effectEnd(g_draw.effect);
    }
}

} // anonymous namespace

void prepareLevel()
{
    if (sunshadows::supported() && device() && readyEffect() && !g_draw.drops)
        makeDrops();
}

void drawRoofs()
{
    if (!active() || !ready())
    {
        if (g_draw.any)                     // one last time: everything goes back to zero
        {
            std::memset(g_draw.constants, 0, sizeof(g_draw.constants));
            ++g_draw.serial;
            g_draw.any = false;
        }
        g_look.shown = g_look.shown && !g_draw.failed;
        g_draw.eyeKnown = false;
        return;
    }
    const double seconds = g_look.seconds;
    g_draw.time += seconds;
    const Vec3 eye = *reinterpret_cast<const Vec3*>(&dx9rend::rendererGetRenderView()->getViewMatrixPtr()->m[12]);
    const Vec3 still = { 0.0f, 0.0f, 0.0f };
    if (seconds > 0.0)
    {
        g_draw.eyeSpeed = still;
        if (g_draw.eyeKnown)
        {
            const float pace = 1.0f / static_cast<float>(seconds);
            const Vec3 speed = { (eye.x - g_draw.eye.x) * pace, (eye.y - g_draw.eye.y) * pace, (eye.z - g_draw.eye.z) * pace };
            const float squared = speed.x * speed.x + speed.y * speed.y + speed.z * speed.z;
            if (squared < 250.0f * 250.0f)          // or it is somewhere else now
            {
                const float most = squared > 60.0f * 60.0f ? 60.0f / std::sqrt(squared) : 1.0f;
                g_draw.eyeSpeed.x = speed.x * most;
                g_draw.eyeSpeed.y = speed.y * most;
                g_draw.eyeSpeed.z = speed.z * most;
            }
        }
    }
    g_draw.eye = eye;
    g_draw.eyeKnown = true;
    g_draw.drift[0] = std::fmod(g_draw.drift[0] + (0.0016 + 0.0004 * std::fabs(g_look.windX)) * (g_look.windX > 0 ? -1 : 1) * seconds, 1000.0);
    g_draw.drift[1] = std::fmod(g_draw.drift[1] + (0.0008 + 0.0004 * std::fabs(g_look.windZ)) * (g_look.windZ > 0 ? -1 : 1) * seconds, 1000.0);
    followSky();

    const unsigned int changes = sunshadows::changesOfLevel();
    if (changes != g_draw.levelChanges)
    {
        g_draw.levelChanges = changes;
        g_draw.roofs[0].valid = false;
        if (g_draw.time - g_draw.levelDrawn > kLevelEvery)
            g_draw.roofs[1].valid = false;
        else
            g_draw.levelChanges = changes - 1u;     // looked at again
    }
    placeRoofs(eye);
    if (!g_draw.roofs[0].valid || !g_draw.roofs[1].valid)
    {
        dx9rend::stateManagerPush();
        dx9rend::stateManagerSetRenderState(D3DRS_MULTISAMPLEANTIALIAS, 0);
        dx9rend::stateManagerSetRenderTarget(0, g_draw.colour);
        dx9rend::stateManagerSetDepthStencilSurface(g_draw.depth);
        for (int side = 0; side < 2; ++side)
            if (!g_draw.roofs[side].valid)
                drawRoof(side);
        g_draw.levelDrawn = g_draw.time;
        lightManagerSetDepthStencil(0);
        lightManagerRestoreRendererTarget0();
        dx9rend::stateManagerPop();
    }
    fillConstants();
    ++g_draw.serial;
    g_draw.any = true;
    bindMaps();
}

void applyTo(void* d3dxEffect)
{
    if (!g_draw.serial || !d3dxEffect)
        return;
    unsigned int& serial = g_draw.applied[d3dxEffect];
    if (serial == g_draw.serial)
        return;
    serial = g_draw.serial;
    static_cast<ID3DXEffect*>(d3dxEffect)->SetVectorArray(
        "WeatherData", reinterpret_cast<const D3DXVECTOR4*>(&g_draw.constants[0][0]), kConstants);
}

void markSky(bool begin)
{
    if (!active())
        return;
    if (!begin)
    {
        dx9rend::stateManagerPop();
        return;
    }
    dx9rend::stateManagerPush();
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILENABLE, TRUE);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILREF, 128);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILMASK, 128);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILWRITEMASK, 128);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    dx9rend::stateManagerSetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
}

void drawSky()
{
    if (!active() || dx9rend::cameraIsUnderWater())
        return;
    D3DSURFACE_DESC depth;
    IDirect3DSurface9* const surface = dx9rend::rendererDepthStencilSurface();
    if (!surface || FAILED(surface->GetDesc(&depth)) || (depth.Format != D3DFMT_D24S8 && depth.Format != D3DFMT_D24FS8))
        return;                             // the sky cannot be told from the rest
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    dx9rend::stateManagerPush();
    giveView(view);
    ID3DXEffect* const raw = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_draw.effect));
    raw->SetTexture("WeatherNoise", g_draw.drops);
    give4("WeatherSkyFrom", g_draw.from[0], g_draw.from[1], g_draw.from[2], 0.0f);
    give4("WeatherSkyTo", g_draw.to[0], g_draw.to[1], g_draw.to[2], g_draw.mix);
    give4("WeatherSkyWind", g_draw.from[3], g_draw.from[4], g_draw.to[3], g_draw.to[4]);
    give4("WeatherSkyDrift", static_cast<float>(g_draw.drift[0]), static_cast<float>(g_draw.drift[1]), 0.0f, 0.0f);
    const float* const haze = g_look.haze;
    const float storm = g_look.levels.storm;
    const float bright = 1.18f - 0.3f * storm, dark = 0.78f - 0.33f * storm;
    give4("WeatherSkyBright", std::min(1.0f, haze[0] * bright), std::min(1.0f, haze[1] * bright), std::min(1.0f, haze[2] * bright), 0.0f);
    give4("WeatherSkyDark", haze[0] * dark, haze[1] * dark, haze[2] * dark * 1.02f, 0.0f);
    give4("WeatherSkyAir", g_look.air[0], g_look.air[1], g_look.air[2], g_look.airShare);
    float way[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    const Vec3 eye = *reinterpret_cast<const Vec3*>(&view->getViewMatrixPtr()->m[12]);
    for (size_t i = 0; i < bolts().size(); ++i)
    {
        const Bolt& bolt = bolts()[i];
        const float x = bolt.place.x - eye.x, z = bolt.place.z - eye.z, y = 350.0f;
        const float length = std::sqrt(x * x + y * y + z * z);
        const float light = bolt.light / (1.0f + length / 2500.0f);
        if (light <= way[3])
            continue;
        way[0] = x / length;
        way[1] = y / length;
        way[2] = z / length;
        way[3] = light;
    }
    give("WeatherSkyFlash", way);

    static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
    dx9rend::effectSetTechniqueByName(g_draw.effect, std::string("WeatherSky"));
    dx9rend::vertexDeclarationBind(g_draw.quadDeclaration);
    dx9rend::effectBegin(g_draw.effect);
    dx9rend::effectBeginPass(g_draw.effect, 0);
    dx9rend::rendererDrawPrimitiveUP(2, kCorners, sizeof(kCorners[0]), D3DPT_TRIANGLESTRIP);
    dx9rend::effectEnd(g_draw.effect);
    dx9rend::stateManagerPop();
}

void drawFall()
{
    if (!active() || dx9rend::cameraIsUnderWater())
        return;
    // The pattern goes with the wind of this moment, wherever it has got to.
    const bool snows = g_look.levels.snow > g_look.levels.rain;
    const double seconds = g_look.seconds;
    const double share = snows ? 0.8 : 0.55;
    g_draw.fallen[0] += g_look.windX * share * seconds;
    g_draw.fallen[1] -= (snows ? 1.4 * (1.0 + 1.4 * g_look.levels.wind / 14.0) : 9.0) * seconds;
    g_draw.fallen[2] += g_look.windZ * share * seconds;
    if (g_look.levels.rain <= 0.0f && g_look.levels.snow <= 0.0f && bolts().empty())
        return;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    dx9rend::stateManagerPush();
    giveView(view);
    drawBolts(view);
    if (g_look.levels.rain > 0.0f || g_look.levels.snow > 0.0f)
    {
        const int from = seenFrom();
        dx9rend::effectSetTechniqueByName(g_draw.effect, std::string("WeatherFall"));
        dx9rend::vertexDeclarationBind(g_draw.dropDeclaration);
        dx9rend::stateManagerSetStreamSource(0, g_draw.corners, 0, sizeof(DropCorner));
        if (g_look.levels.rain > 0.0f)
            drawLayers(g_draw.eye, false, g_look.levels.rain, from);
        if (g_look.levels.snow > 0.0f)
            drawLayers(g_draw.eye, true, g_look.levels.snow, from);
    }
    dx9rend::stateManagerPop();
}

void releaseDeviceObjects()
{
    forgetMirrors();
    if (IDirect3DDevice9* const d3d = device())
    {
        if (g_draw.depthTexture)
            d3d->SetTexture(kRoofSampler, 0);
        if (g_draw.drops)
            d3d->SetTexture(kDropSampler, 0);
    }
    releaseCom(g_draw.depth);
    releaseCom(g_draw.depthTexture);
    releaseCom(g_draw.colour);
    releaseCom(g_draw.drops);
    releaseCom(g_draw.corners);
    if (g_draw.effect)
        dx9rend::effectRelease(g_draw.effect);
    void* const declarations[3] = { g_draw.dropDeclaration, g_draw.boltDeclaration, g_draw.quadDeclaration };
    for (int i = 0; i < 3; ++i)
        if (declarations[i])
            dx9rend::vertexDeclarationRelease(declarations[i]);
    g_draw.effect = 0;
    g_draw.dropDeclaration = g_draw.boltDeclaration = g_draw.quadDeclaration = 0;
    g_draw.roofs[0].valid = g_draw.roofs[1].valid = false;
    g_draw.failed = false;
    g_draw.applied.clear();
}

void forgetLevel()
{
    forgetState();
    // What the next level begins with: the effects that stay are told that there is no weather.
    std::memset(g_draw.constants, 0, sizeof(g_draw.constants));
    if (g_draw.serial)
        ++g_draw.serial;
    g_draw.any = false;
    g_draw.applied.clear();
    g_draw.roofs[0].valid = g_draw.roofs[1].valid = false;
    g_draw.known = false;
    g_draw.eyeKnown = false;
    g_draw.failed = false;
    std::memset(g_draw.to, 0, sizeof(g_draw.to));
    g_draw.mix = 1.0f;
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
