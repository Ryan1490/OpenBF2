// [CHOSEN, not recovered] DX11 renderer: hardware shadow maps.
// Direct3D 9 drivers give a depth texture (D16, D24X8, D24S8) a meaning of its own: tex2D, tex2Dproj and tex2Dlod do
// not return the depth, they compare it with the z of the coordinate and return the filtered answer. BF2's shaders
// count on it when the card is an NVIDIA one (RaCommon.fx, getShadowFactorNV), and so do OpenBF2's sun shadows.
// Shader model 5 has an instruction and a kind of sampler for that, so a pixel shader that reads such a texture is
// compiled a second time from a text in which the sampler is a Texture2D and a SamplerComparisonState.
#pragma once
#include "../../Gfx/Effect/FxParser.h"
#include <cstdint>
#include <string>
#include <vector>

namespace bf2gfx11 {

// A sampler of the effect text and the Direct3D 9 stage the compiler gave it.
struct StageSampler {
    std::string name;
    uint32_t stage = 0;
};

// Rewrites `text` (the text `effect` was parsed from) and `wrapper` (the entry point after it) so that `depth` are
// comparison samplers: their declarations, the calls that take them, and a second version of every function they are
// handed to. The registers of the samplers stay; the texture of sampler X is bf2_t_X, its sampler bf2_s_X.
// `projected`: tex2D divides a coordinate of four components by its w. Shader models 1.1 to 1.3 leave that to
// TextureTransformFlags, and the effects set it for their shadow maps.
// False with a message when a sampler is used in a way this does not know; the outputs are then of no use.
bool compareDepth(const std::string& text, const bf2fx::src::Effect& effect, const std::vector<StageSampler>& depth,
                  bool projected, std::string& outText, std::string& wrapper, std::string& error);

} // namespace bf2gfx11
