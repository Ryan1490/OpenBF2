// [CHOSEN, not recovered] DX11/DX12 renderer: the card that draws, one answer for both backends and for IDirect3D9::GetAdapterIdentifier.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdlib>

namespace bf2rhi {

// A laptop often has two, and DXGI may give the weaker one first, the one inside the processor: the screen hangs on it. Windows tells which one is the
// stronger from version 1803 of Windows 10 on; before that it is the first one, as in Direct3D 9. BF2_DX_ADAPTER=<n> takes the n-th of DXGI's list.
inline Microsoft::WRL::ComPtr<IDXGIAdapter1> drawingCard(IDXGIFactory1* factory)
{
    Microsoft::WRL::ComPtr<IDXGIAdapter1> card;
    Microsoft::WRL::ComPtr<IDXGIFactory6> factory6;
    if (!factory) return card;
    if (const char* wanted = std::getenv("BF2_DX_ADAPTER"))
        if (SUCCEEDED(factory->EnumAdapters1(static_cast<UINT>(std::atoi(wanted)), &card))) return card;
    if (SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory6))) &&
        SUCCEEDED(factory6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&card)))) return card;
    if (FAILED(factory->EnumAdapters1(0, &card))) card.Reset();
    return card;
}

// The same for who has no factory yet. dxgi.dll is loaded by hand, as everywhere in this renderer: Direct3D 9 alone does not need it.
inline Microsoft::WRL::ComPtr<IDXGIAdapter1> drawingCard()
{
    using Create = HRESULT(WINAPI*)(REFIID, void**);
    const HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    const Create create = dxgi ? reinterpret_cast<Create>(GetProcAddress(dxgi, "CreateDXGIFactory1")) : nullptr;
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (!create || FAILED(create(IID_PPV_ARGS(&factory)))) return nullptr;
    return drawingCard(factory.Get());
}

} // namespace bf2rhi
