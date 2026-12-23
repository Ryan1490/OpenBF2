// [CHOSEN, not recovered] DX11 renderer: ID3DXEffect, ID3DXEffectCompiler and ID3DXEffectPool on the D3D9 shaped
// layer. The facade is the one the macOS and Linux ports use (Platform/Gfx/Metal/Effect.cpp); only the compile
// route and the shader constants differ. Entry points: bf2d9_D3DXCreateEffect and friends (D9.h).
#include "D9Device.h"
#include "../DirectPass.h"
#include "../Switch.h"
#include "../fx/Sm5Compiler.h"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
#include <map>
#include <set>

namespace bf2gfx11 {
thread_local bool g_linkPasses = false;                     // read by loadEntry
void linkPassesToo(bool on) { g_linkPasses = on; }
}

// The parts of the native route the facade mentions outside it.
namespace bf2hitch {
enum Point { ShaderCreate };
struct Scope { explicit Scope(Point) {} };
}

#define BF2_FX_FACADE_D3D11 1
#include "../../Gfx/Metal/Effect.cpp"

namespace bf2gfx11 {
uint64_t g_directWrites = 0;
DirectPass* directPass(ID3DXEffect* effect) { return effect && active() ? static_cast<::Effect*>(effect)->directPass() : nullptr; }
}
