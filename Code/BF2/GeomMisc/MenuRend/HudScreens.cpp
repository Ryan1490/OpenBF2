// [CHOSEN, not recovered] See HudScreens.h. The wrapper of the texture keeps its place in every material; for as long as a layer is shown on it, it holds another
// picture inside.
#ifdef BF2_IMAGE_RENDDX9
#include "../../../RendDX9Abi/PluginAbi.h"
#include "HudScreens.h"

#include "../../Core/IBase.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/SceneDepth.h"
#include "../../RendDX9/Texture.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"

#include <algorithm>
#include <string>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace dx9rend { extern void* g_rendererBase; }
namespace geom {

extern IBase* g_QuadDrawer;
void quadDrawerFlush(void* drawer);                             // QuadDrawer.cpp
class MemeTexture;
void* memeTextureEngineTexture(const MemeTexture* texture);     // MemeTexture.cpp

namespace {

struct Slot
{
    std::string             name;
    dx9rend::EngineTexture* own = nullptr;                                  // what the HUD is drawn onto
    dx9rend::EngineTexture* world = nullptr;                                // whose picture it stands in for
    IDirect3DBaseTexture9*  first = nullptr;                                // and that picture
    int                     width = 0, height = 0, levels = 1, larger = 1;  // so many times as large as the file, for a zone that wants more dots
    bool                    zoned = false, filled = false;                  // the rest of the picture is there
    dx9rend::scenedepth::Picture smaller[8] = {};                           // of the zone, on its way to the smaller levels
    ScreenZone              smallerOf = {};
};
std::vector<Slot>  s_slots;
IDirect3DSurface9* s_target = nullptr;                                      // of the screen, while a layer is drawn
IDirect3DSurface9* s_depth = nullptr;
bool               s_begun = false;
Slot*              s_slot = nullptr;                                        // that is drawn onto now
ScreenZone         s_zone;                                                  // of it, in its own dots; no width: all of it
dx9rend::scenedepth::Screen s_shader("shaders/openbf2_hud");

void dropSmaller(Slot& slot)
{
    for (dx9rend::scenedepth::Picture& one : slot.smaller)
        dx9rend::scenedepth::drop(one);
    slot.smallerOf = ScreenZone();
}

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

// Before the device is lost nothing of ours may be held; the next picture makes it anew. The manager of the textures lets go only of those that it has
// read from a file, not of those that are made empty.
class Lost final : public dx9rend::DeviceLostResetListener
{
public:
    void onDeviceLost() override
    {
        for (Slot& slot : s_slots)
        {
            giveBack(slot);
            dropSmaller(slot);
            dx9rend::textureReleaseRef(slot.own);
            slot.filled = false;
        }
        s_shader.release();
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

IDirect3DDevice9* device() { return static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device; }

// The picture of the file over the whole target, or over a part of it: `light` 0 leaves only its alpha, which says how a surface shines.
void copyOf(IDirect3DBaseTexture9* picture, float light)
{
    s_shader.give4("HudTint", light, light, light, 1.0f);
    s_shader.raw()->SetTexture("HudWhole", picture);
    s_shader.pass("HudCopy");
    s_shader.raw()->SetTexture("HudWhole", nullptr);
}

struct Frame : dx9rend::scenedepth::Frame
{
    Frame() : dx9rend::scenedepth::Frame() { target = dx9rend::stateManagerGetRenderTarget(0); }
};

// The whole picture of the file in each level of ours.
bool fill(Slot& slot, IDirect3DBaseTexture9* picture)
{
    if (!s_shader.ready())
        return false;
    const Frame                  frame;
    dx9rend::scenedepth::Bracket bracket(frame);
    for (int level = 0; level < slot.levels; ++level)
    {
        IDirect3DSurface9* const surface = dx9rend::textureGetLevelSurface(slot.own, static_cast<unsigned int>(level), 0x7FFFFFFFu);
        if (!surface)
            return false;
        bracket.select(surface);
        copyOf(picture, 1.0f);
        surface->Release();
    }
    return slot.filled = true;
}

// The zone as it is now, in the smaller levels too. By way of pictures of their own: no driver has to read and write one texture at once.
void shrink(Slot& slot, const ScreenZone& zone)
{
    if (slot.levels < 2)
        return;
    if (slot.smallerOf.width != zone.width || slot.smallerOf.height != zone.height)
    {
        dropSmaller(slot);
        slot.smallerOf = zone;
        for (int level = 1; level < slot.levels; ++level)
            if (!dx9rend::scenedepth::make(slot.smaller[level], std::max(1, zone.width >> level), std::max(1, zone.height >> level), D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8))
                return;
    }
    IDirect3DSurface9* const largest = dx9rend::textureGetLevelSurface(slot.own, 0, 0x7FFFFFFFu);
    IDirect3DSurface9*       from = largest;
    const RECT               part = { zone.left, zone.top, zone.left + zone.width, zone.top + zone.height };
    for (int level = 1; from && level < slot.levels && slot.smaller[level].surface; ++level)
    {
        IDirect3DSurface9* const to = dx9rend::textureGetLevelSurface(slot.own, static_cast<unsigned int>(level), 0x7FFFFFFFu);
        const int                left = zone.left >> level, top = zone.top >> level, width = std::max(1, zone.width >> level), height = std::max(1, zone.height >> level);
        const RECT               place = { left, top, left + width, top + height };
        device()->StretchRect(from, level == 1 ? &part : 0, slot.smaller[level].surface, 0, D3DTEXF_LINEAR);
        if (to)
        {
            device()->StretchRect(slot.smaller[level].surface, 0, to, &place, D3DTEXF_NONE);
            to->Release();
        }
        from = slot.smaller[level].surface;
    }
    if (largest)
        largest->Release();
}

bool begin(const char* texture, int width, int height, const ScreenZone& wanted)
{
    dx9rend::EngineTexture* const world = dx9rend::textureManagerFindLoaded(texture);
    if (!world || s_begun)
        return false;
    Slot* const slot = slotOf(texture, true);
    if (slot->world && slot->world != world)
        giveBack(*slot);
    const bool zoned = wanted.width > 0 && wanted.height > 0;
    int        wide = width, high = height, levels = 1, larger = 1;
    if (zoned)
    {
        IDirect3DBaseTexture9* const picture = slot->world ? slot->first : world->baseTexture;
        D3DSURFACE_DESC              file;
        if (!picture || picture->GetType() != D3DRTYPE_TEXTURE || FAILED(static_cast<IDirect3DTexture9*>(picture)->GetLevelDesc(0, &file)) || wanted.left < 0 || wanted.top < 0 ||
            wanted.left + wanted.width > static_cast<int>(file.Width) || wanted.top + wanted.height > static_cast<int>(file.Height))
            return false;
        larger = slot->zoned ? slot->larger : 1;
        while (larger < 4 && larger * wanted.width < width && 2 * larger * static_cast<int>(std::max(file.Width, file.Height)) <= 4096)
            larger *= 2;
        wide = static_cast<int>(file.Width) * larger;
        high = static_cast<int>(file.Height) * larger;
        for (int least = std::min(wide, high); levels < 6 && least > 16; least /= 2)
            ++levels;
    }
    if (!slot->own || slot->width != wide || slot->height != high || slot->levels != levels || slot->zoned != zoned)
    {
        giveBack(*slot);
        dropSmaller(*slot);
        dx9rend::textureReleaseRef(slot->own);
        const int savedClass = dx9rend::textureManagerSwapDefaultMipClass(1), savedManaged = dx9rend::textureManagerSwapManaged(0), savedRecreate = dx9rend::textureManagerSwapRecreateMode(1);
        slot->own = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(static_cast<unsigned int>(wide), static_cast<unsigned int>(high), 21, static_cast<unsigned int>(levels),
                                                                                           D3DUSAGE_RENDERTARGET, 0));
        dx9rend::textureManagerSwapManaged(savedManaged);
        dx9rend::textureManagerSwapRecreateMode(savedRecreate);
        dx9rend::textureManagerSwapDefaultMipClass(savedClass);
        slot->width = wide;
        slot->height = high;
        slot->levels = levels;
        slot->larger = larger;
        slot->zoned = zoned;
        slot->filled = false;
    }
    if (!slot->own || !slot->own->baseTexture)
        return false;
    flush();
    dx9rend::stateManagerUnbindTexture(slot->own->baseTexture);
    if (zoned && !slot->filled && !fill(*slot, slot->world ? slot->first : world->baseTexture))
        return false;
    IDirect3DSurface9* const surface = dx9rend::textureGetLevelSurface(slot->own, 0, 0x7FFFFFFFu);
    if (!surface)
        return false;
    s_target = dx9rend::stateManagerGetRenderTarget(0);
    if (s_target)
        s_target->AddRef();
    s_depth = dx9rend::rendererDepthStencilSurface();
    dx9rend::stateManagerSetRenderTarget(0, surface);
    dx9rend::stateManagerSetDepthStencilSurface(0);
    surface->Release();
    dx9rend::stateManagerPreDrawApply();
    s_zone = ScreenZone();
    if (zoned)
    {
        // Black, but as the file has its alpha: only the colours of the zone are ours.
        const ScreenZone dots = { wanted.left * larger, wanted.top * larger, wanted.width * larger, wanted.height * larger };
        const D3DVIEWPORT9 view = { static_cast<DWORD>(dots.left), static_cast<DWORD>(dots.top), static_cast<DWORD>(dots.width), static_cast<DWORD>(dots.height), 0.0f, 1.0f };
        const D3DRECT      black = { dots.left, dots.top, dots.left + dots.width, dots.top + dots.height };
        device()->Clear(1, &black, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
        device()->SetViewport(&view);
        device()->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
        s_zone = dots;
    }
    else
        device()->Clear(0, 0, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
    s_slot = slot;
    if (!slot->world)
    {
        slot->world = world;
        slot->first = world->baseTexture;
        slot->own->baseTexture->AddRef();
        world->baseTexture = slot->own->baseTexture;
    }
    return s_begun = true;
}

bool beginOn(IMemeTexture* picture)
{
    dx9rend::EngineTexture* const own = picture && !s_begun ? static_cast<dx9rend::EngineTexture*>(memeTextureEngineTexture(static_cast<const MemeTexture*>(static_cast<const void*>(picture)))) : nullptr;
    IDirect3DSurface9* const      surface = own && own->baseTexture ? dx9rend::textureGetLevelSurface(own, 0, 0x7FFFFFFFu) : nullptr;
    if (!surface)
        return false;
    flush();
    s_target = dx9rend::stateManagerGetRenderTarget(0);
    if (s_target)
        s_target->AddRef();
    s_depth = dx9rend::rendererDepthStencilSurface();
    dx9rend::stateManagerUnbindTexture(own->baseTexture);
    dx9rend::stateManagerSetRenderTarget(0, surface);
    dx9rend::stateManagerSetDepthStencilSurface(0);
    surface->Release();
    dx9rend::stateManagerPreDrawApply();
    device()->Clear(0, 0, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
    s_zone = ScreenZone();
    s_slot = nullptr;
    return s_begun = true;
}

void end()
{
    if (!s_begun)
        return;
    s_begun = false;
    flush();
    if (s_zone.width)
        device()->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dx9rend::stateManagerSetDepthStencilSurface(s_depth);
    dx9rend::rendererSetRenderTarget(0, s_target);
    if (s_target)
        s_target->Release();
    if (s_zone.width && s_slot)
        shrink(*s_slot, s_zone);
    s_target = nullptr;
    s_depth = nullptr;
    s_slot = nullptr;
}

void restore(const char* texture)
{
    for (Slot& slot : s_slots)
        if (!texture || slot.name == texture)
        {
            giveBack(slot);
            slot.filled = false;
        }
}

} // anonymous namespace

const Screens* hudScreens()
{
    static const Screens s_screens = { &begin, &beginOn, &end, &restore };
    return &s_screens;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif
