// [CHOSEN, not recovered] See ContactShadows.h and docs/contact-shadows.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "ContactShadows.h"
#include "SceneDepth.h"

#include "RendDX9Base.h"

#include "../Game/Objects/Visual/LightSource.h"
#include "../Geom/XpLightManager.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

namespace dice {
namespace hfe {
namespace geom { extern LightManager* g_LightManager; }          // ModuleGeom.cpp
namespace dx9rend {
namespace contactshadows {
namespace {

struct State
{
    scenedepth::Picture occlusion;          // half as wide and high
    scenedepth::Picture scene;              // the picture so far, one sample per pixel
    D3DSURFACE_DESC     made;               // the target they were made for
    bool                failed;
};
State g_state;
Settings g_settings = { false, 0.8f };
scenedepth::Screen g_screen("shaders/openbf2_contactshadows");

bool ready(const D3DSURFACE_DESC& target)
{
    if (g_state.made.Width == target.Width && g_state.made.Height == target.Height && g_state.made.Format == target.Format)
        return !g_state.failed;
    releaseDeviceObjects();
    g_state.made = target;
    g_state.failed = !g_screen.ready()
        || !scenedepth::make(g_state.occlusion, (target.Width + 1) / 2, (target.Height + 1) / 2, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8)
        || !scenedepth::make(g_state.scene, target.Width, target.Height, D3DUSAGE_RENDERTARGET, target.Format);
    if (g_state.failed)
        ::renddx9abi::logf("ContactShadows: no room for the pictures or no shader; not drawn");
    return !g_state.failed;
}

} // anonymous namespace

Settings& settings() { return g_settings; }

void draw(const scenedepth::Frame& frame)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
    if (!ready(frame.picture) || FAILED(device->StretchRect(frame.target, 0, g_state.scene.surface, 0, D3DTEXF_NONE)))
        return;
    const float* const c = frame.camera;
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    const float smallX = 1.0f / ((frame.picture.Width + 1) / 2), smallY = 1.0f / ((frame.picture.Height + 1) / 2);
    float sun[3] = { 0.0f, 1.0f, 0.0f };
    if (geom::g_LightManager && geom::g_LightManager->getSkyLight())
    {
        const Vec3 way = geom::g_LightManager->getSkyLight()->getDirection();               // the way its light goes
        for (int axis = 0; axis < 3; ++axis)
            sun[axis] = -(way.x * c[4 * axis] + way.y * c[4 * axis + 1] + way.z * c[4 * axis + 2]);
    }
    const float strength = g_settings.strength >= 0.0f ? (g_settings.strength <= 1.0f ? g_settings.strength : 1.0f) : 0.0f;

    scenedepth::Bracket scene(frame);
    ID3DXEffect* const raw = g_screen.raw();
    g_screen.give4("GtaoParams", 1.0f / width, 1.0f / height, frame.across, frame.up);
    g_screen.give4("GtaoDepth", frame.zero, frame.metres, smallX, smallY);
    g_screen.give4("GtaoSun", sun[0], sun[1], sun[2], 0.0f);
    g_screen.give4("GtaoUp", c[1], c[5], c[9], 0.0f);
    g_screen.give4("ContactStrength", strength, 0.0f, 0.0f, 0.0f);
    g_screen.give("fogColor", raShaderConstantsAt(0xBC));
    g_screen.give("fogRange", raShaderConstantsAt(0xA8));
    raw->SetTexture("SceneDepth", frame.depth);

    g_screen.give4("TargetPixel", smallX, smallY, 0.0f, 0.0f);
    scene.select(g_state.occlusion.surface);
    g_screen.pass("ContactOcclusion");

    g_screen.give4("TargetPixel", 1.0f / width, 1.0f / height, 0.0f, 0.0f);
    raw->SetTexture("ScenePicture", g_state.scene.texture);
    raw->SetTexture("Occlusion", g_state.occlusion.texture);
    scene.select(frame.target);
    g_screen.pass("ContactApply");
    raw->SetTexture("SceneDepth", 0);                       // the effect keeps no reference
    raw->SetTexture("ScenePicture", 0);
    raw->SetTexture("Occlusion", 0);
}

void releaseDeviceObjects()
{
    scenedepth::drop(g_state.occlusion);
    scenedepth::drop(g_state.scene);
    g_screen.release();
    g_state.made = D3DSURFACE_DESC();
    g_state.failed = false;
}

} // namespace contactshadows
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
