// [CHOSEN, not recovered] See MenuFilm.h. The use of the Bink player follows BF2CE's ModernMenuDevice.cpp.
#include "MenuFilm.h"

#ifdef BF2_IMAGE_RENDDX9                    // Video.cpp too is in this image alone

#include "../Core/IBase.h"

#include <d3d9.h>

namespace dice {
namespace hfe {
namespace geom {
void* videoCreateAndOpen(const char* path);                 // GeomMisc/MenuRend/Video.cpp
void  videoDoFrame(void* video);
void* videoFrameD3DTexture(void* video);
void  videoSize(void* video, unsigned int* width, unsigned int* height);
} // namespace geom

namespace dx9rend {
namespace film {
namespace {
void* s_film = 0;
bool  s_tried = false;
} // anonymous namespace

bool draw(IDirect3DDevice9* device, IDirect3DSurface9* target)
{
    if (!s_tried)
    {
        s_tried = true;
        s_film = geom::videoCreateAndOpen("Movies/menu.bik");
        if (!s_film)
            s_film = geom::videoCreateAndOpen("Movies/menu_loggedin.bik");
    }
    geom::videoDoFrame(s_film);
    IDirect3DTexture9* const texture = static_cast<IDirect3DTexture9*>(geom::videoFrameD3DTexture(s_film));
    D3DSURFACE_DESC screen, stored;
    unsigned int width = 0, height = 0;
    if (s_film)
        geom::videoSize(s_film, &width, &height);
    IDirect3DStateBlock9* before = 0;
    if (FAILED(target->GetDesc(&screen)) || FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return false;
    const D3DVIEWPORT9 whole = { 0, 0, screen.Width, screen.Height, 0.0f, 1.0f };
    device->SetViewport(&whole);
    device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    device->Clear(0, 0, D3DCLEAR_TARGET, 0xFF05080C, 1.0f, 0);
    const bool shown = texture && width && height && SUCCEEDED(texture->GetLevelDesc(0, &stored));
    if (shown)
    {
        // Cut to the shape of the screen, never stretched. The texture may be larger than the picture.
        const float part = (static_cast<float>(screen.Width) * height) / (static_cast<float>(screen.Height) * width);
        const float across = part < 1.0f ? part : 1.0f, down = part > 1.0f ? 1.0f / part : 1.0f;
        const float u = static_cast<float>(width) / stored.Width, v = static_cast<float>(height) / stored.Height;
        const float u0 = u * (0.5f - across / 2.0f), u1 = u * (0.5f + across / 2.0f);
        const float v0 = v * (0.5f - down / 2.0f), v1 = v * (0.5f + down / 2.0f);
        const float right = screen.Width - 0.5f, bottom = screen.Height - 0.5f;
        struct Corner { float x, y, z, w, u, v; };
        const Corner corners[4] = { { -0.5f, -0.5f, 0.0f, 1.0f, u0, v0 }, { right, -0.5f, 0.0f, 1.0f, u1, v0 },
                                    { -0.5f, bottom, 0.0f, 1.0f, u0, v1 }, { right, bottom, 0.0f, 1.0f, u1, v1 } };
        static const DWORD states[][2] = {
            { D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
            { D3DRS_ALPHABLENDENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE },
            { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_CLIPPLANEENABLE, 0 },
            { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 }, { D3DRS_LIGHTING, FALSE },
            { D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF } };
        for (const DWORD (&state)[2] : states)
            device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
        static const DWORD samplers[][2] = {
            { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_LINEAR },
            { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, FALSE } };
        for (const DWORD (&state)[2] : samplers)
            device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetStreamSourceFreq(0, 1);
        device->SetVertexShader(0);
        device->SetPixelShader(0);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        device->SetTexture(0, texture);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner));
        device->SetTexture(0, 0);
    }
    before->Apply();
    before->Release();
    return shown;
}

void release()
{
    if (s_film)
        static_cast<IBase*>(s_film)->release();
    s_film = 0;
    s_tried = false;
}

} // namespace film
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
