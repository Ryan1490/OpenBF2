// [CHOSEN, not recovered] DX11/DX12 renderer: a swap chain into full screen, for both backends. On the thread of the window.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi.h>

namespace bf2rhi {

// Windows refuses for a moment when the window has just come back in front. After a second the picture stays in the window, which covers the screen.
inline bool enterFullscreen(IDXGISwapChain* chain)
{
    for (int tries = 0; tries < 20; ++tries) {
        const HRESULT asked = chain->SetFullscreenState(TRUE, nullptr);
        if (asked == S_OK) return true;
        if (asked != DXGI_ERROR_NOT_CURRENTLY_AVAILABLE && asked != DXGI_STATUS_MODE_CHANGE_IN_PROGRESS) return SUCCEEDED(asked);
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        Sleep(50);
    }
    return false;
}

} // namespace bf2rhi
