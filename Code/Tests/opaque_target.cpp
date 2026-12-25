// [CHOSEN, not recovered] docs/direct3d-12.md: a target without an alpha (X8R8G8B8) is read as one in Direct3D 9: the alpha is 1, whatever was copied into it.
// The same few pictures with the Direct3D 9 of Windows, the layer on Direct3D 11 and the layer on Direct3D 12. Needs a graphics card.
// Link it with what renddx9.cmd makes of Platform/Gfx11, Platform/Gfx and stripifier.cpp. A 9, a 1 or a 2 on the command line runs one of the three.
#include <d3d9.h>

#include <cstdio>
#include <cstdlib>

#include "../BF2/Platform/Gfx11/d9/D9.h"

namespace {

const UINT kSide = 64;
int g_failures = 0;

struct Vertex { float x, y, z; DWORD colour; float u, v; };

template <typename T> void drop(T*& p) { if (p) { p->Release(); p = 0; } }

// The colour in the middle of `picture`.
DWORD middle(IDirect3DDevice9* device, IDirect3DSurface9* picture)
{
    IDirect3DSurface9* memory = 0;
    D3DLOCKED_RECT lock;
    DWORD out = 0xDEADBEEF;
    if (SUCCEEDED(device->CreateOffscreenPlainSurface(kSide, kSide, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &memory, 0))
        && SUCCEEDED(device->GetRenderTargetData(picture, memory)) && SUCCEEDED(memory->LockRect(&lock, 0, D3DLOCK_READONLY)))
    {
        out = reinterpret_cast<const DWORD*>(static_cast<const char*>(lock.pBits) + lock.Pitch * (kSide / 2))[kSide / 2];
        memory->UnlockRect();
    }
    drop(memory);
    return out;
}

// `texture` over a white picture, as glass: with an alpha of 1 only its own colour is left.
DWORD overWhite(IDirect3DDevice9* device, IDirect3DTexture9* texture, IDirect3DSurface9* target)
{
    const D3DMATRIX one = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } };
    const Vertex quad[4] = { { -1, 1, .5f, 0xFFFFFFFF, 0, 0 }, { 1, 1, .5f, 0xFFFFFFFF, 1, 0 }, { -1, -1, .5f, 0xFFFFFFFF, 0, 1 }, { 1, -1, .5f, 0xFFFFFFFF, 1, 1 } };
    device->SetRenderTarget(0, target);
    device->Clear(0, 0, D3DCLEAR_TARGET, 0xFFFFFFFF, 1, 0);
    device->SetTransform(D3DTS_WORLD, &one);
    device->SetTransform(D3DTS_VIEW, &one);
    device->SetTransform(D3DTS_PROJECTION, &one);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ZENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    device->SetTexture(0, texture);
    device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    device->BeginScene();
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
    device->EndScene();
    device->SetTexture(0, 0);
    return middle(device, target);
}

void check(const char* card, const char* what, DWORD got, DWORD wanted)
{
    const bool good = (got & 0xFFFFFF) == (wanted & 0xFFFFFF);
    if (!good) ++g_failures;
    std::printf("%s %-11s %-46s %06lX, wanted %06lX\n", good ? "ok  " : "FAIL", card, what, got & 0xFFFFFF, wanted & 0xFFFFFF);
}

void run(const char* card, IDirect3D9* d3d, HWND window)
{
    D3DPRESENT_PARAMETERS p = {};
    p.BackBufferWidth = p.BackBufferHeight = kSide;
    p.BackBufferFormat = D3DFMT_A8R8G8B8;
    p.BackBufferCount = 1;
    p.SwapEffect = D3DSWAPEFFECT_DISCARD;
    p.hDeviceWindow = window;
    p.Windowed = TRUE;
    IDirect3DDevice9* device = 0;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &device)))
    {
        std::printf("FAIL %s: no device\n", card);
        ++g_failures;
        drop(d3d);
        return;
    }
    const DWORD colour = 0x004080C0;        // its alpha is 0
    IDirect3DSurface9 *screen = 0, *out = 0, *samples = 0;
    device->GetRenderTarget(0, &screen);
    device->CreateRenderTarget(kSide, kSide, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &out, 0);
    for (int kind = 0; kind < 5; ++kind)
    {
        static const char* const names[5] = { "the screen copied", "the screen copied, half as large", "samples put together",
                                              "samples put together, half as large", "a target with an alpha keeps it" };
        const UINT side = kind == 1 || kind == 3 ? kSide / 2 : kSide;
        IDirect3DTexture9* texture = 0;
        IDirect3DSurface9 *level = 0, *from = screen;
        if (FAILED(device->CreateTexture(side, side, 1, D3DUSAGE_RENDERTARGET, kind == 4 ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &texture, 0))) continue;
        texture->GetSurfaceLevel(0, &level);
        if (kind == 2 || kind == 3)
        {
            if (!samples && FAILED(device->CreateRenderTarget(kSide, kSide, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &samples, 0))) { drop(level); drop(texture); continue; }
            from = samples;
        }
        device->SetRenderTarget(0, from);
        device->Clear(0, 0, D3DCLEAR_TARGET, colour, 1, 0);
        const HRESULT copied = device->StretchRect(from, 0, level, 0, side == kSide ? D3DTEXF_NONE : D3DTEXF_LINEAR);
        if (FAILED(copied)) std::printf("     %-11s %-46s refused, 0x%08lX\n", card, names[kind], copied);
        else check(card, names[kind], overWhite(device, texture, out), kind == 4 ? 0xFFFFFF : colour);
        device->SetRenderTarget(0, screen);
        drop(level);
        drop(texture);
    }
    drop(samples);
    drop(out);
    drop(screen);
    drop(device);
    drop(d3d);
}

} // namespace

int main(int count, char** words)
{
    HWND window = CreateWindowA("STATIC", "opaque_target", WS_POPUP, 0, 0, kSide, kSide, 0, 0, GetModuleHandleA(0), 0);     // never shown
    const char* only = count > 1 ? words[1] : "";
    if (!*only || *only == '9') run("Direct3D 9", ::Direct3DCreate9(D3D_SDK_VERSION), window);
    if (!*only || *only == '1') run("Direct3D 11", bf2d9::createDirect3D9(false, false), window);
    if (!*only || *only == '2') run("Direct3D 12", bf2d9::createDirect3D9(false, true), window);
    std::printf("%d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
