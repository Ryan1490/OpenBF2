// [CHOSEN, not recovered] See HudScreens.h. The wrapper of the texture keeps its place in every material; for as long as a layer is shown on it, it holds another
// picture inside.
#ifdef BF2_IMAGE_RENDDX9
#include "HudScreens.h"

#include "../../Core/IBase.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/Texture.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend { extern void* g_rendererBase; }
namespace geom {

extern IBase* g_QuadDrawer;
void quadDrawerFlush(void* drawer);                             // QuadDrawer.cpp

namespace {

struct Slot
{
    std::string             name;
    dx9rend::EngineTexture* own = nullptr;                                  // what the HUD is drawn onto
    dx9rend::EngineTexture* world = nullptr;                                // whose picture it stands in for
    IDirect3DBaseTexture9*  first = nullptr;                                // and that picture
    int                     width = 0, height = 0;
};
std::vector<Slot>  s_slots;
IDirect3DSurface9* s_target = nullptr;                                      // of the screen, while a layer is drawn
IDirect3DSurface9* s_depth = nullptr;
bool               s_begun = false;

// The texture has its own picture again. Only when it is still there: with its level it may be gone, and then so is what it held.
void giveBack(Slot& slot)
{
    if (!slot.world)
        return;
    if (dx9rend::textureManagerFindLoaded(slot.name) == slot.world)
    {
        dx9rend::stateManagerUnbindTexture(slot.world->baseTexture);
        slot.world->baseTexture->Release();
        slot.world->baseTexture = slot.first;
    }
    else if (slot.first)
        slot.first->Release();
    slot.world = nullptr;
    slot.first = nullptr;
}

// Before the device is lost nothing of ours may be held: the manager of the textures makes `own` anew, and the next picture puts it back in its place.
class Lost final : public dx9rend::DeviceLostResetListener
{
public:
    void onDeviceLost() override
    {
        for (Slot& slot : s_slots)
            giveBack(slot);
    }
    void onDeviceReset() override {}
    void onDeviceDestroy() override
    {
        onDeviceLost();
        s_slots.clear();
    }
} s_lost;

Slot* slotOf(const std::string& name, bool make)
{
    for (Slot& slot : s_slots)
        if (slot.name == name)
            return &slot;
    if (!make)
        return nullptr;
    if (s_slots.empty())
        dx9rend::registerDeviceLostResetListener(&s_lost, 1);
    Slot slot;
    slot.name = name;
    s_slots.push_back(slot);
    return &s_slots.back();
}

void flush() { quadDrawerFlush(g_QuadDrawer); }

bool begin(const char* texture, int width, int height)
{
    dx9rend::EngineTexture* const world = dx9rend::textureManagerFindLoaded(texture);
    if (!world || s_begun)
        return false;
    Slot* const slot = slotOf(texture, true);
    if (slot->world && slot->world != world)
        giveBack(*slot);
    if (!slot->own || slot->width != width || slot->height != height)
    {
        giveBack(*slot);
        dx9rend::textureReleaseRef(slot->own);
        const int savedClass = dx9rend::textureManagerSwapDefaultMipClass(1), savedManaged = dx9rend::textureManagerSwapManaged(0), savedRecreate = dx9rend::textureManagerSwapRecreateMode(1);
        slot->own = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(static_cast<unsigned int>(width), static_cast<unsigned int>(height), 21, 1, D3DUSAGE_RENDERTARGET, 0));
        dx9rend::textureManagerSwapManaged(savedManaged);
        dx9rend::textureManagerSwapRecreateMode(savedRecreate);
        dx9rend::textureManagerSwapDefaultMipClass(savedClass);
        slot->width = width;
        slot->height = height;
    }
    if (!slot->own || !slot->own->baseTexture)
        return false;
    IDirect3DSurface9* const surface = dx9rend::textureGetLevelSurface(slot->own, 0, 0x7FFFFFFFu);
    if (!surface)
        return false;
    flush();
    s_target = dx9rend::stateManagerGetRenderTarget(0);
    if (s_target)
        s_target->AddRef();
    s_depth = dx9rend::rendererDepthStencilSurface();
    dx9rend::stateManagerUnbindTexture(slot->own->baseTexture);
    dx9rend::stateManagerSetRenderTarget(0, surface);
    dx9rend::stateManagerSetDepthStencilSurface(0);
    surface->Release();
    dx9rend::stateManagerPreDrawApply();
    IDirect3DDevice9* const device = static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device;
    device->Clear(0, 0, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
    if (!slot->world)
    {
        slot->world = world;
        slot->first = world->baseTexture;
        slot->own->baseTexture->AddRef();
        world->baseTexture = slot->own->baseTexture;
    }
    return s_begun = true;
}

void end()
{
    if (!s_begun)
        return;
    s_begun = false;
    flush();
    dx9rend::stateManagerSetDepthStencilSurface(s_depth);
    dx9rend::rendererSetRenderTarget(0, s_target);
    if (s_target)
        s_target->Release();
    s_target = nullptr;
    s_depth = nullptr;
}

void restore(const char* texture)
{
    for (Slot& slot : s_slots)
        if (!texture || slot.name == texture)
            giveBack(slot);
}

} // anonymous namespace

const Screens* hudScreens()
{
    static const Screens s_screens = { &begin, &end, &restore };
    return &s_screens;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif
