// [CHOSEN, not recovered] DX11 renderer: rules D3D11 forgives and D3D12 does not, checked on a recorded list.
#pragma once
#include "Rhi.h"

namespace bf2rhi {

// Appends one message per broken rule (no duplicates). True if nothing was broken.
bool validate(const CommandList& list, std::vector<std::string>& messages);

} // namespace bf2rhi
