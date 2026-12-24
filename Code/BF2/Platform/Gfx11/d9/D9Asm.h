// [CHOSEN, not recovered] DX11 renderer: D3DXAssembleShader of the D3D9 layer for the renderer's own small
// assembly shaders (ps_1_x, ps_2_0 arithmetic and texld, vs_1_1 arithmetic). The result is D3D11 byte code that
// CreateVertexShader and CreatePixelShader of the layer accept.
#pragma once
#include "../../Gfx/Effect/EffectData.h"
#include <string>

namespace bf2d9 {

// HLSL with entry point `main` for a vs_1_1 or ps_2_x assembly text.
bool asmToHlsl(const std::string& source, bool& vertex, std::string& hlsl, std::string& error);
// Compiles and registers an assembly shader of any supported version.
bool assembleShader(const std::string& source, bf2fx::Bytes& code, std::string& error);

} // namespace bf2d9
