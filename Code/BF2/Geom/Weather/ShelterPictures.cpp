// [CHOSEN, not recovered] docs/weather.md
#ifdef BF2_IMAGE_RENDDX9

#include "ShelterPictures.h"

#include "../../Math/Mat4.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace shelter {

namespace {

const int   kSide = 512;                // of the map: the free square of the picture of the ground, beside the hollows and below the shade
const int   kLookSide = 1024;           // of the depth buffer
const int   kLooks = 16;
const int   kHeights = 97;              // of the ground along a side of the map: two metres apart
const int   kRows = 16;                 // of them for a picture
const float kHalf = 96.0f;              // metres to each side of its middle
const float kLookHalf = 108.0f;         // and on the depth buffer: higher ground goes aside on it
const float kSlack = 24.0f;             // metres that the camera goes before the next one
const float kSlant = 0.9f;              // how far aside the lowest look goes with each metre upwards
const float kTall = 25.0f;              // what is higher than that throws no more, from outside the map
const float kFlies = 80.0f;             // metres over the ground: who is higher does not see it
const float kReach = 2.5f;              // over the ground: nothing there, and all of it a metre lower
const D3DFORMAT kNoColour = static_cast<D3DFORMAT>(MAKEFOURCC('N', 'U', 'L', 'L'));

struct State
{
    State() : lacks(false), map(0), depth(0), heights(0), mapSurface(0), depthSurface(0), heightsSurface(0), colour(0), staging(0), step(-1), again(false),
              known(false)
    {
        std::memset(&middle, 0, sizeof(middle));
        std::memset(&shown, 0, sizeof(shown));
        std::memset(&eye, 0, sizeof(eye));
    }

    bool lacks;                         // there is no room for it, until the device is reset
    IDirect3DTexture9* map;             // the one in the works: r the share, g how much higher than the middle the ground is
    IDirect3DTexture9* depth;
    IDirect3DTexture9* heights;
    IDirect3DSurface9* mapSurface;
    IDirect3DSurface9* depthSurface;
    IDirect3DSurface9* heightsSurface;
    IDirect3DSurface9* colour;
    IDirect3DSurface9* staging;
    int  step;                          // first the rows of heights, then the looks; -1: nothing is in the works
    bool again;
    bool known;                         // there is one to be read
    Vec3 middle, shown;                 // of the one in the works, and of that one
    Vec3 eye;                           // for the picture before this one
    std::vector<unsigned short> ground; // four halves for each
} g_state;

const int kSteps = (kHeights + kRows - 1) / kRows;

template <typename T> void releaseCom(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

void give(ID3DXEffect* effect, const char* name, float x, float y, float z, float w)
{
    const D3DXVECTOR4 value(x, y, z, w);
    effect->SetVector(name, &value);
}

bool ready(IDirect3DDevice9* device)
{
    if (g_state.lacks)
        return false;
    if (g_state.map)
        return true;
    if (SUCCEEDED(device->CreateTexture(kSide, kSide, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_state.map, 0))
        && SUCCEEDED(g_state.map->GetSurfaceLevel(0, &g_state.mapSurface))
        && SUCCEEDED(device->CreateTexture(kLookSide, kLookSide, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24X8, D3DPOOL_DEFAULT, &g_state.depth, 0))
        && SUCCEEDED(g_state.depth->GetSurfaceLevel(0, &g_state.depthSurface))
        && SUCCEEDED(device->CreateTexture(kHeights, kHeights, 1, 0, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_state.heights, 0))
        && SUCCEEDED(g_state.heights->GetSurfaceLevel(0, &g_state.heightsSurface))
        && SUCCEEDED(device->CreateOffscreenPlainSurface(kHeights, kHeights, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &g_state.staging, 0))
        && (SUCCEEDED(device->CreateRenderTarget(kLookSide, kLookSide, kNoColour, D3DMULTISAMPLE_NONE, 0, FALSE, &g_state.colour, 0))
            || SUCCEEDED(device->CreateRenderTarget(kLookSide, kLookSide, D3DFMT_R5G6B5, D3DMULTISAMPLE_NONE, 0, FALSE, &g_state.colour, 0))))
        return true;
    release();
    g_state.lacks = true;
    return false;
}

void begin(Level& level, const Vec3& eye)
{
    // Whole texels, so that a place looks the same on the next one.
    const float grid = 16.0f * kHalf / kSide;
    g_state.middle.x = std::floor(eye.x / grid + 0.5f) * grid;
    g_state.middle.z = std::floor(eye.z / grid + 0.5f) * grid;
    g_state.middle.y = level.heightAt(g_state.middle.x, g_state.middle.z);
    g_state.step = 0;
    g_state.again = false;
    g_state.ground.assign(4 * kHeights * kHeights, 0);
}

void askHeights(Level& level, int first)
{
    for (int j = first; j < std::min(kHeights, first + kRows); ++j)
        for (int i = 0; i < kHeights; ++i)
        {
            const float x = g_state.middle.x + ((i + 0.5f) * 2.0f / kHeights - 1.0f) * kHalf;
            const float z = g_state.middle.z + ((j + 0.5f) * 2.0f / kHeights - 1.0f) * kHalf;
            g_state.ground[4 * (j * kHeights + i)] = clouds::halved(level.heightAt(x, z) - g_state.middle.y);
        }
}

bool showHeights(IDirect3DDevice9* device)
{
    D3DLOCKED_RECT locked;
    if (FAILED(g_state.staging->LockRect(&locked, 0, 0)))
        return false;
    for (int j = 0; j < kHeights; ++j)
        std::memcpy(static_cast<char*>(locked.pBits) + j * locked.Pitch, &g_state.ground[4 * j * kHeights], 8 * kHeights);
    g_state.staging->UnlockRect();
    return SUCCEEDED(device->UpdateSurface(g_state.staging, 0, g_state.heightsSurface, 0));
}

// The look `i`: they go evenly over a disc of directions.
bool look(clouds::Canvas& canvas, Level& level, int i, float top, float depthScale)
{
    const float away = kSlant * std::sqrt((i + 0.5f) / kLooks), turn = 2.399963f * i;
    const float aside[2] = { away * std::cos(turn), away * std::sin(turn) }, middle[2] = { g_state.middle.x, g_state.middle.z };
    // All that lies on one ray comes to one place, and the depth is the height.
    Mat4 matrix = {};
    matrix.m[0] = matrix.m[9] = 1.0f / kLookHalf;
    matrix.m[4] = -aside[0] / kLookHalf;
    matrix.m[5] = -aside[1] / kLookHalf;
    matrix.m[6] = -depthScale;
    matrix.m[12] = (g_state.middle.y * aside[0] - middle[0]) / kLookHalf;
    matrix.m[13] = (g_state.middle.y * aside[1] - middle[1]) / kLookHalf;
    matrix.m[14] = top * depthScale;
    matrix.m[15] = 1.0f;
    const float reach = kLookHalf + kSlant * kTall;
    const float low[2] = { middle[0] - reach, middle[1] - reach }, high[2] = { middle[0] + reach, middle[1] + reach };
    if (!level.draw(g_state.colour, g_state.depthSurface, matrix, low, high, 2.0f * kLookHalf / kLookSide))
        return false;

    ID3DXEffect* const effect = canvas.effect();
    canvas.target(g_state.mapSurface);
    give(effect, "AirPart", 1.0f, 1.0f, 0.0f, 0.0f);
    give(effect, "AirTiles", 1.0f, 1.0f, 1.0f / kSide, 1.0f / kSide);
    give(effect, "ShelterLook", aside[0] / kLookHalf, aside[1] / kLookHalf, 2.0f / kLooks, kHalf / kLookHalf);
    give(effect, "ShelterDepth", (top - g_state.middle.y) * depthScale, -depthScale, 0.5f / kLookSide, 0.0f);
    effect->SetTexture("ShelterRoofs", g_state.depth);
    effect->SetTexture("ShelterHeights", g_state.heights);
    canvas.square(i ? "ShelterLooks" : "ShelterBegins");
    effect->SetTexture("ShelterRoofs", 0);
    effect->SetTexture("ShelterHeights", 0);
    return true;
}

// Onto the picture of the ground.
bool show(clouds::Canvas& canvas)
{
    canvas.target(clouds::groundSurface());                 // nothing reads it from here on
    const RECT square = { weather::kLandSide, clouds::kGroundSide / 3, weather::kLandSide + kSide, clouds::kGroundSide / 3 + kSide };
    return SUCCEEDED(canvas.device()->StretchRect(g_state.mapSurface, 0, clouds::groundSurface(), &square, D3DTEXF_POINT));
}

} // namespace

static_assert(weather::kLandSide + kSide == clouds::kGroundSide && clouds::kGroundSide / 3 + kSide == weather::kLandSide, "the square that is free");

void release()
{
    releaseCom(g_state.staging);
    releaseCom(g_state.colour);
    releaseCom(g_state.heightsSurface);
    releaseCom(g_state.depthSurface);
    releaseCom(g_state.mapSurface);
    releaseCom(g_state.heights);
    releaseCom(g_state.depth);
    releaseCom(g_state.map);
    g_state = State();
}

void stale() { g_state.again = true; }

void advance(clouds::Canvas& canvas, Level& level, const Vec3& eye, float top, float depthScale)
{
    if (!canvas.effect() || !clouds::groundSurface() || !ready(canvas.device()))
    {
        g_state.known = false;
        return;
    }
    // The one in the works is finished as long as the camera is still within it. One that would be out of it before the end begins none.
    const auto away = [&](const Vec3& from) { return std::max(std::fabs(eye.x - from.x), std::fabs(eye.z - from.z)); };
    const bool tooFast = away(g_state.eye) * (kSteps + kLooks) > kHalf - kSlack;
    g_state.eye = eye;
    if (g_state.step >= 0 && away(g_state.middle) > kHalf - kSlack)
        g_state.step = -1;
    if (g_state.step < 0 && !tooFast && (g_state.again || !g_state.known || away(g_state.shown) > kSlack)
        && eye.y - level.heightAt(eye.x, eye.z) < kFlies)
        begin(level, eye);
    if (g_state.step < 0)
        return;
    if (g_state.step < kSteps)
    {
        askHeights(level, g_state.step * kRows);
        if (++g_state.step == kSteps && !showHeights(canvas.device()))
            g_state.step = -1;
        return;
    }
    canvas.begin();
    if (!look(canvas, level, g_state.step - kSteps, top, depthScale))
        g_state.step = -1;                                  // begins anew with the next picture
    else if (++g_state.step == kSteps + kLooks)
    {
        g_state.known = show(canvas);
        g_state.shown = g_state.middle;
        g_state.step = -1;
    }
    canvas.end();
}

void place(float out[4])
{
    const float scale = 0.5f / kHalf * kSide / clouds::kGroundSide;
    out[0] = (weather::kLandSide + 0.5f * kSide) / clouds::kGroundSide - g_state.shown.x * scale;
    out[1] = 0.5f - g_state.shown.z * scale;
    out[2] = scale;
    out[3] = g_state.known ? g_state.shown.y + kReach : -1.0e5f;
}

} // namespace shelter
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
