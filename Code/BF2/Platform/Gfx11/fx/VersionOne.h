// [CHOSEN, not recovered] DX11 renderer: the constants of pixel shaders 1.1 to 1.4.
// Direct3D 9 holds them between -1 and 1, whatever is set (measured with the driver of an RTX 4070 Ti: 3 times 0.25 is 0.25; a register keeps
// its 1.6). Shader model 5 has no such limit. xpack draws ground, objects and water with these versions, and its night vision sets lights of 3
// and 4: without the limit every lamp dazzled.
// asm blocks have it from Ps1Translate; this is for shaders of these versions that are written in HLSL.
#pragma once
#include "../../Gfx/Effect/FxParser.h"
#include <string>

namespace bf2gfx11 {

// The text (functions and the entry point after them) in which every read of a float constant of `effect` is limited. What a function declares
// under the name of a constant stays, and so do a constant that it changes, arrays, and what is static or const.
std::string limitConstants(const std::string& text, const bf2fx::src::Effect& effect);

} // namespace bf2gfx11
