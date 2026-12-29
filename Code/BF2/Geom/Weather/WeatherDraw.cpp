// [CHOSEN, not recovered] See WeatherFx.h and docs/weather.md: the maps of the roofs, the sky, rain, snow and lightning.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "WeatherFx.h"
#include "AirPictures.h"
#include "CloudPictures.h"
#include "ShelterPictures.h"
#include "SurfacePictures.h"
#include "TrackPictures.h"
#include "WeatherConstants.h"

#include "../SunShadows.h"
#include "../XpLightManager.h"

#include "../../Core/DepthMode.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/Visual/LightSource.h"
#include "../../Game/Objects/Visual/LightSourceTemplate.h"
#include "../../Game/Weather/WeatherEngine.h"
#include "../../Game/Weather/WeatherLand.h"
#include "../../Game/Weather/WeatherSplashes.h"
#include "../../Game/Weather/WeatherTracks.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../RendDX9/EngineShaderCompiler.h"
#include "../../RendDX9/PostProductionFrameWork.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/ShaderLoading.h"
#include "../../RendDX9/ShaderParameter.h"
#include "../../RendDX9/Texture.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/EngineFile.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginEntry.h"

#include <algorithm>
#include <chrono>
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
extern LightManager* g_LightManager;
namespace weatherfx {

void forgetState();                     // WeatherFx.cpp

namespace {

const unsigned int kRoofSampler = 12;   // openbf2_weather.fxh
const unsigned int kDropSampler = 11;
const unsigned int kPatternSampler = 10;
const unsigned int kGroundSampler = 9;
const unsigned int kSnowSampler = 8;
const unsigned int kTrackSampler = 7;
const int    kRoofSide   = 2048;        // texels of each of the two maps, which lie side by side
const float  kNearHalf   = 96.0f;       // metres around the camera; the furthest drop is 55 away
const float  kNearSlack  = 24.0f;       // metres the camera goes before it is drawn again
const double kLevelEvery = 8.0;         // seconds between two drawings of the level's map after something was destroyed
const int    kDrops      = 20000;       // of a layer at most
const float  kHalo       = 0.3f;        // what the mist beside a lamp gives back of its light
const float  kSnowMetres = 3.0f;        // that the texture of the snow covers, unless openbf2.weather.snowSize says something else
const char   kOwnSnow[]  = "shaders/openbf2_snow.dds";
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
struct Area                             // x and z
{
    bool  any;
    float low[2], high[2];
};

struct State
{
    State() : failed(false), colour(0), depth(0), depthTexture(0), drops(0), pattern(0), snow(0), corners(0), effect(0), clouds(0), air(0),
              dropDeclaration(0), boltDeclaration(0), quadDeclaration(0), trackDeclaration(0), levelChanges(0), levelDrawn(0.0), top(0.0f), depthScale(0.001f),
              known(false), time(0.0), serial(0), any(false), cloudy(false), level(0.0f), given(0), eyeKnown(false)
    {
        std::memset(&mist, 0, sizeof(mist));
        std::memset(blown, 0, sizeof(blown));
        std::memset(roofs, 0, sizeof(roofs));
        std::memset(&stale, 0, sizeof(stale));
        std::memset(textures, 0, sizeof(textures));
        std::memset(constants, 0, sizeof(constants));
        std::memset(fallen, 0, sizeof(fallen));
    }

    bool                    failed;
    IDirect3DSurface9*      colour;
    IDirect3DSurface9*      depth;
    IDirect3DTexture9*      depthTexture;
    IDirect3DTexture9*      drops;
    IDirect3DTexture9*      pattern;
    IDirect3DTexture9*      snow;
    IDirect3DVertexBuffer9* corners;
    dx9rend::Effect*        effect;
    dx9rend::Effect*        clouds;
    dx9rend::Effect*        air;
    void*                   dropDeclaration;
    void*                   boltDeclaration;
    void*                   quadDeclaration;
    void*                   trackDeclaration;
    Roof                    roofs[2];       // near, level
    Area                    stale;          // what has changed on the second since it was drawn
    unsigned int            levelChanges;
    double                  levelDrawn;
    float                   top, depthScale;
    bool                    known;          // the two above are of this level
    double                  time;
    Constants constants;
    unsigned int            serial;
    bool                    any;            // some effect has been given something else than zeros
    bool                    cloudy;         // there is a sky of the weather in this picture
    air::Place              mist;           // of this picture
    double                  blown[3];       // metres that its banks have come from
    float                   level;          // the height of the ground around the camera
    std::unordered_map<void*, unsigned int> applied;
    IDirect3DTexture9*      textures[weather::TextureCount];    // of the mod or the level, in place of ours; 0: it has none
    unsigned                given;          // weather::Shared::level that they are of

    bool                    eyeKnown;
    Vec3                    eye, eyeSpeed;
    double                  fallen[3][3];   // metres that drops, flakes and grains have gone, along each axis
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

// A picture that the mod, the level or the engine has as a file, in plain colours, with all its smaller levels or none. 0: it is missing,
// broken or of a format that nobody knows, which one line says. The textures of the game (textureManagerGetTexture) end the program at one.
IDirect3DTexture9* pictureOf(const std::string& name, bool levels)
{
    IDirect3DTexture9* picture = 0;
    ::renddx9abi::EngineFileData file;
    if (::renddx9abi::engineFileExists(name))
        file = ::renddx9abi::readEngineFile(name.c_str());
    if (file.ok())
    {
#if defined(BF2_GFX_SEAM)
        (void)levels;
        const HRESULT result = D3DXCreateTextureFromFileInMemory(device(), file.data, file.size, &picture);
#else
        const HRESULT result = D3DXCreateTextureFromFileInMemoryEx(device(), file.data, file.size, D3DX_DEFAULT, D3DX_DEFAULT, levels ? D3DX_DEFAULT : 1, 0,
            D3DFMT_A8R8G8B8, levels ? D3DPOOL_MANAGED : D3DPOOL_SYSTEMMEM, D3DX_DEFAULT, D3DX_DEFAULT, 0, 0, 0, &picture);
#endif
        if (FAILED(result))
            picture = 0;
        ::renddx9abi::freeEngineFile(file);
    }
    if (!picture)
        ::renddx9abi::logf("Weather: %s is missing, or no picture that can be read", name.c_str());
    return picture;
}

// The pictures that the scripts of the mod and of the level name, taken when they are others than before. The snow is made out of its own by
// snowOf.
void takeTextures()
{
    const weather::Shared* const from = shared();
    if (!from || g_draw.given == from->level)
        return;
    g_draw.given = from->level;
    releaseCom(g_draw.snow);
    for (int i = 0; i < weather::TextureCount; ++i)
    {
        releaseCom(g_draw.textures[i]);
        const std::string name = from->textures[i];
        if (i != weather::SnowTexture && !name.empty())
            g_draw.textures[i] = pictureOf(name, true);
    }
}

IDirect3DTexture9* textureOf(weather::Texture which, IDirect3DTexture9* own) { return g_draw.textures[which] ? g_draw.textures[which] : own; }

// Red, green, blue, alpha of a picture, as a square of up to `side` texels.
bool readPicture(IDirect3DTexture9* picture, int& side, std::vector<unsigned char>& texels)
{
    IDirect3DSurface9* level = 0;
    IDirect3DSurface9* plain = 0;
    D3DSURFACE_DESC desc;
    D3DLOCKED_RECT lock;
    bool good = picture && SUCCEEDED(picture->GetSurfaceLevel(0, &level)) && SUCCEEDED(level->GetDesc(&desc));
    if (good)
    {
        const int most = side, whole = static_cast<int>(std::max(desc.Width, desc.Height));
        for (side = 64; side < most && side < whole;)
            side *= 2;
        const bool same = desc.Width == static_cast<UINT>(side) && desc.Height == static_cast<UINT>(side);
        good = SUCCEEDED(device()->CreateOffscreenPlainSurface(side, side, D3DFMT_A8R8G8B8, D3DPOOL_SCRATCH, &plain, 0))
            && SUCCEEDED(D3DXLoadSurfaceFromSurface(plain, 0, 0, level, 0, 0, same ? D3DX_FILTER_NONE : D3DX_FILTER_TRIANGLE, 0))
            && SUCCEEDED(plain->LockRect(&lock, 0, D3DLOCK_READONLY));
    }
    if (good)
    {
        texels.resize(static_cast<size_t>(side) * side * 4);
        for (int y = 0; y < side; ++y)
        {
            const D3DCOLOR* const from = reinterpret_cast<const D3DCOLOR*>(static_cast<const char*>(lock.pBits) + y * lock.Pitch);
            for (int x = 0; x < side; ++x)
            {
                unsigned char* const one = &texels[(static_cast<size_t>(y) * side + x) * 4];
                one[0] = static_cast<unsigned char>(from[x] >> 16);
                one[1] = static_cast<unsigned char>(from[x] >> 8);
                one[2] = static_cast<unsigned char>(from[x]);
                one[3] = static_cast<unsigned char>(from[x] >> 24);
            }
        }
        plain->UnlockRect();
    }
    releaseCom(plain);
    releaseCom(level);
    return good;
}

// The snow of the mod or the level or the engine's own, as white as the shaders take it for.
IDirect3DTexture9* snowOf(const weather::Shared& from)
{
    const std::string given = from.textures[weather::SnowTexture];
    for (const std::string& name : { given, std::string(kOwnSnow) })
    {
        if (name.empty())
            continue;
        IDirect3DTexture9* picture = pictureOf(name, false);
        int side = settings().ground > 2 ? 2048 : 1024;
        std::vector<unsigned char> texels;
        const bool good = readPicture(picture, side, texels);
        releaseCom(picture);
        if (good)
        {
            surfaces::whiten(texels, from.snowStrength);
            return surfaces::makeSnow(device(), side, texels);
        }
    }
    return surfaces::makeSnow(device(), 1, { 204, 204, 204, 128 });
}

bool makeCorners()
{
    if (FAILED(device()->CreateVertexBuffer(kDrops * 6 * sizeof(DropCorner), D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, &g_draw.corners, 0)))
        return false;
    void* room = 0;
    if (FAILED(g_draw.corners->Lock(0, 0, &room, 0)))
    {
        releaseCom(g_draw.corners);
        return false;
    }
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
    releaseCom(g_draw.depth);               // what an attempt has left that did not get them all
    releaseCom(g_draw.depthTexture);
    releaseCom(g_draw.colour);
    if (FAILED(d3d->CreateRenderTarget(2 * kRoofSide, kRoofSide, kNoColour, D3DMULTISAMPLE_NONE, 0, FALSE, &g_draw.colour, 0))
        && FAILED(d3d->CreateRenderTarget(2 * kRoofSide, kRoofSide, D3DFMT_R5G6B5, D3DMULTISAMPLE_NONE, 0, FALSE, &g_draw.colour, 0)))
        return false;
    return SUCCEEDED(d3d->CreateTexture(2 * kRoofSide, kRoofSide, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24X8, D3DPOOL_DEFAULT,
                                        &g_draw.depthTexture, 0))
        && SUCCEEDED(g_draw.depthTexture->GetSurfaceLevel(0, &g_draw.depth));
}

bool readyEffect()
{
    if (!g_draw.effect && !(dx9rend::engineshader::isThere("shaders/openbf2_weather") && dx9rend::engineshader::isThere("shaders/openbf2_clouds")
                            && dx9rend::engineshader::isThere("shaders/openbf2_air")))
        return false;
    if (!g_draw.effect)
    {
        g_draw.effect = static_cast<dx9rend::Effect*>(
            dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_weather"));
        g_draw.clouds = static_cast<dx9rend::Effect*>(
            dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_clouds"));
        g_draw.air = static_cast<dx9rend::Effect*>(
            dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_air"));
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
        const D3DVERTEXELEMENT9 track[] = {
            drops[0], drops[1], { 0, 28, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END()
        };
        g_draw.quadDeclaration = dx9rend::vertexDeclarationCreate(quad);
        g_draw.trackDeclaration = dx9rend::vertexDeclarationCreate(track);
    }
    return g_draw.effect && dx9rend::effectD3dxHandle(g_draw.effect) && g_draw.dropDeclaration && g_draw.boltDeclaration
        && g_draw.quadDeclaration && g_draw.trackDeclaration;
}

bool readyPictures()
{
    if (!g_draw.drops)
        g_draw.drops = surfaces::makeDrops(device());
    if (!g_draw.pattern)
        g_draw.pattern = surfaces::makePattern(device());
    if (!g_draw.snow)
        g_draw.snow = snowOf(*shared());
    return g_draw.drops && g_draw.pattern && g_draw.snow;
}

bool ready()
{
    if (g_draw.failed || !device())
        return false;
    takeTextures();
    if (!readyEffect() || !readyPictures() || (!g_draw.corners && !makeCorners()) || (!g_draw.depth && !makeRoofs()))
    {
        g_draw.failed = true;               // until the device is reset or the level ends
        ::renddx9abi::logf("Weather: the graphics card has no room for it, or its shaders are missing: the map keeps its own weather");
    }
    return !g_draw.failed;
}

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

// `slants`: seen from the side it stays as sharp across as it is along the way there.
void bind(unsigned int sampler, IDirect3DBaseTexture9* texture, D3DTEXTUREFILTERTYPE between, D3DTEXTUREADDRESS beyond, bool slants = false)
{
    IDirect3DDevice9* const d3d = device();
    d3d->SetTexture(sampler, texture);
    d3d->SetSamplerState(sampler, D3DSAMP_MINFILTER, slants ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR);
    if (slants)
        d3d->SetSamplerState(sampler, D3DSAMP_MAXANISOTROPY, 16);
    d3d->SetSamplerState(sampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(sampler, D3DSAMP_MIPFILTER, between);
    d3d->SetSamplerState(sampler, D3DSAMP_ADDRESSU, beyond);
    d3d->SetSamplerState(sampler, D3DSAMP_ADDRESSV, beyond);
}

// ---- the clouds -------------------------------------------------------------------------------------------

class Engine : public clouds::Canvas
{
public:
    explicit Engine(dx9rend::Effect* State::* which) : m_which(which) {}
    virtual IDirect3DDevice9* device() { return weatherfx::device(); }
    virtual ID3DXEffect* effect() { return mine() ? static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(mine())) : 0; }
    virtual void begin()
    {
        dx9rend::stateManagerPush();
        dx9rend::stateManagerSetRenderState(D3DRS_MULTISAMPLEANTIALIAS, 0);
        dx9rend::stateManagerSetRenderState(D3DRS_SCISSORTESTENABLE, 0);
        dx9rend::stateManagerSetDepthStencilSurface(0);
    }
    virtual void end()
    {
        lightManagerSetDepthStencil(0);
        lightManagerRestoreRendererTarget0();
        dx9rend::stateManagerPop();
    }
    virtual void target(IDirect3DSurface9* surface)
    {
        if (surface == clouds::groundSurface())
            device()->SetTexture(kGroundSampler, 0);        // nothing reads it while it is drawn
        dx9rend::stateManagerSetRenderTarget(0, surface);
    }
    virtual void square(const char* technique)
    {
        static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
        dx9rend::effectSetTechniqueByName(mine(), std::string(technique));
        dx9rend::vertexDeclarationBind(g_draw.quadDeclaration);
        dx9rend::effectBegin(mine());
        dx9rend::effectBeginPass(mine(), 0);
        dx9rend::rendererDrawPrimitiveUP(2, kCorners, sizeof(kCorners[0]), D3DPT_TRIANGLESTRIP);
        dx9rend::effectEnd(mine());
    }

private:
    dx9rend::Effect* mine() const { return g_draw.*m_which; }

    dx9rend::Effect* State::* m_which;
};
Engine g_engine(&State::clouds), g_airEngine(&State::air);

// The height that the shade of the clouds is worked out for: half way up what the level has.
float groundHeight() { return g_draw.top - 0.5f / g_draw.depthScale; }

// The camera is close to clouds that one can fly into, or above them.
bool fliesNear(const Vec3& eye, float metres) { return g_look.layer.lost > 0.0f && eye.y > g_look.field.base - metres; }

void drawClouds(const Vec3& eye)
{
    const clouds::Detail detail = static_cast<clouds::Detail>(std::max(0, std::min(static_cast<int>(clouds::DetailCount) - 1, settings().clouds)));
    clouds::groundReady(device(), shared()->land);
    g_draw.cloudy = clouds::ready(g_engine, detail, settings().cloudShade, fliesNear(eye, 200.0f));
    if (g_draw.cloudy)
        clouds::advance(g_engine, g_look.field, eye, g_look.sun, groundHeight(), false);
}

// ---- the mist on the ground -------------------------------------------------------------------------------

struct Camera { float right[3], up[3], forward[3]; };       // the first two at the edge of the picture

Camera cameraOf(dx9rend::IRenderView* view)
{
    const Mat4& camera = *view->getViewMatrixPtr();
    const Mat4& projection = *view->getProjectionMatrixPtr();
    Camera result;
    for (int k = 0; k < 3; ++k)
    {
        result.right[k] = camera.m[k] / projection.m[0];
        result.up[k] = camera.m[4 + k] / projection.m[5];
        result.forward[k] = camera.m[8 + k];
    }
    return result;
}

void placeMist(const Vec3& eye)
{
    const weather::Shared& from = *shared();
    const double seconds = g_look.seconds;
    g_draw.blown[0] -= 0.7 * g_look.windX * seconds;
    g_draw.blown[1] -= 0.12 * seconds;                      // the banks change while they go
    g_draw.blown[2] -= 0.7 * g_look.windZ * seconds;
    g_draw.level = from.land && from.land->ready() ? from.land->levelAt(eye.x, eye.z) : eye.y - 2.0f;
    const air::Detail detail = static_cast<air::Detail>(std::max(1, std::min(static_cast<int>(air::DetailCount) - 1, settings().fog)));
    const weather::Weather::Wall wall = from.weather->wall();
    float lost = weather::mistIn(g_look.levels).lost + weather::sandIn(g_look.levels).lost, most = std::max(wall.before, wall.after);
    if (fliesNear(eye, 300.0f))
    {
        const clouds::Field& field = g_look.field;
        const float away = std::max(field.base - eye.y, eye.y - field.base - field.thickness);
        lost += g_look.layer.lost * bounded(1.0f - away / 150.0f, 0.0f, 1.0f);
        most = std::max(most, g_look.layer.lost);
    }
    if (dx9rend::cameraIsUnderWater() || !air::ready(device(), g_airEngine.effect() ? detail : air::Simple, lost, std::max(lost, most), g_draw.mist))
        std::memset(&g_draw.mist, 0, sizeof(g_draw.mist));
}

// ---- the tracks ------------------------------------------------------------------------------------------

class Snow : public tracks::Canvas
{
public:
    virtual IDirect3DDevice9* device() { return weatherfx::device(); }
    virtual void begin(IDirect3DSurface9* target)
    {
        device()->SetTexture(kTrackSampler, 0);             // nothing reads it while it is drawn
        dx9rend::stateManagerPush();
        dx9rend::stateManagerSetRenderState(D3DRS_MULTISAMPLEANTIALIAS, 0);
        dx9rend::stateManagerSetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        dx9rend::stateManagerSetDepthStencilSurface(0);
        dx9rend::stateManagerSetRenderTarget(0, target);
        dx9rend::flushRenderTargetsSeam();                  // it is cleared before the first draw, which would be the one to set it
    }
    virtual void end()
    {
        lightManagerSetDepthStencil(0);
        lightManagerRestoreRendererTarget0();
        dx9rend::stateManagerSetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        dx9rend::stateManagerPop();
    }
    virtual void triangles(const char* technique, const tracks::Corner* corners, int count, float share)
    {
        give4("WeatherTrackShare", share, share, share, share);
        dx9rend::effectSetTechniqueByName(g_draw.effect, std::string(technique));
        dx9rend::vertexDeclarationBind(g_draw.trackDeclaration);
        dx9rend::effectBegin(g_draw.effect);
        dx9rend::effectBeginPass(g_draw.effect, 0);
        dx9rend::rendererDrawPrimitiveUP(static_cast<unsigned int>(count / 3), corners, sizeof(tracks::Corner), D3DPT_TRIANGLELIST);
        dx9rend::effectEnd(g_draw.effect);
    }
} g_snowCanvas;

void drawTracks(const Vec3& eye)
{
    const weather::State& state = current()->state();
    const weather::Tracks* const made = shared()->tracks;
    const bool lies = settings().surfaces && settings().ground > 1 && (state.cover > 0.01f || state.coverBefore > 0.01f);
    if (made && lies)
        tracks::advance(g_snowCanvas, static_cast<tracks::Detail>(std::max(0, std::min(3, settings().tracks))), *made, eye);
    else
        tracks::forget();
}

// ---- the roofs --------------------------------------------------------------------------------------------

// `side` 0 for the left half of the texture, 1 for the right one; `part` of it, or 0 for all.
void drawRoof(int side, const Area* part)
{
    Roof& roof = g_draw.roofs[side];
    const float half = roof.half, shift = side ? 0.5f : -0.5f, texel = 2.0f * half / kRoofSide;
    Mat4 matrix = Mat4::getIdentity();
    matrix.m[0] = 0.5f / half;
    matrix.m[5] = 0.0f;
    matrix.m[6] = -g_draw.depthScale;
    matrix.m[9] = 1.0f / half;
    matrix.m[10] = 0.0f;
    matrix.m[12] = shift - 0.5f * roof.centre[0] / half;
    matrix.m[13] = -roof.centre[1] / half;
    matrix.m[14] = g_draw.top * g_draw.depthScale;

    float low[2] = { roof.centre[0] - half, roof.centre[1] - half };
    float high[2] = { roof.centre[0] + half, roof.centre[1] + half };
    D3DRECT cleared = { side * kRoofSide, 0, (side + 1) * kRoofSide, kRoofSide };
    RECT inside = { cleared.x1 + 2, 2, cleared.x2 - 2, kRoofSide - 2 };
    if (part)                                   // whole texels, with some to spare
    {
        const auto at = [&](float metres) { return static_cast<LONG>(bounded(metres / texel, 0.0f, static_cast<float>(kRoofSide))); };
        inside.left = std::max(inside.left, cleared.x1 + at(part->low[0] - low[0] - 4.0f * texel));
        inside.right = std::min(inside.right, cleared.x1 + at(part->high[0] - low[0] + 4.0f * texel));
        inside.top = std::max(inside.top, at(high[1] - part->high[1] - 4.0f * texel));
        inside.bottom = std::min(inside.bottom, at(high[1] - part->low[1] + 4.0f * texel));
        if (inside.left >= inside.right || inside.top >= inside.bottom)
            return;
        for (int axis = 0; axis < 2; ++axis)
        {
            low[axis] = std::max(low[axis], part->low[axis] - 6.0f * texel);
            high[axis] = std::min(high[axis], part->high[axis] + 6.0f * texel);
        }
        cleared.x1 = inside.left;
        cleared.y1 = inside.top;
        cleared.x2 = inside.right;
        cleared.y2 = inside.bottom;
    }
    const RECT whole = { cleared.x1, cleared.y1, cleared.x2, cleared.y2 };
    device()->SetScissorRect(&whole);           // the one of the other half would hold back the clearing
    dx9rend::stateManagerClear(D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0, 1, &cleared);
    device()->SetScissorRect(&inside);
    // Without the level there is no roof: seen again with the next picture.
    roof.valid = sunshadows::drawFromAbove(matrix, low, high, texel, g_draw.depthScale);
}

// What was destroyed or put up again: at once around the camera, now and then on the map of the level.
void noteChanges()
{
    const unsigned int changes = sunshadows::changesOfLevel();
    if (changes == g_draw.levelChanges)
        return;
    g_draw.levelChanges = changes;
    float low[2], high[2];
    if (!sunshadows::changedArea(low, high))
        return;
    const Roof& near1 = g_draw.roofs[0];
    bool close = true;
    for (int axis = 0; axis < 2; ++axis)
    {
        close = close && low[axis] < near1.centre[axis] + near1.half && high[axis] > near1.centre[axis] - near1.half;
        g_draw.stale.low[axis] = g_draw.stale.any ? std::min(g_draw.stale.low[axis], low[axis]) : low[axis];
        g_draw.stale.high[axis] = g_draw.stale.any ? std::max(g_draw.stale.high[axis], high[axis]) : high[axis];
    }
    g_draw.stale.any = true;
    if (close)
    {
        g_draw.roofs[0].valid = false;
        shelter::stale();
    }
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

// What the looks from beside see (ShelterPictures.h).
class Standing : public shelter::Level
{
public:
    Standing() : m_ground(0) {}
    // Once per picture: it asks for more than a thousand heights in some of them.
    void find() { m_ground = static_cast<world::IHeightmapCluster*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString("HeightmapCluster")))); }
    virtual float heightAt(float x, float z)
    {
        return m_ground ? std::max(static_cast<float>(m_ground->getHeightInWorldCoords(x, z)), m_ground->getWaterLevelInWorldCoords(x, z)) : 0.0f;
    }
    virtual bool draw(IDirect3DSurface9* colour, IDirect3DSurface9* depth, const Mat4& matrix, const float low[2], const float high[2], float texel)
    {
        dx9rend::stateManagerSetRenderTarget(0, colour);
        dx9rend::stateManagerSetDepthStencilSurface(depth);
        dx9rend::stateManagerClear(D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0, 0, 0);
        const bool there = sunshadows::drawFromAbove(matrix, low, high, texel, g_draw.depthScale);
        dx9rend::stateManagerSetDepthStencilSurface(0);
        return there;
    }

private:
    const world::IHeightmapCluster* m_ground;
} g_standing;

void drawShelter(const Vec3& eye)
{
    const weather::State& state = current()->state();
    if (!settings().surfaces || settings().ground < 2 || std::max(std::max(state.wet, state.wetBefore), std::max(state.cover, state.coverBefore)) <= 0.002f)
        return;
    g_standing.find();
    shelter::advance(g_airEngine, g_standing, eye, g_draw.top, g_draw.depthScale);
}

void bindMaps()
{
    bind(kRoofSampler, g_draw.depthTexture, D3DTEXF_NONE, D3DTADDRESS_CLAMP);
    bind(kDropSampler, textureOf(weather::DropsTexture, g_draw.drops), D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
    bind(kPatternSampler, g_draw.pattern, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
    bind(kGroundSampler, clouds::ground().texture, D3DTEXF_NONE, D3DTADDRESS_CLAMP);
    bind(kSnowSampler, g_draw.snow, D3DTEXF_LINEAR, D3DTADDRESS_WRAP, settings().ground > 2);
    bind(kTrackSampler, tracks::texture(), D3DTEXF_NONE, D3DTADDRESS_WRAP);
}

void fillConstants()
{
    Scene scene = {};
    scene.look = &g_look;
    scene.weather = current();
    scene.half = shared()->half;
    scene.settings = settings();
    for (int side = 0; side < 2; ++side)
    {
        scene.roofs[side].x = g_draw.roofs[side].centre[0];
        scene.roofs[side].z = g_draw.roofs[side].centre[1];
        scene.roofs[side].half = g_draw.roofs[side].half;
    }
    scene.roofSide = kRoofSide;
    scene.snowMetres = shared()->snowMetres > 0.0f ? shared()->snowMetres : kSnowMetres;
    scene.roofScale = g_draw.depthScale;
    scene.roofTop = g_draw.top;
    shelter::place(scene.shelter);
    scene.ground = &clouds::ground();
    scene.shade = g_draw.cloudy;
    scene.shadeHeight = groundHeight();
    scene.seconds = g_draw.time;
    scene.sea = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(444));     // what cameraIsUnderWater goes by
    float above[3];
    scene.skyAbove = skyAbove(above) ? above : 0;
    scene.mist = g_draw.mist;
    scene.eye = g_draw.eye;
    scene.level = g_draw.level;
    const Camera camera = cameraOf(dx9rend::rendererGetRenderView());
    std::memcpy(scene.right, camera.right, sizeof(scene.right));
    std::memcpy(scene.up, camera.up, sizeof(scene.up));
    std::memcpy(scene.forward, camera.forward, sizeof(scene.forward));
    tracks::place(scene.tracks);
    float strongest = 0.0f;
    for (size_t i = 0; i < bolts().size(); ++i)
    {
        const Bolt& bolt = bolts()[i];
        const float way[3] = { bolt.place.x - g_draw.eye.x, 500.0f, bolt.place.z - g_draw.eye.z };
        const float distance = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]), light = bolt.light / (1.0f + distance / 1500.0f);
        if (light <= strongest)
            continue;
        strongest = light;
        for (int k = 0; k < 3; ++k)
            scene.strike[k] = way[k] / distance;
        scene.strikeLight = 0.55f * g_look.flash;
    }
    weatherfx::fillConstants(scene, g_draw.constants);
}

// ---- the parameters of the effect ----------------------------------------------------------------------------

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
        for (size_t k = first; k < corners.size(); k += 6)
        {
            const Vec3 at = { corners[k].from[0], corners[k].from[1], corners[k].from[2] };
            const float left = throughMist(at);
            for (size_t i1 = k; i1 < k + 6; ++i1)
                corners[i1].side[2] *= left;
        }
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
enum Sort { Drops, Flakes, Grains, SortCount };     // of rain, of snow, and of the sand that a storm carries
const Layer kLayers[SortCount][3] = {
    { { { 14, 10, 14 }, 9000, 0.0016f, 0.36f }, { { 42, 24, 42 }, 20000, 0.0035f, 0.34f }, { { 110, 50, 110 }, 20000, 0.010f, 0.28f } },
    { { { 12, 9, 12 }, 5000, 0.008f, 0.85f }, { { 38, 22, 38 }, 16000, 0.014f, 0.8f }, { { 104, 46, 104 }, 16000, 0.032f, 0.7f } },
    { { { 14, 6, 14 }, 4000, 0.0022f, 0.5f }, { { 42, 14, 42 }, 7000, 0.006f, 0.42f }, { { 100, 30, 100 }, 5000, 0.018f, 0.3f } } };
const float kCarried[SortCount] = { 0.55f, 0.8f, 1.0f };        // times the wind
const float kTaken[SortCount] = { 0.021f, 0.006f, 0.013f };     // seconds that the picture is exposed

// Metres per second.
Vec3 waysOf(Sort sort)
{
    const float sinks = sort == Drops ? 9.0f : sort == Flakes ? 1.4f + 0.14f * g_look.levels.wind : 0.5f;
    const Vec3 way = { g_look.windX * kCarried[sort], -sinks, g_look.windZ * kCarried[sort] };
    return way;
}

// What falls has the light of the haze behind it.
void shadeOf(Sort sort, float shade[3])
{
    static const float kShade[SortCount][2] = { { 0.95f, 0.07f }, { 1.12f, 0.06f }, { 0.74f, 0.0f } };      // times the haze, and white
    for (int k = 0; k < 3; ++k)
    {
        shade[k] = std::min(1.0f, g_look.haze[k] * kShade[sort][0] + kShade[sort][1]);
        if (sort == Flakes)
            shade[k] *= g_look.colours.flake[k];
    }
}

// 0 on foot, 1 inside a vehicle, 2 from outside.
int seenFrom()
{
    world::IPlayer* const player =
        playerManager ? reinterpret_cast<world::PlayerManager*>(playerManager)->getLocalHumanPlayer() : 0;
    if (!player || !player->hasFirstPersonView())
        return 2;
    return player->getVehicle() && player->getVehicle() != player->getDefaultVehicle() ? 1 : 0;
}

void drawLayers(const Vec3& eye, Sort sort, float amount, int from)
{
    const Vec3 fall = waysOf(sort);
    const float taken = kTaken[sort];
    const Vec3 streak = { (fall.x - g_draw.eyeSpeed.x) * taken, (fall.y - g_draw.eyeSpeed.y) * taken, (fall.z - g_draw.eyeSpeed.z) * taken };
    float shade[3];
    shadeOf(sort, shade);
    // Fewer drops are drawn thicker, and hide as much.
    const float shareDrawn = bounded(settings().drops, 0.25f, 1.0f);
    // A picture of the mod, in the place of a texture that this effect does not read.
    static const weather::Texture kPictures[SortCount] = { weather::DropTexture, weather::FlakeTexture, weather::GrainTexture };
    IDirect3DBaseTexture9* const picture = textureOf(kPictures[sort], 0);
    dx9rend::effectSetTechniqueByName(g_draw.effect, std::string(picture ? "WeatherFallPictured" : "WeatherFall"));
    if (picture)
    {
        D3DSURFACE_DESC look;
        const bool known = SUCCEEDED(static_cast<IDirect3DTexture9*>(picture)->GetLevelDesc(0, &look)) && look.Height > 0;
        give4("WeatherFallPictures", known ? static_cast<float>(std::max(1u, look.Width / look.Height)) : 1.0f, 0.0f, 0.0f, 0.0f);
        bind(kDropSampler, picture, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
    }
    static const float kNearest[3] = { 0.25f, 2.2f, 0.7f }, kWhole[3] = { 0.8f, 3.6f, 1.6f };
    for (int i = 0; i < 3; ++i)
    {
        const Layer& layer = kLayers[sort][i];
        const double at[3] = { eye.x, eye.y, eye.z };
        float shift[3];
        for (int axis = 0; axis < 3; ++axis)
        {
            const double turns = (g_draw.fallen[sort][axis] - at[axis]) / layer.box[axis];
            shift[axis] = static_cast<float>(turns - std::floor(turns));
        }
        give4("WeatherFallBox", layer.box[0], layer.box[1], layer.box[2], sort == Flakes ? 1.0f : 0.0f);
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
    if (picture)
        bind(kDropSampler, textureOf(weather::DropsTexture, g_draw.drops), D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
}

// Where drops hit the ground around the eye: a small crown for each.
void drawSplashes()
{
    const weather::Splashes* const made = shared()->splashes;
    if (!made || !made->count() || settings().ground < 2)
        return;
    static const float kCorners[6][2] = { { -1, 0 }, { 1, 0 }, { -1, 1 }, { -1, 1 }, { 1, 0 }, { 1, 1 } };
    static std::vector<DropCorner> corners;
    corners.clear();
    const float share = 8.0f * bounded(settings().drops, 0.25f, 1.0f);
    for (int i = 0; i < made->count(); ++i)
    {
        const weather::Splash& one = made->at(i);
        if (one.left <= 0.0f || made->slot(i) % 8 >= share)
            continue;
        for (int k = 0; k < 6; ++k)
        {
            const DropCorner corner = { { one.place.x, one.place.y, one.place.z }, { kCorners[k][0], kCorners[k][1], 1.0f - one.left, one.size } };
            corners.push_back(corner);
        }
    }
    if (corners.empty())
        return;
    float shade[3];
    shadeOf(Drops, shade);
    give4("WeatherFallShade", shade[0], shade[1], shade[2], 0.62f);
    give4("WeatherFallReach", 1.0f, 0.0f, 1.0f, g_draw.roofs[0].valid ? 1.0f : 0.0f);
    dx9rend::effectSetTechniqueByName(g_draw.effect, std::string("WeatherSplash"));
    dx9rend::vertexDeclarationBind(g_draw.dropDeclaration);
    dx9rend::effectBegin(g_draw.effect);
    dx9rend::effectBeginPass(g_draw.effect, 0);
    dx9rend::rendererDrawPrimitiveUP(static_cast<unsigned int>(corners.size() / 3), &corners[0], sizeof(DropCorner), D3DPT_TRIANGLELIST);
    dx9rend::effectEnd(g_draw.effect);
}

} // anonymous namespace

void prepareLevel()
{
    if (!sunshadows::supported() || !device() || !drawable())
        return;
    const std::chrono::steady_clock::time_point begun = std::chrono::steady_clock::now();
    // The effects are read once and stay: somebody may call a weather for a map that has none, and compiling takes seconds.
    if (!readyEffect())
        return;
    const weather::Shared* const from = shared();
    if (from && from->expected)
    {
        takeTextures();
        readyPictures();
        clouds::shapes();
        clouds::details();
    }
    ::renddx9abi::logf("Weather: ready for the level, %d ms",
                       static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count()));
}

bool drawable() { return !g_draw.failed && !dx9rend::shortShaders(); }

void heights(float& low, float& top)
{
    low = g_draw.known ? g_draw.top - 1.0f / g_draw.depthScale + 100.0f : 0.0f;
    top = g_draw.known ? g_draw.top - 20.0f : 100.0f;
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

    noteChanges();
    placeRoofs(eye);
    const bool changed = g_draw.stale.any && g_draw.time - g_draw.levelDrawn > kLevelEvery;
    if (!g_draw.roofs[0].valid || !g_draw.roofs[1].valid || changed)
    {
        device()->SetTexture(kRoofSampler, 0);              // nothing reads it while it is drawn
        dx9rend::stateManagerPush();
        dx9rend::stateManagerSetRenderState(D3DRS_MULTISAMPLEANTIALIAS, 0);
        dx9rend::stateManagerSetRenderTarget(0, g_draw.colour);
        dx9rend::stateManagerSetDepthStencilSurface(g_draw.depth);
        if (!g_draw.roofs[0].valid)
            drawRoof(0, 0);
        if (!g_draw.roofs[1].valid || changed)
        {
            drawRoof(1, g_draw.roofs[1].valid ? &g_draw.stale : 0);
            g_draw.stale.any = false;
            g_draw.levelDrawn = g_draw.time;
        }
        lightManagerSetDepthStencil(0);
        lightManagerRestoreRendererTarget0();
        dx9rend::stateManagerPop();
    }
    drawClouds(eye);
    drawShelter(eye);
    placeMist(eye);
    drawTracks(eye);
    fillConstants();
    ++g_draw.serial;
    g_draw.any = true;
    bindMaps();
}

namespace {

// Those that light the mist most for this camera: brighter, larger, nearer.
int lampsNear(air::Lamp lamps[air::kMostLamps])
{
    static std::vector<world::LightSource*> lights;
    lights.clear();
    g_LightManager->getVisibleLightsByMask(lights, 0u, 0u);
    float counts[air::kMostLamps] = {};
    int found = 0;
    for (world::LightSource* const light : lights)
    {
        const world::LightSourceTemplate* const made = static_cast<const world::LightSourceTemplate*>(light->getTemplate());
        const float range = light->getAttenuationRange2();
        if (!made || made->getLightTypeEnum() == 0 || !light->getEnabled() || range < 0.5f)      // the sun
            continue;
        const Vec3& color = light->getColor();
        const Vec3& place = light->getAbsolutePosition();
        const float x = place.x - g_draw.eye.x, y = place.y - g_draw.eye.y, z = place.z - g_draw.eye.z;
        const float count = std::max(color.x, std::max(color.y, color.z)) * range / (range + std::sqrt(x * x + y * y + z * z));
        if (!(count > 0.02f) || (found == air::kMostLamps && count <= counts[found - 1]))
            continue;
        int at = found < air::kMostLamps ? found++ : found - 1;
        for (; at > 0 && counts[at - 1] < count; --at)
        {
            counts[at] = counts[at - 1];
            lamps[at] = lamps[at - 1];
        }
        counts[at] = count;
        const air::Lamp one = { place, range, { kHalo * color.x, kHalo * color.y, kHalo * color.z } };
        lamps[at] = one;
    }
    return found;
}

} // namespace

void drawAir()
{
    if (!active() || g_draw.mist.mode < 2)
        return;
    const Camera camera = cameraOf(dx9rend::rendererGetRenderView());
    const Vec3 light = g_LightManager->getSunColor();
    const float grey = std::max(0.02f, 0.3f * light.x + 0.55f * light.y + 0.15f * light.z);
    const float warm[3] = { bounded(light.x / grey, 0.6f, 1.6f), bounded(light.y / grey, 0.6f, 1.6f), bounded(light.z / grey, 0.6f, 1.6f) };
    air::Lamp lamps[air::kMostLamps];
    const int count = settings().fog >= air::Shafts ? lampsNear(lamps) : 0;
    bindMaps();                         // the shadows of the sun have been drawn since
    air::draw(g_airEngine, g_draw.mist, g_draw.constants, kConstants, g_look.field, g_draw.eye, camera.right, camera.up, camera.forward, g_draw.blown, warm,
              lamps, count);
    bindMaps();
}

float throughMist(const Vec3& place)
{
    const float ground = g_look.field.base - g_look.layer.base;         // the highest
    if (!g_look.shown || (!g_draw.mist.mode && !(g_look.layer.lost > 0.0f && std::max(place.y, g_draw.eye.y) > g_look.field.base)))
        return 1.0f;
    const weather::Shared& from = *shared();
    const float level = from.land && from.land->ready() ? from.land->levelAt(place.x, place.z) : g_draw.level;
    const float x = place.x - g_draw.eye.x, y = place.y - g_draw.eye.y, z = place.z - g_draw.eye.z, share = from.half > 0.0f ? 1.0f / from.half : 0.0f;
    const weather::Weather::Place eye = { g_draw.eye.x * share, g_draw.eye.z * share, g_draw.eye.y - g_draw.level,
                                          g_draw.eye.y - ground };
    const weather::Weather::Place there = { place.x * share, place.z * share, place.y - level, place.y - ground };
    return std::exp(-from.weather->mistBetween(eye, there, std::sqrt(x * x + y * y + z * z)));
}

float leftOf(const Vec3& place)
{
    if (!g_look.shown)
        return 1.0f;
    const float x = place.x - g_draw.eye.x, y = place.y - g_draw.eye.y, z = place.z - g_draw.eye.z, sight = weather::sightIn(g_look.levels);
    return throughMist(place) * std::exp(sight > 0.0f ? -3.0f * std::sqrt(x * x + y * y + z * z) / sight : 0.0f);
}

bool findable(const Vec3& place) { return leftOf(place) > 0.105f; }         // exp(-2.25)

bool inClouds(const Vec3& place)
{
    const float base = g_look.field.base, top = base + g_look.field.thickness, eye = g_draw.eye.y;
    if (!g_look.shown || g_look.layer.lost <= 0.0f || place.y < base || place.y > top)
        return false;
    const float x = place.x - g_draw.eye.x, y = place.y - eye, z = place.z - g_draw.eye.z;
    const float inside = std::fabs(place.y - bounded(eye, base, top)), part = std::fabs(y) > 1.0f ? inside / std::fabs(y) : 1.0f;
    return g_look.layer.lost * part * std::sqrt(x * x + y * y + z * z) > 5.0f;
}

bool evenFog(float range[4])
{
    if (!g_look.shown || !g_draw.mist.mode)
        return false;
    const weather::Shared& from = *shared();
    const int kWays = 8;
    const float metres = 300.0f;
    float lost = 0.0f;                  // of each metre
    for (int i = 0; i < kWays; ++i)
    {
        const float turn = 6.2831853f * static_cast<float>(i) / static_cast<float>(kWays);
        Vec3 ground = { g_draw.eye.x + metres * std::cos(turn), 0.0f, g_draw.eye.z + metres * std::sin(turn) };
        ground.y = 2.0f + (from.land && from.land->ready() ? from.land->levelAt(ground.x, ground.z) : g_draw.level);
        const float rise = ground.y - g_draw.eye.y;
        lost -= std::log(std::max(1e-30f, throughMist(ground))) / (static_cast<float>(kWays) * std::sqrt(metres * metres + rise * rise));
    }
    float own[4];
    dx9rend::postProductionGetFogState(own);
    return nearerFog(own, lost > 0.0f ? 3.0f / lost : 0.0f, range);
}

float mistHides()
{
    if (!g_look.shown || !g_draw.mist.mode)
        return 0.0f;
    const auto until = [](const weather::Mist& mist, float up) { return 2.0f / std::max(0.001f, mist.lost * std::exp(-bounded(up / mist.high, -1.0f, 5.0f))); };
    const float up = g_draw.eye.y - g_draw.level;
    float nearest = until(weather::mistIn(g_look.levels), up);
    // Before a wall of sand, and behind one that has gone by: as far as that is, and a little into it.
    const weather::Shared& from = *shared();
    const weather::Weather::Wall wall = from.weather->wall();
    weather::Mist sand = weather::sandIn(g_look.levels);
    if (wall.before > 0.0f || wall.after > 0.0f)
    {
        const float steep = std::sqrt(wall.alongX * wall.alongX + wall.alongZ * wall.alongZ) / std::max(from.half, 1.0f);
        const float behind = (g_draw.eye.x * wall.alongX + g_draw.eye.z * wall.alongZ) / std::max(from.half, 1.0f) + wall.come - 0.5f;
        sand.lost = behind < 0.0f ? wall.before : wall.after;
        nearest = std::min(nearest, until(sand, up));
        sand.lost = behind < 0.0f ? wall.after : wall.before;
        nearest = std::min(nearest, until(sand, up) + std::fabs(behind) / steep);
    }
    return nearest;
}

void applyTo(void* d3dxEffect)
{
    if (!g_draw.serial || !d3dxEffect)
        return;
    if (g_draw.any)
    {
        // An effect of a mod may have had textures of its own there.
        bool taken = false;
        for (unsigned int sampler = kTrackSampler; sampler <= kRoofSampler; ++sampler)
            taken = dx9rend::stateManagerClaimSampler(sampler) || taken;
        if (taken)
            bindMaps();
    }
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
    if (bf2depth::reversed())               // the depth tells the sky from the rest (openbf2_clouds.fx, SKY_PASS)
        return;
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
    if (!g_draw.cloudy)
        return;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const Mat4& camera = *view->getViewMatrixPtr();
    const Mat4& projection = *view->getProjectionMatrixPtr();
    const float across = 1.0f / projection.m[0], up = 1.0f / projection.m[5];
    const float right[3] = { camera.m[0] * across, camera.m[1] * across, camera.m[2] * across };
    const float upwards[3] = { camera.m[4] * up, camera.m[5] * up, camera.m[6] * up };
    const float forward[3] = { camera.m[8], camera.m[9], camera.m[10] };
    const Vec3 eye = *reinterpret_cast<const Vec3*>(&camera.m[12]);
    static std::vector<clouds::Flash> flashes;
    flashes.clear();
    for (size_t i = 0; i < bolts().size(); ++i)
    {
        const clouds::Flash one = { bolts()[i].place.x - eye.x, bolts()[i].place.z - eye.z, bolts()[i].light };
        flashes.push_back(one);
    }
    g_engine.effect()->SetVector("FogColor", reinterpret_cast<const D3DXVECTOR4*>(dx9rend::raShaderConstantsAt(0xBC)));
    g_engine.effect()->SetVector("FogRange", reinterpret_cast<const D3DXVECTOR4*>(dx9rend::raShaderConstantsAt(0xA8)));
    dx9rend::stateManagerPush();
    const clouds::Flash* const first = flashes.empty() ? 0 : &flashes[0];
    const int many = static_cast<int>(flashes.size()), width = static_cast<int>(depth.Width), height = static_cast<int>(depth.Height);
    // Lightning lights the air at the horizon as it does what the ground fades into (WeatherFx.cpp); not that above the clouds.
    clouds::Colours colours = g_look.colours;
    for (int k = 0; k < 3; ++k)
    {
        colours.haze[k] = g_look.haze[k] + (colours.haze[k] - g_look.haze[k]) * g_look.over;
        colours.air[k] = std::min(1.0f, colours.air[k] + 0.12f * g_look.flash / std::max(0.2f, colours.hazeShare));
    }
    clouds::drawSky(g_engine, g_look.field, eye, g_look.sun, right, upwards, forward, colours, first, many, width, height);
    if (fliesNear(eye, 0.0f))
    {
        // as Direct3D 9 counts it: a depth that a pixel shader writes is turned round by the layer (Core/DepthMode.h)
        const bool turned = bf2depth::reversed();
        const float depths[2] = { turned ? 1.0f - projection.m[10] : projection.m[10], turned ? -projection.m[14] : projection.m[14] };
        clouds::drawBelow(g_engine, g_look.field, eye, g_look.sun, right, upwards, forward, colours, first, many, width, height, depths);
    }
    dx9rend::stateManagerPop();
}

void drawFall()
{
    if (!active() || dx9rend::cameraIsUnderWater())
        return;
    // The pattern goes with the wind of this moment, wherever it has got to.
    const float amounts[SortCount] = { g_look.levels.rain, g_look.levels.snow, g_look.levels.sand };
    bool falls = false;
    for (int sort = 0; sort < SortCount; ++sort)
    {
        const Vec3 way = waysOf(static_cast<Sort>(sort));
        g_draw.fallen[sort][0] += way.x * g_look.seconds;
        g_draw.fallen[sort][1] += way.y * g_look.seconds;
        g_draw.fallen[sort][2] += way.z * g_look.seconds;
        falls = falls || amounts[sort] > 0.0f;
    }
    if (!falls && bolts().empty())
        return;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    dx9rend::stateManagerPush();
    giveView(view);
    drawBolts(view);
    if (amounts[Drops] > 0.0f)
        drawSplashes();
    if (falls)
    {
        const int from = seenFrom();
        dx9rend::vertexDeclarationBind(g_draw.dropDeclaration);
        dx9rend::stateManagerSetStreamSource(0, g_draw.corners, 0, sizeof(DropCorner));
        for (int sort = 0; sort < SortCount; ++sort)
            if (amounts[sort] > 0.0f)
                drawLayers(g_draw.eye, static_cast<Sort>(sort), amounts[sort], from);
    }
    dx9rend::stateManagerPop();
}

namespace {

// All that a weather has drawn or loaded; the effects stay. A level without one must not go short of the memory.
void releasePictures()
{
    if (IDirect3DDevice9* const d3d = device())
    {
        if (g_draw.depthTexture)
            d3d->SetTexture(kRoofSampler, 0);
        if (g_draw.drops)
            d3d->SetTexture(kDropSampler, 0);
        if (g_draw.pattern)
            d3d->SetTexture(kPatternSampler, 0);
        d3d->SetTexture(kGroundSampler, 0);
        d3d->SetTexture(kSnowSampler, 0);
        d3d->SetTexture(kTrackSampler, 0);
    }
    air::release();
    clouds::release();
    shelter::release();
    tracks::release();
    g_draw.cloudy = false;
    releaseCom(g_draw.pattern);
    releaseCom(g_draw.snow);
    releaseCom(g_draw.depth);
    releaseCom(g_draw.depthTexture);
    releaseCom(g_draw.colour);
    releaseCom(g_draw.drops);
    releaseCom(g_draw.corners);
    for (IDirect3DTexture9*& mine : g_draw.textures)
        releaseCom(mine);
    g_draw.given = 0;
    g_draw.roofs[0].valid = g_draw.roofs[1].valid = g_draw.stale.any = false;
}

} // namespace

void releaseDeviceObjects()
{
    forgetMirrors();
    releasePictures();
    clouds::finishShapes();
    if (g_draw.effect)
        dx9rend::effectRelease(g_draw.effect);
    if (g_draw.clouds)
        dx9rend::effectRelease(g_draw.clouds);
    g_draw.clouds = 0;
    if (g_draw.air)
        dx9rend::effectRelease(g_draw.air);
    g_draw.air = 0;
    void* const declarations[4] = { g_draw.dropDeclaration, g_draw.boltDeclaration, g_draw.quadDeclaration, g_draw.trackDeclaration };
    for (int i = 0; i < 4; ++i)
        if (declarations[i])
            dx9rend::vertexDeclarationRelease(declarations[i]);
    g_draw.effect = 0;
    g_draw.dropDeclaration = g_draw.boltDeclaration = g_draw.quadDeclaration = g_draw.trackDeclaration = 0;
    g_draw.failed = false;
    g_draw.applied.clear();
}

void forgetLevel()
{
    forgetState();
    forgetSnow();
    // What the next level begins with: the effects that stay are told that there is no weather.
    std::memset(g_draw.constants, 0, sizeof(g_draw.constants));
    if (g_draw.serial)
        ++g_draw.serial;
    g_draw.any = false;
    g_draw.applied.clear();
    g_draw.known = false;
    g_draw.eyeKnown = false;
    g_draw.failed = false;
    releasePictures();
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
