// [CHOSEN, not recovered] Pixel-profile table of the DX11/DX12 layer (openbf2 DX renderer; BF2_DX_NOPROFILETABLE=1 turns it off).
// Real D3DX refuses big HLSL shaders under ps_1_x, so the engine's search (EffectManager::compileEffect, ps_1_3, ps_1_4, ps_2_a, ...) ends in
// ps_2_a for most effects on D3D9. The layer compiles every text as SM5, so ps_1_3 always "works" and the engine then binds the halved Lights_1X.
// The table holds, per original effect (key = FNV-1a 64 of name + '|' + deobfuscated source), the pixel profile index that D3D9 ended in. It was made
// from a D3D9 run with BF2_DX_PROFILELOG=1 (see META/notes/graphics/dx12/profile-table-2026-12-22.md). For an effect that is not in the table, for
// example one of another mod, the compiler of Direct3D 9 is asked (refusedByDirect3D9, EffectManager.cpp).
#ifndef BF2_RENDDX9_RA_PROFILETABLE_H
#define BF2_RENDDX9_RA_PROFILETABLE_H

#include <cstddef>
#include <cstdint>

namespace dice {
namespace hfe {
namespace dx9rend {

std::uint64_t profileKey(const char* name, const void* source, std::size_t length);
/// True and the D3D9 pixel-profile index (0 ps_1_3, 1 ps_1_4, 2 ps_2_a, 3 ps_2_b, 4 ps_2_0) when the table knows the effect.
bool profileTableLookup(std::uint64_t key, int& psIndex);

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
