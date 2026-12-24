// [CHOSEN, not recovered] See DeepPicture.h.
#include "DeepPicture.h"

#if defined(_WIN32) || defined(BF2_IMAGE_RENDDX9)    // the image of the game has no use for this, and outside Windows no d3d9.h

#include "OwnPixelShader.h"

#include <d3d9.h>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace deep {
namespace {

// OwnPixelShader.h. The grain stands still, and stays within half a step of 8 bits, less the sixteenth that a card may be off when it
// rounds: a colour that 8 bits can hold comes out as it was.
const char kGrainText[] =
    "sampler image : register(s0);\n"
    "float4 main(float2 at : TEXCOORD0, float2 pixel : TEXCOORD1) : COLOR\n"
    "{\n"
    "    float grain = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));\n"
    "    return float4(tex2D(image, at).rgb + (grain - 0.5) * (0.86 / 255.0), 1);\n"
    "}\n";
const DWORD kGrain[] =
{
    0xFFFF0200, 0x05000051, 0xA00F0000, 0x3D897143, 0x3BBF4590, 0x00000000, 0x4253EE82, 0x05000051,
    0xA00F0001, 0xBF000000, 0x3B5D05FC, 0x3F800000, 0x00000000, 0x0200001F, 0x80000000, 0xB0030000,
    0x0200001F, 0x80000000, 0xB0030001, 0x0200001F, 0x90000000, 0xA00F0800, 0x03000042, 0x800F0000,
    0xB0E40000, 0xA0E40800, 0x0400005A, 0x80080000, 0xB0E40001, 0xA0E40000, 0xA0AA0000, 0x02000013,
    0x80080000, 0x80FF0000, 0x03000005, 0x80080000, 0x80FF0000, 0xA0FF0000, 0x02000013, 0x80080000,
    0x80FF0000, 0x03000002, 0x80080000, 0x80FF0000, 0xA0000001, 0x04000004, 0x80070000, 0x80FF0000,
    0xA0550001, 0x80E40000, 0x02000001, 0x80080000, 0xA0AA0001, 0x02000001, 0x800F0800, 0x80E40000,
    0x0000FFFF
};

// The same for a texture that holds the squares of the colours.
const char kRootText[] =
    "sampler image : register(s0);\n"
    "float4 main(float2 at : TEXCOORD0, float2 pixel : TEXCOORD1) : COLOR\n"
    "{\n"
    "    float grain = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));\n"
    "    return float4(sqrt(tex2D(image, at).rgb) + (grain - 0.5) * (0.86 / 255.0), 1);\n"
    "}\n";
const DWORD kRoot[] =
{
    0xFFFF0200, 0x05000051, 0xA00F0000, 0x3D897143, 0x3BBF4590, 0x00000000, 0x4253EE82, 0x05000051,
    0xA00F0001, 0xBF000000, 0x3B5D05FC, 0x3F800000, 0x00000000, 0x0200001F, 0x80000000, 0xB0030000,
    0x0200001F, 0x80000000, 0xB0030001, 0x0200001F, 0x90000000, 0xA00F0800, 0x03000042, 0x800F0000,
    0xB0E40000, 0xA0E40800, 0x0400005A, 0x80080000, 0xB0E40001, 0xA0E40000, 0xA0AA0000, 0x02000013,
    0x80080000, 0x80FF0000, 0x03000005, 0x80080000, 0x80FF0000, 0xA0FF0000, 0x02000013, 0x80080000,
    0x80FF0000, 0x03000002, 0x80080000, 0x80FF0000, 0xA0000001, 0x02000007, 0x80010000, 0x80000000,
    0x02000006, 0x80010001, 0x80000000, 0x02000007, 0x80080001, 0x80550000, 0x02000007, 0x80010000,
    0x80AA0000, 0x02000006, 0x80040001, 0x80000000, 0x02000006, 0x80020001, 0x80FF0001, 0x04000004,
    0x80070000, 0x80FF0000, 0xA0550001, 0x80E40001, 0x02000001, 0x80080000, 0xA0AA0001, 0x02000001,
    0x800F0800, 0x80E40000, 0x0000FFFF
};

struct State
{
    IDirect3DSurface9*     drawn;       // with the samples of the back buffer
    IDirect3DTexture9*     whole;       // one for each pixel; `drawn` is its surface when the back buffer has no more either
    IDirect3DPixelShader9* grain;
    // Drivers put the samples of 8 bits together in the light that they stand for: half white and half black is 186 of 255, not 128, or edges
    // against the sky would eat into what is thin. They do not for other formats. So here every sample is squared before, and the root taken
    // after.
    bool                   squares;
    IDirect3DStateBlock9*  before;      // the state that show() finds; one for all pictures, as making it takes longer than the rest
    D3DSURFACE_DESC        made;        // the back buffer that all this is for; with nothing in `drawn`, one that got nothing
};
State g_state;

bool isFor(const D3DSURFACE_DESC& back)
{
    const D3DSURFACE_DESC& made = g_state.made;
    return made.Width == back.Width && made.Height == back.Height && made.Format == back.Format
        && made.MultiSampleType == back.MultiSampleType && made.MultiSampleQuality == back.MultiSampleQuality;
}

void giveUp(const D3DSURFACE_DESC& back)
{
    release();
    g_state.made = back;
}

// Glass, smoke and lights are laid over what is there: a card may draw into this format and still not do that.
bool mixes(IDirect3DDevice9* device, D3DFORMAT format)
{
    IDirect3D9* d3d = 0;
    D3DDEVICE_CREATION_PARAMETERS made;
    D3DDISPLAYMODE mode;
    if (FAILED(device->GetCreationParameters(&made)) || FAILED(device->GetDisplayMode(0, &mode)) || FAILED(device->GetDirect3D(&d3d)))
        return false;
    const bool answer = SUCCEEDED(d3d->CheckDeviceFormat(made.AdapterOrdinal, made.DeviceType, mode.Format,
        D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING, D3DRTYPE_TEXTURE, format));
    d3d->Release();
    return answer;
}

// `square`: every sample of the target by itself, in place of the picture.
bool draw(IDirect3DDevice9* device, const D3DSURFACE_DESC& back, bool square)
{
    static const DWORD states[][2] = {
        { D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
        { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE },
        { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 },
        { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0xF }, { D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF },
        { D3DRS_ALPHABLENDENABLE, FALSE } };
    for (const DWORD (&state)[2] : states)
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
    static const DWORD squaring[][2] = {
        { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD }, { D3DRS_SEPARATEALPHABLENDENABLE, FALSE },
        { D3DRS_SRCBLEND, D3DBLEND_ZERO }, { D3DRS_DESTBLEND, D3DBLEND_DESTCOLOR } };
    if (square)
        for (const DWORD (&state)[2] : squaring)
            device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state[0]), state[1]);
    static const DWORD samplers[][2] = {
        { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_POINT },
        { D3DSAMP_MAGFILTER, D3DTEXF_POINT }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, FALSE },
        { D3DSAMP_MAXMIPLEVEL, 0 } };
    for (const DWORD (&state)[2] : samplers)
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(state[0]), state[1]);
    device->SetStreamSourceFreq(0, 1);
    device->SetVertexShader(0);
    device->SetPixelShader(g_state.grain);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX2);
    device->SetTexture(0, square ? 0 : g_state.whole);

    struct Corner { float x, y, z, w, u, v, column, row; };
    Corner corners[4];
    for (int i = 0; i < 4; ++i)
    {
        const float u = i & 1 ? 1.0f : 0.0f, v = i & 2 ? 1.0f : 0.0f;
        const Corner corner = { u * back.Width - 0.5f, v * back.Height - 0.5f, 0.0f, 1.0f, u, v, u * back.Width, v * back.Height };
        corners[i] = corner;
    }
    const bool drawn = SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner)));
    device->SetTexture(0, 0);
    return drawn;
}

} // anonymous namespace

IDirect3DSurface9* target(IDirect3DDevice9* device, IDirect3DSurface9* back)
{
    State& s = g_state;
    D3DSURFACE_DESC desc;
    if (!device || !back || FAILED(back->GetDesc(&desc)))
        return 0;
    if (isFor(desc))
        return s.drawn;
    release();
    s.made = desc;
    D3DCAPS9 caps;
    s.squares = desc.MultiSampleType != D3DMULTISAMPLE_NONE && SUCCEEDED(device->GetDeviceCaps(&caps))
             && (caps.DestBlendCaps & D3DPBLENDCAPS_DESTCOLOR);
    const D3DFORMAT format = D3DFMT_A16B16G16R16;
    if (!mixes(device, format)
        || FAILED(device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT, &s.whole, 0))
        || FAILED(desc.MultiSampleType == D3DMULTISAMPLE_NONE
                      ? s.whole->GetSurfaceLevel(0, &s.drawn)
                      : device->CreateRenderTarget(desc.Width, desc.Height, format, desc.MultiSampleType, desc.MultiSampleQuality,
                                                   FALSE, &s.drawn, 0))
        || !makePixelShader(device, s.squares ? kRoot : kGrain, s.squares ? kRootText : kGrainText, &s.grain))
        giveUp(desc);
    return s.drawn;
}

void leave() { giveUp(D3DSURFACE_DESC(g_state.made)); }

bool show(IDirect3DDevice9* device, IDirect3DSurface9* back)
{
    State& s = g_state;
    D3DSURFACE_DESC desc;
    if (!device || !back || !s.drawn || FAILED(back->GetDesc(&desc)) || !isFor(desc))
        return false;
    IDirect3DSurface9* level = 0;
    bool shown = SUCCEEDED(s.before ? s.before->Capture() : device->CreateStateBlock(D3DSBT_ALL, &s.before));
    if (shown && s.squares)
    {
        device->SetRenderTarget(0, s.drawn);
        shown = draw(device, desc, true);
    }
    shown = shown && SUCCEEDED(s.whole->GetSurfaceLevel(0, &level))
         && (level == s.drawn || SUCCEEDED(device->StretchRect(s.drawn, 0, level, 0, D3DTEXF_NONE)));
    device->SetRenderTarget(0, back);
    shown = shown && draw(device, desc, false);
    if (s.before)
        s.before->Apply();
    if (level)
        level->Release();
    if (!shown)
        giveUp(desc);
    return shown;
}

void release()
{
    State& s = g_state;
    if (s.drawn)
        s.drawn->Release();
    if (s.whole)
        s.whole->Release();
    if (s.grain)
        s.grain->Release();
    if (s.before)
        s.before->Release();
    s = State();
}

} // namespace deep
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // _WIN32 || BF2_IMAGE_RENDDX9
