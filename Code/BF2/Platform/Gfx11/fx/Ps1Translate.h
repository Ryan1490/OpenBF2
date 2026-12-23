// [CHOSEN, not recovered] DX11 renderer: translates Direct3D 9 ps_1_1 .. ps_1_4 bytecode (the effects' asm blocks)
// to shader model 5 HLSL.
#pragma once
#include "../../Gfx/Effect/EffectData.h"
#include "Sm5Link.h"
#include <string>

namespace bf2gfx11 {

// Emits `float4 main(...) : COLOR` for `bytecode`. Interface of the generated shader:
//   constants  cbuffer BF2Ps1 : register(b0) { float4 bf2_c[8]; }   c0..c7, clamped to -1..1 like the hardware did
//   textures   Texture2D or TextureCube bf2_t<stage> : register(t<stage>), bf2_s<stage> : register(s<stage>)
//   inputs     COLOR0, COLOR1, TEXCOORD0..5
// `cubeStages` has bit n set when stage n is bound to a cube map. Returns false with a reason for an instruction
// the translator does not know.
// With `varyings` the inputs are declared as that vertex shader's outputs (see Sm5Link.h).
// `depthStages` has bit n set when stage n is bound to a depth texture: it is compared (DepthSamplers.h), at the
// coordinate divided by its w, as the effects ask with TextureTransformFlags = PROJECTED.
bool translatePs1(const bf2fx::Bytes& bytecode, unsigned cubeStages, std::string& hlsl, std::string& error,
                  const std::vector<Varying>* varyings = nullptr, unsigned depthStages = 0);

} // namespace bf2gfx11
