// [CHOSEN, not recovered] docs/accessories.md, "The dot of a sight": drawn after the weapon in the player's hands, in its view and with its depth,
// so that whatever of the sight is nearer than the glass hides it.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/ModuleCommon.h"
#include "../../RendDX9Abi/Frontier.h"
#include "RendDX9Base.h"
#include "Texture.h"
#include "../Core/EventManager.h"
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/SightDot.h"

#include <d3d9.h>

#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {

extern EventManager* eventManager;

namespace dx9rend {

namespace {

// The one that was drawn last stays: a weapon is raised and lowered all the time.
EngineTexture* picture(const std::string& name)
{
    static std::string s_name;
    static EngineTexture* s_texture = 0;
    if (s_name != name)
    {
        if (s_texture)
            textureReleaseRef(s_texture);
        s_texture = static_cast<EngineTexture*>(textureManagerGetTexture(name));
        s_name = name;
    }
    return s_texture;
}

// OPENBF2_MENU_TRACE: what became of the dot, when that changes.
void told(int state, const char* what, const char* texture, float x, float y, float size)
{
    static const bool s_traced = std::getenv("OPENBF2_MENU_TRACE") != 0;
    static int s_state = -1;
    if (!s_traced || state == s_state)
        return;
    s_state = state;
    ::renddx9abi::logf("Sight dot: %s %s at %.1f %.1f, %.1f pixels", what, texture, x, y, size);
}

DWORD part(float value) { return static_cast<DWORD>(255.0f * (value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value) + 0.5f); }

} // anonymous namespace

void drawSightDot(IDirect3DDevice9* device, IRenderView* view)
{
    if (!::dice::hfe::eventManager || !device || !view)
        return;
    SightDot dot = {};
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kSightDotEvent, &dot, 0.0f);
    if (!dot.texture[0])
        return told(0, "none", "", 0.0f, 0.0f, 0.0f);
    // The view is set by the place of the camera in the world: that is its "view matrix" here, and the inverse is what leads into its space.
    const float* const camera = view->getViewMatrixPtr()->m;
    const Vec3 eye = { camera[12], camera[13], camera[14] };
    Vec3 ways[4];
    float strength = 0.0f;
    if (!sightdot::seen(dot, eye, ways, strength))
        return told(1, "not before his eye,", dot.texture, 0.0f, 0.0f, 0.0f);
    const EngineTexture* const texture = picture(dot.texture);
    flushRenderTargetsSeam();
    D3DVIEWPORT9 screen = {};
    if (!texture || !texture->baseTexture || FAILED(device->GetViewport(&screen)))
        return told(2, "no picture,", dot.texture, 0.0f, 0.0f, 0.0f);

    // Ways from the eye, not places in the world: four kilometres from its middle a place is a quarter of a millimetre off, and the dot would
    // jump by some pixels.
    struct Corner { float x, y, z, w; D3DCOLOR colour; float u, v; };
    Corner shape[4];
    const float* const v = view->getInverseViewMatrixPtr()->m;
    const float* const p = view->getProjectionMatrixPtr()->m;
    const D3DCOLOR colour = D3DCOLOR_ARGB(part(strength), part(dot.red), part(dot.green), part(dot.blue));
    for (int i = 0; i < 4; ++i)
    {
        const float way[3] = { 0.98f * ways[i].x, 0.98f * ways[i].y, 0.98f * ways[i].z };          // before the glass
        float seen[3], at[4];
        for (int k = 0; k < 3; ++k)
            seen[k] = way[0] * v[k] + way[1] * v[4 + k] + way[2] * v[8 + k];
        for (int k = 0; k < 4; ++k)
            at[k] = seen[0] * p[k] + seen[1] * p[4 + k] + seen[2] * p[8 + k] + p[12 + k];
        if (at[3] < 0.005f)
            return;
        const Corner corner = { screen.X + 0.5f * (1.0f + at[0] / at[3]) * screen.Width - 0.5f, screen.Y + 0.5f * (1.0f - at[1] / at[3]) * screen.Height - 0.5f,
                                at[2] / at[3], 1.0f / at[3], colour, i & 1 ? 1.0f : 0.0f, i & 2 ? 1.0f : 0.0f };
        shape[i] = corner;
    }

    told(3, "drawn,", dot.texture, 0.5f * (shape[0].x + shape[3].x), 0.5f * (shape[0].y + shape[3].y), shape[1].x - shape[0].x);

    IDirect3DStateBlock9* before = 0;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return;
    static const DWORD states[][2] = {
        { D3DRS_ZENABLE, D3DZB_TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_DEPTHBIAS, 0 },
        { D3DRS_SLOPESCALEDEPTHBIAS, 0 }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE },
        { D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SCISSORTESTENABLE, FALSE },
        { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 }, { D3DRS_ALPHABLENDENABLE, TRUE },
        { D3DRS_SEPARATEALPHABLENDENABLE, FALSE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA },
        { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA } };
    for (const DWORD (&state)[2] : states)
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
    static const DWORD samplers[][2] = {
        { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_LINEAR },
        { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_LINEAR }, { D3DSAMP_SRGBTEXTURE, FALSE } };
    for (const DWORD (&state)[2] : samplers)
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
    static const DWORD stages[][3] = {
        { 0, D3DTSS_COLOROP, D3DTOP_MODULATE }, { 0, D3DTSS_COLORARG1, D3DTA_TEXTURE }, { 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE },
        { 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE }, { 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
        { 0, D3DTSS_TEXCOORDINDEX, 0 }, { 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE }, { 1, D3DTSS_COLOROP, D3DTOP_DISABLE },
        { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE } };
    for (const DWORD (&stage)[3] : stages)
        device->SetTextureStageState(stage[0], static_cast<D3DTEXTURESTAGESTATETYPE>(stage[1]), stage[2]);
    device->SetStreamSourceFreq(0, 1);
    device->SetVertexShader(0);
    device->SetPixelShader(0);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    device->SetTexture(0, texture->baseTexture);
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, shape, sizeof(Corner));
    before->Apply();
    before->Release();
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
