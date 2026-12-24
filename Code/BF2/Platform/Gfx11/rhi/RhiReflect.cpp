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
                ID3D11ShaderReflectionConstantBuffer* const block = reflection->GetConstantBufferByName(bind.Name);
                if (slot >= 4 || FAILED(block->GetDesc(&buffer))) continue;
                out.constantSize[slot] = buffer.Size;
                for (UINT v = 0; v < buffer.Variables && !out.matrix; ++v) {
                    D3D11_SHADER_VARIABLE_DESC one;
                    D3D11_SHADER_TYPE_DESC type;
                    ID3D11ShaderReflectionVariable* const variable = block->GetVariableByIndex(v);
                    out.matrix = SUCCEEDED(variable->GetDesc(&one)) && (one.uFlags & D3D_SVF_USED) && SUCCEEDED(variable->GetType()->GetDesc(&type)) &&
                                 (type.Class == D3D_SVC_MATRIX_ROWS || type.Class == D3D_SVC_MATRIX_COLUMNS || type.Class == D3D_SVC_STRUCT ||
                                  (type.Class == D3D_SVC_VECTOR && type.Elements >= 4));    // one may be written as its rows
                }
            }
            else if (bind.Type == D3D_SIT_TEXTURE) out.textures |= 1u << slot;
            else if (bind.Type == D3D_SIT_SAMPLER) out.samplers |= 1u << slot;
        }
    }
    return out;
}

std::vector<VertexElement> reflectInputs(const void* bytecode, size_t size, std::vector<std::string>& names)
{
    std::vector<VertexElement> out;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(bytecode, size, __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(reflection.GetAddressOf()))) ||
        FAILED(reflection->GetDesc(&desc))) return out;
    names.clear();
    names.reserve(desc.InputParameters);
    for (UINT i = 0; i < desc.InputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC p;
        if (FAILED(reflection->GetInputParameterDesc(i, &p)) || p.SystemValueType != D3D_NAME_UNDEFINED) continue;
        names.push_back(p.SemanticName);
        VertexElement e = {};
        e.semantic = names.back().c_str();
        e.semanticIndex = p.SemanticIndex;
        e.offset = static_cast<uint32_t>(out.size()) * 16;
        e.format = p.ComponentType == D3D_REGISTER_COMPONENT_UINT32 ? Format::UByte4 : p.ComponentType == D3D_REGISTER_COMPONENT_SINT32 ? Format::Short4 : Format::Float4;
        out.push_back(e);
    }
    return out;
}

} // namespace bf2rhi
