// [CHOSEN, not recovered] DX11 renderer: entry points of the D3D9 shaped layer. d3d9.h must be included first.
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace bf2d9 {

// Replaces Direct3DCreate9. The caller owns one reference. With d3d12 the devices render with Direct3D 12 and fall
// back to Direct3D 11, with a log line, when a D3D12 device cannot be made.
IDirect3D9* createDirect3D9(bool debugLayer, bool d3d12 = false, bool gpuValidation = false);
// Messages of the debug layer, for tests. The device must come from createDirect3D9.
std::vector<std::string> debugMessages(IDirect3DDevice9* device);
// Number of calls to methods the layer does not implement.
unsigned stubCount();
// [CHOSEN, not recovered] bf2rhi::PipelineCache::forget of the device in use.
void forgetPipelines();
// Whether the device in use makes something of warmPipeline (bf2rhi::PipelineCache::warm). On any thread. Not on small processors; BF2_DX_WARM=0 or 1 decides.
bool warmsPipelines();
void warmPipeline(const std::shared_ptr<const std::vector<unsigned char>>& vertex, const std::shared_ptr<const std::vector<unsigned char>>& pixel);

} // namespace bf2d9

// The D3DX effect entry points of the layer. Same contracts as D3DX; the device must be the layer's.
// d3dx9 effect headers must be included first.
extern "C" {
HRESULT WINAPI bf2d9_D3DXCreateEffect(IDirect3DDevice9* device, LPCVOID source, UINT size, const struct D3DXMACRO* defines,
    struct ID3DXInclude* include, DWORD flags, struct ID3DXEffectPool* pool, struct ID3DXEffect** effect,
    struct ID3DXBuffer** errors);
HRESULT WINAPI bf2d9_D3DXCreateEffectPool(struct ID3DXEffectPool** pool);
HRESULT WINAPI bf2d9_D3DXCreateEffectCompiler(LPCSTR source, UINT size, const struct D3DXMACRO* defines,
    struct ID3DXInclude* include, DWORD flags, struct ID3DXEffectCompiler** compiler, struct ID3DXBuffer** errors);
}
