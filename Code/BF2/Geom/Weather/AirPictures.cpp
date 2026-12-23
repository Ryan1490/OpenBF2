// [CHOSEN, not recovered] docs/weather.md
#ifdef BF2_IMAGE_RENDDX9

#include "AirPictures.h"

#include "../../../RendDX9Abi/D3dx9Sdk.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace air {

namespace {

struct Size { int wide, high, across, slices; };            // of a tile in texels; tiles beside each other, all of them
const Size kSizes[DetailCount] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 96, 54, 16, 32 }, { 160, 85, 9, 54 }, { 160, 85, 9, 54 } };
const int  kFirstRow = weather::kLandSide;                  // of the picture of the ground that is free
const float kNearest = 150.0f, kFurthest = 900.0f;          // metres

struct State
{
    State() : detail(None), lacks(false), places(0), surface(0) {}

    Detail detail;
    bool   lacks;                       // there is no room for it, until another is asked for or the device is reset
    IDirect3DTexture9* places;
    IDirect3DSurface9* surface;
} g_state;

int rowsOf(const Size& size) { return (size.slices + size.across - 1) / size.across; }

void give(ID3DXEffect* effect, const char* name, float x, float y, float z, float w)
{
    const D3DXVECTOR4 value(x, y, z, w);
    effect->SetVector(name, &value);
}

} // namespace

void release()
{
    if (g_state.surface)
        g_state.surface->Release();
    if (g_state.places)
        g_state.places->Release();
    g_state = State();
}

bool ready(IDirect3DDevice9* device, Detail detail, float lost, float most, Place& place)
{
    std::memset(&place, 0, sizeof(place));
    if (detail == None || most < 0.00001f)
        return true;
    place.mode = 1;
    place.range = std::max(kNearest, std::min(kFurthest, 4.5f / std::max(lost, 0.00001f)));
    const Size& size = kSizes[detail];
    if (!size.slices || !clouds::ground().texture || !clouds::shaped())
        return true;
    if (detail != g_state.detail)
        release();
    g_state.detail = detail;
    if (!g_state.places && !g_state.lacks
        && (FAILED(device->CreateTexture(size.wide * size.across, size.high * rowsOf(size), 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F,
                                         D3DPOOL_DEFAULT, &g_state.places, 0))
            || FAILED(g_state.places->GetSurfaceLevel(0, &g_state.surface))))
    {
        release();
        g_state.detail = detail;
        g_state.lacks = true;
    }
    if (g_state.lacks)
        return true;                    // the simple mist hides as much
    place.mode = 2;
    place.inset[0] = 0.5f / size.wide;
    place.inset[1] = 0.5f / size.high;
    place.tile[0] = static_cast<float>(size.wide) / clouds::kGroundSide;
    place.tile[1] = static_cast<float>(size.high) / clouds::kGroundSide;
    place.across = size.across;
    place.slices = size.slices;
    return true;
}

void draw(clouds::Canvas& canvas, const Place& place, const float constants[][4], int count, const clouds::Field& field, const Vec3& eye,
          const float right[3], const float up[3], const float forward[3], const double drift[3], const float warm[3], const Lamp* lamps,
          int lampCount)
{
    ID3DXEffect* const effect = canvas.effect();
    if (place.mode < 2 || !effect || !g_state.places)
        return;
    const Size& size = kSizes[g_state.detail];
    const int rows = rowsOf(size);
    effect->SetVectorArray("WeatherData", reinterpret_cast<const D3DXVECTOR4*>(constants), count);
    const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(right[0], right[1], right[2], 0.0f), D3DXVECTOR4(up[0], up[1], up[2], 0.0f),
                                  D3DXVECTOR4(forward[0], forward[1], forward[2], 0.0f) };
    effect->SetVectorArray("AirRays", rays, 3);
    // The noise begins again after a tile: how far it has gone within one is all that counts.
    const double tile = 620.0 * 150.0 * 13.0;
    give(effect, "AirDrift", static_cast<float>(std::fmod(drift[0], tile)), static_cast<float>(std::fmod(drift[1], tile)),
         static_cast<float>(std::fmod(drift[2], tile)), g_state.detail >= Banks ? 1.0f : 0.0f);
    give(effect, "AirWarm", warm[0], warm[1], warm[2], 0.0f);
    clouds::giveShapes(effect, field);
    const weather::Levels levels = field.levelsOver(eye.x, eye.z);
    D3DXVECTOR4 places[kMostLamps], lights[kMostLamps];
    std::memset(places, 0, sizeof(places));
    std::memset(lights, 0, sizeof(lights));
    lampCount = std::min(lampCount, kMostLamps);
    for (int i = 0; i < lampCount; ++i)
    {
        const Lamp& lamp = lamps[i];
        places[i] = D3DXVECTOR4(lamp.place.x, lamp.place.y, lamp.place.z, 1.0f / (lamp.range * lamp.range));
        lights[i] = D3DXVECTOR4(lamp.light[0], lamp.light[1], lamp.light[2], 0.0f);
    }
    effect->SetVectorArray("AirLamps", places, kMostLamps);
    effect->SetVectorArray("AirLampLights", lights, kMostLamps);
    give(effect, "AirClouds", levels.cloud, levels.storm, 0.0f, static_cast<float>(lampCount));

    canvas.begin();
    canvas.target(g_state.surface);
    give(effect, "AirTiles", static_cast<float>(size.across), static_cast<float>(rows), 1.0f / (size.wide * size.across), 1.0f / (size.high * rows));
    give(effect, "AirPart", 1.0f, 1.0f, 0.0f, 0.0f);
    canvas.square(g_state.detail == Shafts ? "AirPlaceShafts" : "AirPlace");

    // Beside the ground and its shade, half a texel up and to the left as every target here.
    canvas.target(clouds::groundSurface());
    const float wide = place.tile[0] * size.across, high = place.tile[1] * rows, first = static_cast<float>(kFirstRow) / clouds::kGroundSide;
    give(effect, "AirPart", wide, high, wide - 1.0f, 1.0f - 2.0f * first - high);
    effect->SetTexture("AirPlaces", g_state.places);
    canvas.square("AirGather");
    effect->SetTexture("AirPlaces", 0);
    canvas.end();
}

} // namespace air
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
