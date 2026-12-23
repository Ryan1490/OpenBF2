// [CHOSEN, not recovered] DX11 renderer: shader reflection for DXBC.
#include "RhiReflect.h"
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>

namespace bf2rhi {

ShaderBindings reflectBindings(const void* bytecode, size_t size)
{
    ShaderBindings out;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(bytecode, size, __uuidof(ID3D11ShaderReflection),
                          reinterpret_cast<void**>(reflection.GetAddressOf()))) ||
        FAILED(reflection->GetDesc(&desc))) return out;
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(reflection->GetResourceBindingDesc(i, &bind))) continue;
        for (UINT slot = bind.BindPoint; slot < bind.BindPoint + bind.BindCount && slot < 32; ++slot) {
            if (bind.Type == D3D_SIT_CBUFFER) {
                out.constants |= 1u << slot;
                D3D11_SHADER_BUFFER_DESC buffer;
                if (slot < 4 && SUCCEEDED(reflection->GetConstantBufferByName(bind.Name)->GetDesc(&buffer)))
                    out.constantSize[slot] = buffer.Size;
            }
            else if (bind.Type == D3D_SIT_TEXTURE) out.textures |= 1u << slot;
            else if (bind.Type == D3D_SIT_SAMPLER) out.samplers |= 1u << slot;
        }
    }
    return out;
}

} // namespace bf2rhi
