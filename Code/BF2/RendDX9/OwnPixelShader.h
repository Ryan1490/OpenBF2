// [CHOSEN, not recovered] A pixel shader that the engine brings itself, outside of an effect. It is there twice: its text, and the ps_2_0 made
// from it with D3DCompile (d3dcompiler_47), optimisation 3, comments removed. Direct3D 9 takes the second, the Direct3D 11/12 layer compiles the
// first: it takes no byte code of Direct3D 9 (docs/direct3d-12.md).

#ifndef RENDDX9_OWNPIXELSHADER_H
#define RENDDX9_OWNPIXELSHADER_H

#include <d3d9.h>
#if defined(BF2_GFX_DX11)
#include "../Platform/Gfx11/Switch.h"
#endif

namespace dice {
namespace hfe {
namespace dx9rend {

inline bool makePixelShader(IDirect3DDevice9* device, const DWORD* code, const char* text, IDirect3DPixelShader9** out)
{
#if defined(BF2_GFX_DX11)
    if (bf2gfx11::active())
        return bf2gfx11::createPixelShader(device, text, "ps_2_0", out);
#endif
    (void)text;
    return SUCCEEDED(device->CreatePixelShader(code, out));
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_OWNPIXELSHADER_H
