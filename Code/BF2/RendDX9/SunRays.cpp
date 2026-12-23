// [CHOSEN, not recovered] See SunRays.h and docs/sun-rays.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SunRays.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"

#include "../Game/Objects/Visual/LightSource.h"
#include "../Geom/SunShadows.h"
#include "../Geom/XpLightManager.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom { extern LightManager* g_LightManager; }          // ModuleGeom.cpp
namespace dx9rend {
namespace sunrays {
namespace {

struct State
{
    scenedepth::Picture haze[2];            // half as wide and high as the picture
    unsigned int        width, height;      // of the picture they were made for
    bool                failed;
};
State g_state;
Settings g_settings = { false, 1.0f, 0.35f, 0.02f, 600.0f };
scenedepth::Screen g_screen("shaders/openbf2_sunrays");

float clamped(float value, float low, float high)
{
    return value >= low ? (value <= high ? value : high) : low;                     // low for a value that is no number
}

bool ready(unsigned int width, unsigned int height)
{
    if (g_state.width == width && g_state.height == height)
        return !g_state.failed;
    releaseDeviceObjects();
    g_state.width  = width;
    g_state.height = height;
    g_state.failed = !g_screen.ready()
        || !scenedepth::make(g_state.haze[0], (width + 1) / 2, (height + 1) / 2, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F)
        || !scenedepth::make(g_state.haze[1], (width + 1) / 2, (height + 1) / 2, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F);
    if (g_state.failed)
        ::renddx9abi::logf("SunRays: no room for the pictures or no shader; not drawn");
    return !g_state.failed;
}

} // anonymous namespace

Settings& settings() { return g_settings; }

void draw(const scenedepth::Frame& frame)
{
    const unsigned int width = frame.picture.Width, height = frame.picture.Height;
    if (!geom::sunshadows::holdLevel() || !geom::g_LightManager || !geom::g_LightManager->getSkyLight() || !ready(width, height))
        return;
    const float* const c = frame.camera;
    const float dust = clamped(g_settings.dust, 0.0f, 0.9f);
    const D3DXVECTOR4 corners[4] = {
        D3DXVECTOR4(c[0] * frame.across, c[1] * frame.across, c[2] * frame.across, frame.zero),
        D3DXVECTOR4(c[4] * frame.up, c[5] * frame.up, c[6] * frame.up, frame.metres),
        D3DXVECTOR4(c[8], c[9], c[10], clamped(g_settings.range, 50.0f, 4000.0f)),
        D3DXVECTOR4(c[12], c[13], c[14], -std::log(1.0f - dust) / 100.0f) };
    const Vec3 sun = geom::g_LightManager->getSkyLight()->getDirection();       // the way its light goes
    const Vec3 light = geom::g_LightManager->getSunColor();
    const float* const fog = reinterpret_cast<const float*>(raShaderConstantsAt(0xBC));
    // Half the colour of the fog, half that of the sun as bright as the fog.
    const float most = std::max(std::max(light.x, light.y), std::max(light.z, 0.001f));
    const float bright = std::max(std::max(fog[0], fog[1]), fog[2]) / most;
    const float smallX = 1.0f / ((width + 1) / 2), smallY = 1.0f / ((height + 1) / 2);

    scenedepth::Bracket scene(frame);
    ID3DXEffect* const raw = g_screen.raw();
    raw->SetVectorArray("RayCorner", corners, 4);
    g_screen.give4("RaySun", -sun.x, -sun.y, -sun.z, clamped(g_settings.strength, 0.0f, 10.0f));
    g_screen.give4("RayLight", 0.5f * (fog[0] + light.x * bright), 0.5f * (fog[1] + light.y * bright), 0.5f * (fog[2] + light.z * bright),
                   clamped(g_settings.shade, 0.0f, 1.0f));
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    geom::sunshadows::applyTo(raw);
    raw->SetTexture("SceneDepth", frame.depth);

    g_screen.give4("RaySize", smallX, smallY, smallX, smallY);
    scene.select(g_state.haze[0].surface);
    g_screen.pass("SunRaysMarch");
    for (int down = 0; down < 2; ++down)
    {
        raw->SetTexture("RayPicture", g_state.haze[down].texture);
        g_screen.give4("RayStep", down ? 0.0f : smallX, down ? smallY : 0.0f, 0.0f, 0.0f);
        scene.select(g_state.haze[1 - down].surface);
        g_screen.pass("SunRaysSmooth");
        raw->SetTexture("RayPicture", 0);
    }

    g_screen.give4("RaySize", 1.0f / width, 1.0f / height, smallX, smallY);
    raw->SetTexture("RayPicture", g_state.haze[0].texture);
    scene.select(frame.target);
    g_screen.pass("SunRaysApply");
    raw->SetTexture("RayPicture", 0);                       // the effect keeps no reference
    raw->SetTexture("SceneDepth", 0);
}

void releaseDeviceObjects()
{
    scenedepth::drop(g_state.haze[0]);
    scenedepth::drop(g_state.haze[1]);
    g_screen.release();
    g_state.width = g_state.height = 0;
    g_state.failed = false;
}

} // namespace sunrays
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
