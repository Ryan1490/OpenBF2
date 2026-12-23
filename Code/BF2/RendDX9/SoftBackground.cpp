// [CHOSEN, not recovered] See SoftBackground.h.
#include "SoftBackground.h"

#include <d3d9.h>
#if defined(BF2_GFX_DX11)
#include "../Platform/Gfx11/Switch.h"
#endif

#include <cmath>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace soft {
namespace {

// The source of both shaders; the Direct3D 11/12 layer compiles it, Direct3D 9 takes the ps_2_0 below it, made from it with D3DCompile
// (d3dcompiler_47), optimisation 3, comments removed.
const char kBlurText[] =
    "sampler image : register(s0);\n"
    "float4 texel : register(c0);\n"
    "float4 main(float2 at : TEXCOORD0) : COLOR\n"
    "{\n"
    "    float3 sum = tex2D(image, at).rgb * 0.092667;\n"
    "    sum += (tex2D(image, at + texel.xy * 1.482285).rgb + tex2D(image, at - texel.xy * 1.482285).rgb) * 0.174812;\n"
    "    sum += (tex2D(image, at + texel.xy * 3.458742).rgb + tex2D(image, at - texel.xy * 3.458742).rgb) * 0.138408;\n"
    "    sum += (tex2D(image, at + texel.xy * 5.435382).rgb + tex2D(image, at - texel.xy * 5.435382).rgb) * 0.090911;\n"
    "    sum += (tex2D(image, at + texel.xy * 7.412306).rgb + tex2D(image, at - texel.xy * 7.412306).rgb) * 0.049537;\n"
    "    return float4(sum, 1);\n"
    "}\n";
const DWORD kBlur[] =
{
    0xFFFF0200, 0x05000051, 0xA00F0001, 0x3FBDBB84, 0x3E3301EB, 0x3DBDC832, 0x405D5C07, 0x05000051,
    0xA00F0002, 0x3E0DBAD4, 0x40ADEEA6, 0x3DBA2F8C, 0x40ED319C, 0x05000051, 0xA00F0003, 0x3D4AE74F,
    0x3F800000, 0x00000000, 0x00000000, 0x0200001F, 0x80000000, 0xB0030000, 0x0200001F, 0x90000000,
    0xA00F0800, 0x02000001, 0x80030000, 0xA0E40000, 0x04000004, 0x80030001, 0x80E40000, 0xA0000001,
    0xB0E40000, 0x04000004, 0x80030002, 0x80E40000, 0xA1000001, 0xB0E40000, 0x04000004, 0x80030003,
    0x80E40000, 0xA0FF0001, 0xB0E40000, 0x04000004, 0x80030004, 0x80E40000, 0xA1FF0001, 0xB0E40000,
    0x04000004, 0x80030005, 0x80E40000, 0xA0550002, 0xB0E40000, 0x04000004, 0x80030006, 0x80E40000,
    0xA1550002, 0xB0E40000, 0x04000004, 0x80030007, 0x80E40000, 0xA0FF0002, 0xB0E40000, 0x04000004,
    0x80030000, 0x80E40000, 0xA1FF0002, 0xB0E40000, 0x03000042, 0x800F0001, 0x80E40001, 0xA0E40800,
    0x03000042, 0x800F0002, 0x80E40002, 0xA0E40800, 0x03000042, 0x800F0008, 0xB0E40000, 0xA0E40800,
    0x03000042, 0x800F0003, 0x80E40003, 0xA0E40800, 0x03000042, 0x800F0004, 0x80E40004, 0xA0E40800,
    0x03000042, 0x800F0005, 0x80E40005, 0xA0E40800, 0x03000042, 0x800F0006, 0x80E40006, 0xA0E40800,
    0x03000042, 0x800F0007, 0x80E40007, 0xA0E40800, 0x03000042, 0x800F0000, 0x80E40000, 0xA0E40800,
    0x03000002, 0x80070001, 0x80E40001, 0x80E40002, 0x03000005, 0x80070001, 0x80E40001, 0xA0550001,
    0x04000004, 0x80070001, 0x80E40008, 0xA0AA0001, 0x80E40001, 0x03000002, 0x80070002, 0x80E40003,
    0x80E40004, 0x04000004, 0x80070001, 0x80E40002, 0xA0000002, 0x80E40001, 0x03000002, 0x80070002,
    0x80E40005, 0x80E40006, 0x04000004, 0x80070001, 0x80E40002, 0xA0AA0002, 0x80E40001, 0x03000002,
    0x80070000, 0x80E40000, 0x80E40007, 0x04000004, 0x80070000, 0x80E40000, 0xA0000003, 0x80E40001,
    0x02000001, 0x80080000, 0xA0550003, 0x02000001, 0x800F0800, 0x80E40000, 0x0000FFFF
};

const char kLookText[] =
    "sampler image : register(s0);\n"
    "float4 look : register(c0);\n"      // grey, light, strength
    "float4 main(float2 at : TEXCOORD0) : COLOR\n"
    "{\n"
    "    float3 colour = tex2D(image, at).rgb;\n"
    "    colour = lerp(colour, dot(colour, float3(0.299, 0.587, 0.114)), look.x) * look.y;\n"
    "    return float4(colour, look.z);\n"
    "}\n";
const DWORD kLook[] =
{
    0xFFFF0200, 0x05000051, 0xA00F0001, 0x3E991687, 0x3F1645A2, 0x3DE978D5, 0x00000000, 0x0200001F,
    0x80000000, 0xB0030000, 0x0200001F, 0x90000000, 0xA00F0800, 0x03000042, 0x800F0000, 0xB0E40000,
    0xA0E40800, 0x03000008, 0x80080000, 0x80E40000, 0xA0E40001, 0x04000012, 0x80070001, 0xA0000000,
    0x80FF0000, 0x80E40000, 0x03000005, 0x80070000, 0x80E40001, 0xA0550000, 0x02000001, 0x80080000,
    0xA0AA0000, 0x02000001, 0x800F0800, 0x80E40000, 0x0000FFFF
};

const float kGrey = 0.65f, kLight = 0.68f;

struct Copy
{
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;
    UINT               width, height;
};

struct State
{
    IDirect3DSurface9*     whole;           // without samples; only for a target that has them
    Copy                   half, quarter[2];
    IDirect3DPixelShader9* blur;
    IDirect3DPixelShader9* look;
    D3DSURFACE_DESC        made;            // the target all this is for
    bool                   failed;          // for that target; not tried again
};
State g_state;

template <class T> void drop(T*& what)
{
    if (what)
        what->Release();
    what = 0;
}

bool make(IDirect3DDevice9* device, Copy& copy, UINT width, UINT height)
{
    copy.width = width ? width : 1;
    copy.height = height ? height : 1;
    return SUCCEEDED(device->CreateTexture(copy.width, copy.height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                                           &copy.texture, 0))
        && SUCCEEDED(copy.texture->GetSurfaceLevel(0, &copy.surface));
}

bool makeShader(IDirect3DDevice9* device, const DWORD* code, const char* text, IDirect3DPixelShader9** out)
{
#if defined(BF2_GFX_DX11)
    if (bf2gfx11::active())
        return bf2gfx11::createPixelShader(device, text, "ps_2_0", out);
#endif
    (void)text;
    return SUCCEEDED(device->CreatePixelShader(code, out));
}

bool ready(IDirect3DDevice9* device, const D3DSURFACE_DESC& target)
{
    State& s = g_state;
    if (s.made.Width == target.Width && s.made.Height == target.Height && s.made.MultiSampleType == target.MultiSampleType
        && s.made.Format == target.Format)
        return !s.failed;
    release();
    s.made = target;
    const bool samples = target.MultiSampleType != D3DMULTISAMPLE_NONE;
    s.failed = (samples && FAILED(device->CreateRenderTarget(target.Width, target.Height, target.Format, D3DMULTISAMPLE_NONE, 0,
                                                             FALSE, &s.whole, 0)))
        || !make(device, s.half, target.Width / 2, target.Height / 2)
        || !make(device, s.quarter[0], target.Width / 4, target.Height / 4)
        || !make(device, s.quarter[1], target.Width / 4, target.Height / 4)
        || !makeShader(device, kBlur, kBlurText, &s.blur) || !makeShader(device, kLook, kLookText, &s.look);
    if (s.failed)
    {
        const D3DSURFACE_DESC tried = target;
        release();
        s.made = tried;
        s.failed = true;
    }
    return !s.failed;
}

// `from` over the render target, which it covers; of both only the part `area` (left, top, right, bottom in pixels).
void pass(IDirect3DDevice9* device, IDirect3DPixelShader9* shader, const Copy& from, UINT width, UINT height,
          const float* constant, const float* area = 0)
{
    struct Corner { float x, y, z, w, u, v; };
    const float whole[4] = { 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height) };
    const float* const at = area ? area : whole;
    Corner corners[4];
    for (int i = 0; i < 4; ++i)
    {
        const float x = at[i & 1 ? 2 : 0], y = at[i & 2 ? 3 : 1];
        const Corner corner = { x - 0.5f, y - 0.5f, 0.0f, 1.0f, x / whole[2], y / whole[3] };
        corners[i] = corner;
    }
    device->SetTexture(0, from.texture);
    device->SetPixelShader(shader);
    device->SetPixelShaderConstantF(0, constant, 1);
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner));
}

} // anonymous namespace

bool draw(IDirect3DDevice9* device, IDirect3DSurface9* target, float strength, const float* sheet)
{
    State& s = g_state;
    D3DSURFACE_DESC desc;
    IDirect3DStateBlock9* before = 0;
    if (!device || !target || (strength <= 0.0f && !sheet) || FAILED(target->GetDesc(&desc)) || !ready(device, desc)
        || FAILED(device->CreateStateBlock(D3DSBT_ALL, &before)))
        return false;
    IDirect3DSurface9* source = target;
    bool copied = !s.whole || SUCCEEDED(device->StretchRect(target, 0, s.whole, 0, D3DTEXF_NONE));
    source = s.whole ? s.whole : target;
    copied = copied && SUCCEEDED(device->StretchRect(source, 0, s.half.surface, 0, D3DTEXF_LINEAR))
          && SUCCEEDED(device->StretchRect(s.half.surface, 0, s.quarter[0].surface, 0, D3DTEXF_LINEAR));
    if (copied)
    {
        IDirect3DSurface9* depth = 0;
        device->GetDepthStencilSurface(&depth);
        device->SetDepthStencilSurface(0);          // it may have samples, and these targets have none
        static const DWORD states[][2] = {
            { D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
            { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE },
            { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 },
            { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 }, { D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF },
            { D3DRS_ALPHABLENDENABLE, FALSE }, { D3DRS_SEPARATEALPHABLENDENABLE, FALSE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD },
            { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA } };
        for (const DWORD (&state)[2] : states)
            device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
        static const DWORD samplers[][2] = {
            { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_LINEAR },
            { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, FALSE },
            { D3DSAMP_MAXMIPLEVEL, 0 }, { D3DSAMP_MIPMAPLODBIAS, 0 } };
        for (const DWORD (&state)[2] : samplers)
            device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
        device->SetStreamSourceFreq(0, 1);
        device->SetVertexShader(0);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);

        const Copy& a = s.quarter[0];
        const Copy& b = s.quarter[1];
        // As wide on every screen. Each of the nine points reads two texels at once; further apart than one they would leave some
        // out, which shows as a grid. So a larger screen is blurred more often instead: the widths add up as squares.
        const float wide = desc.Height > 1080 ? desc.Height / 1080.0f : 1.0f;
        int times = 1;
        while (times < 4 && wide * wide > times)
            ++times;
        const float spread = wide / std::sqrt(static_cast<float>(times));
        const float across[4] = { spread / a.width, 0.0f, 0.0f, 0.0f }, down[4] = { 0.0f, spread / a.height, 0.0f, 0.0f };
        for (int i = 0; i < times; ++i)
        {
            device->SetRenderTarget(0, b.surface);
            pass(device, s.blur, a, b.width, b.height, across);
            device->SetTexture(0, 0);
            device->SetRenderTarget(0, a.surface);
            pass(device, s.blur, b, a.width, a.height, down);
            device->SetTexture(0, 0);
        }
        device->SetRenderTarget(0, target);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        float look[4] = { kGrey, kLight, strength < 1.0f ? strength : 1.0f, 0.0f };
        if (strength > 0.0f)
            pass(device, s.look, a, desc.Width, desc.Height, look);
        look[2] = 1.0f;
        if (sheet && strength < 1.0f)
            pass(device, s.look, a, desc.Width, desc.Height, look, sheet);
        device->SetTexture(0, 0);
        device->SetDepthStencilSurface(depth);
        drop(depth);
    }
    before->Apply();
    before->Release();
    return copied;
}

void release()
{
    State& s = g_state;
    drop(s.whole);
    Copy* const copies[] = { &s.half, &s.quarter[0], &s.quarter[1] };
    for (Copy* copy : copies)
    {
        drop(copy->surface);
        drop(copy->texture);
    }
    drop(s.blur);
    drop(s.look);
    s.made = D3DSURFACE_DESC();
    s.failed = false;
}

} // namespace soft
} // namespace dx9rend
} // namespace hfe
} // namespace dice
