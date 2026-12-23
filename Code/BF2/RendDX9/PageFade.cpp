// [CHOSEN, not recovered] See PageFade.h.
#include "PageFade.h"

#if defined(_WIN32) || defined(BF2_IMAGE_RENDDX9)    // the image of the game has no use for this, and outside Windows no d3d9.h

#include <d3d9.h>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace fade {
namespace {

struct Kept
{
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;
    D3DSURFACE_DESC    made;
};
Kept g_kept;

bool fits(const D3DSURFACE_DESC& target)
{
    return g_kept.surface && g_kept.made.Width == target.Width && g_kept.made.Height == target.Height
        && g_kept.made.Format == target.Format;
}

} // anonymous namespace

bool keep(IDirect3DDevice9* device, IDirect3DSurface9* target)
{
    D3DSURFACE_DESC desc;
    if (!device || !target || FAILED(target->GetDesc(&desc)))
        return false;
    if (!fits(desc))
    {
        release();
        if (FAILED(device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT,
                                         &g_kept.texture, 0))
            || FAILED(g_kept.texture->GetSurfaceLevel(0, &g_kept.surface)))
        {
            release();
            return false;
        }
        g_kept.made = desc;
    }
    if (SUCCEEDED(device->StretchRect(target, 0, g_kept.surface, 0, D3DTEXF_NONE)))     // one sample for each pixel
        return true;
    release();
    return false;
}

bool draw(IDirect3DDevice9* device, IDirect3DSurface9* target, float strength, float across, float larger)
{
    D3DSURFACE_DESC desc;
    IDirect3DStateBlock9* before = 0;
    if (!device || !target || strength <= 0.0f || FAILED(target->GetDesc(&desc)) || !fits(desc)
        || FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return false;
    static const DWORD states[][2] = {
        { D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
        { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE },
        { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 },
        { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 }, { D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF },
        { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SEPARATEALPHABLENDENABLE, FALSE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD },
        { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA } };
    for (const DWORD (&state)[2] : states)
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
    static const DWORD samplers[][2] = {
        { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_POINT },
        { D3DSAMP_MAGFILTER, D3DTEXF_POINT }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, FALSE } };
    for (const DWORD (&state)[2] : samplers)
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
    if (across != 0.0f || larger != 0.0f)               // between two pixels
    {
        device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    }
    const DWORD alpha = static_cast<DWORD>((strength < 1.0f ? strength : 1.0f) * 255.0f + 0.5f);
    device->SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(alpha, 255, 255, 255));
    static const DWORD stages[][3] = {
        { 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1 }, { 0, D3DTSS_COLORARG1, D3DTA_TEXTURE }, { 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 },
        { 0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR }, { 0, D3DTSS_TEXCOORDINDEX, 0 },
        { 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE }, { 1, D3DTSS_COLOROP, D3DTOP_DISABLE },
        { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE } };
    for (const DWORD (&stage)[3] : stages)
        device->SetTextureStageState(stage[0], static_cast<D3DTEXTURESTAGESTATETYPE>(stage[1]), stage[2]);
    const D3DVIEWPORT9 whole = { 0, 0, desc.Width, desc.Height, 0.0f, 1.0f };
    device->SetViewport(&whole);
    device->SetStreamSourceFreq(0, 1);
    device->SetVertexShader(0);
    device->SetPixelShader(0);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    device->SetTexture(0, g_kept.texture);

    struct Corner { float x, y, z, w, u, v; };
    Corner corners[4];
    for (int i = 0; i < 4; ++i)
    {
        const float u = i & 1 ? 1.0f : 0.0f, v = i & 2 ? 1.0f : 0.0f;
        const Corner corner = { (0.5f + (u - 0.5f) * (1.0f + larger) + across) * desc.Width - 0.5f,
                                (0.5f + (v - 0.5f) * (1.0f + larger)) * desc.Height - 0.5f, 0.0f, 1.0f, u, v };
        corners[i] = corner;
    }
    const bool drawn = SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner)));
    device->SetTexture(0, 0);
    before->Apply();
    before->Release();
    return drawn;
}

void release()
{
    if (g_kept.surface)
        g_kept.surface->Release();
    if (g_kept.texture)
        g_kept.texture->Release();
    g_kept = Kept();
}

} // namespace fade
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // _WIN32 || BF2_IMAGE_RENDDX9
