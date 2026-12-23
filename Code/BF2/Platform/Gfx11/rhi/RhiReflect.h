// [CHOSEN, not recovered] DX11 renderer: the registers a compiled shader reads.
#pragma once
#include "Rhi.h"

namespace bf2rhi {

// DXBC (shader model 4 and 5) through d3dcompiler. DXIL (shader model 6) needs DXC's reflection here.
ShaderBindings reflectBindings(const void* bytecode, size_t size);

} // namespace bf2rhi
