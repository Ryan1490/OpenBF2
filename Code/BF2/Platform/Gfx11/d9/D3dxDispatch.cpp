// [CHOSEN, not recovered] DX11 renderer: the D3DX functions that cannot work on the D3D9 layer with d3dx9_25.dll
// (they produce or read D3D9 shader byte code), and the rest of D3dx9_25.def, so that Direct3D 11 loads no
// d3dx9 DLL at all. The renderer's calls land here: with D3D9 they go on to
// d3dx9_25.dll, with D3D11 to the layer and the portable code of Platform/Gfx/Metal/D3DX*.cpp.
#include <atomic>
#include "D9Device.h"
#include "D9.h"
#include "D9Asm.h"
#include "../fx/Sm5Compiler.h"
#include "../Switch.h"
#include <d3d11.h>
#include "../../../Core/DepthMode.h"   // BF2_DX_REVDEPTH
#include <cstdlib>
#include <cstring>

namespace bf2gfx11 {

namespace {

bool environmentSet(const char* name)
{
    char value[8] = {};
    const DWORD n = GetEnvironmentVariableA(name, value, sizeof value);
    return n == 1 && value[0] == '1';
}

bool wantsD3D12()
{
    static const bool on = environmentSet("BF2_GFX_DX12");
    return on;
}

// The layer needs feature level 11.0. A card without Direct3D 12 gets Direct3D 11 (Direct3D::CreateDevice).
bool hasDirect3D11()
{
    const HMODULE library = LoadLibraryA("d3d11.dll");
    const PFN_D3D11_CREATE_DEVICE create =
        library ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(library, "D3D11CreateDevice")) : nullptr;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    const HRESULT hr = create ? create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &level, 1, D3D11_SDK_VERSION, nullptr, nullptr, nullptr)
                              : E_NOINTERFACE;
    if (FAILED(hr)) bf2d9::log("renderer: no Direct3D 11 here (0x%08lX), Direct3D 9 is used", static_cast<unsigned long>(hr));
    return SUCCEEDED(hr);
}

std::string g_cacheFolder, g_mod, g_profileFolder;
const char* g_inUse = "d3d9";

void makeFolders(const std::string& path)
{
    for (size_t at = path.find('\\', 3); at != std::string::npos; at = path.find('\\', at + 1))
        CreateDirectoryA(path.substr(0, at).c_str(), nullptr);
    CreateDirectoryA(path.c_str(), nullptr);
}

} // namespace

void setCacheFolder(const std::string& folder)
{
    g_profileFolder = folder;
    for (char& c : g_profileFolder) if (c == '/') c = '\\';
    while (!g_profileFolder.empty() && g_profileFolder.back() == '\\') g_profileFolder.pop_back();
}

const char* rendererInUse() { return g_inUse; }
void setRendererInUse(const char* name) { g_inUse = name; }

void forgetShaders()
{
    if (g_cacheFolder.empty()) return;
    WIN32_FIND_DATAA found;
    const HANDLE search = FindFirstFileA((g_cacheFolder + "\\*.dxbc").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileA((g_cacheFolder + "\\" + found.cFileName).c_str());
        while (FindNextFileA(search, &found));
        FindClose(search);
    }
    bf2d9::forgetPipelines();
}

void setMod(const std::string& folder)
{
    const std::string name = folder.substr(folder.find_last_of("\\/") + 1);
    g_mod.clear();
    for (char c : name) g_mod += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ? c : '_';
}

std::string pipelineArchive()
{
    return g_cacheFolder.empty() ? std::string() : g_cacheFolder + "\\pipelines-" + (g_mod.empty() ? "bf2" : g_mod) + ".bin";
}

bool active()
{
    // [CHOSEN, not recovered] Without a card or a system for Direct3D 11 the game starts on Direct3D 9 all the same.
    static const bool on = (wantsD3D12() || environmentSet("BF2_GFX_DX11")) && hasDirect3D11();
    return on;
}

const char* rendererName()
{
    return !active() ? "dx9" : (wantsD3D12() ? "dx12" : "dx11");
}

IDirect3D9* createDirect3D(unsigned sdkVersion, bool reversedDepth)
{
    if (active()) {
        const bool d3d12 = wantsD3D12();
        bf2d9::log("renderer: Direct3D %d", d3d12 ? 12 : 11);
        // [CHOSEN, not recovered] docs/direct3d-12.md, "Depth". Before any surface or projection exists; never for Direct3D 9.
        const char* const asked = std::getenv("BF2_DX_REVDEPTH");
        bf2depth::setReversed(asked && asked[0] ? asked[0] != '0' : reversedDepth);
        bf2d9::log(bf2depth::reversed() ? "depth: reversed, 32-bit float" : "depth: as with Direct3D 9");
        // The compiled shaders of a mod are kept in the profile of the player, dx11-shaders or dx12-shaders. The folder of the game may not be written to.
        if (!g_profileFolder.empty()) g_cacheFolder = g_profileFolder + "\\" + rendererName() + "-shaders";
        else {
            char path[MAX_PATH] = {};
            const DWORD length = GetModuleFileNameA(nullptr, path, sizeof path);
            const std::string program(path, length < sizeof path ? length : 0);
            if (!program.empty()) g_cacheFolder = program.substr(0, program.find_last_of("\\/")) + "\\" + rendererName() + "-shader-cache";
        }
        if (!g_cacheFolder.empty()) {
            makeFolders(g_cacheFolder);
            setShaderCache(g_cacheFolder);
        }
        return bf2d9::createDirect3D9(environmentSet(d3d12 ? "BF2_GFX_DX12_DEBUG" : "BF2_GFX_DX11_DEBUG"), d3d12,
                                      d3d12 && environmentSet("BF2_GFX_DX12_GBV"));
    }
    return Direct3DCreate9(sdkVersion);
}

} // namespace bf2gfx11

namespace {

template<class F> F d3dx(const char* name)
{
    static const HMODULE dll = LoadLibraryA("d3dx9_25.dll");
    const F function = dll ? reinterpret_cast<F>(GetProcAddress(dll, name)) : nullptr;
    if (!function) {
        bf2d9::log("d3dx9_25.dll: %s is missing", name);
        std::abort();
    }
    return function;
}
#define BF2_D3DX(name) d3dx<decltype(&name)>(#name)

class Buffer final : public ID3DXBuffer {
public:
    explicit Buffer(std::vector<uint8_t> b) : bytes_(std::move(b)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override
    {
        if (out) *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG n = --references_;
        if (!n) delete this;
        return n;
    }
    void* STDMETHODCALLTYPE GetBufferPointer() override { return bytes_.data(); }
    DWORD STDMETHODCALLTYPE GetBufferSize() override { return static_cast<DWORD>(bytes_.size()); }

private:
    std::atomic<ULONG> references_{ 1 };
    std::vector<uint8_t> bytes_;
};

} // namespace

extern "C" {

HRESULT WINAPI D3DXCreateEffect(IDirect3DDevice9* device, LPCVOID source, UINT size, const D3DXMACRO* defines,
                                ID3DXInclude* include, DWORD flags, ID3DXEffectPool* pool, ID3DXEffect** effect,
                                ID3DXBuffer** errors)
{
    if (bf2gfx11::active())
        return bf2d9_D3DXCreateEffect(device, source, size, defines, include, flags, pool, effect, errors);
    return BF2_D3DX(D3DXCreateEffect)(device, source, size, defines, include, flags, pool, effect, errors);
}

HRESULT WINAPI D3DXCreateEffectPool(ID3DXEffectPool** pool)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateEffectPool(pool);
    return BF2_D3DX(D3DXCreateEffectPool)(pool);
}

HRESULT WINAPI D3DXCreateEffectCompiler(LPCSTR source, UINT size, const D3DXMACRO* defines, ID3DXInclude* include,
                                        DWORD flags, ID3DXEffectCompiler** compiler, ID3DXBuffer** errors)
{
    if (bf2gfx11::active())
        return bf2d9_D3DXCreateEffectCompiler(source, size, defines, include, flags, compiler, errors);
    return BF2_D3DX(D3DXCreateEffectCompiler)(source, size, defines, include, flags, compiler, errors);
}

HRESULT WINAPI D3DXAssembleShader(LPCSTR source, UINT size, const D3DXMACRO* defines, LPD3DXINCLUDE include,
                                  DWORD flags, LPD3DXBUFFER* shader, LPD3DXBUFFER* errors)
{
    if (!bf2gfx11::active())
        return BF2_D3DX(D3DXAssembleShader)(source, size, defines, include, flags, shader, errors);
    if (shader) *shader = nullptr;
    if (errors) *errors = nullptr;
    if (!source || !shader) return D3DERR_INVALIDCALL;
    bf2fx::Bytes code;
    std::string error;
    if (!bf2d9::assembleShader(std::string(source, size), code, error)) {
        bf2d9::log("D3DXAssembleShader: %s", error.c_str());
        if (errors) *errors = new Buffer(std::vector<uint8_t>(error.c_str(), error.c_str() + error.size() + 1));
        return E_FAIL;
    }
    *shader = new Buffer(code);
    return D3D_OK;
}

DWORD WINAPI D3DXGetShaderVersion(const DWORD* function)
{
    if (!bf2gfx11::active()) return BF2_D3DX(D3DXGetShaderVersion)(function);
    bf2fx::Bytes code;
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    if (!function || !bf2d9::findCompiled(function, code, source)) return 0;
    if (!source) return D3DVS_VERSION(3, 0); // vertex shaders keep no profile
    std::string p = source->job.profile; // ps_M_m
    // [CHOSEN, not recovered] An asm block of an effect has no profile; D3D9 reports the version named in its first token (ps_1_3 ...).
    // Answering ps_3_0 made the engine bind "Lights" instead of "Lights_1X" (doubled sun on leaves). BF2_DX_NOASMVERSION=1: the old answer.
    static const bool oldAnswer = std::getenv("BF2_DX_NOASMVERSION") != nullptr;
    if (p.size() < 6 && !oldAnswer) {
        const std::string& a = source->job.asmText;
        std::size_t i = 0;
        while (i < a.size() && (a[i] == ' ' || a[i] == '\t' || a[i] == '\r' || a[i] == '\n')) ++i;
        if (a.size() >= i + 6 && a.compare(i, 3, "ps_") == 0 && a[i + 4] == '_') p = a.substr(i, 6);
    }
    if (p.size() < 6) return D3DPS_VERSION(3, 0);
    return D3DPS_VERSION(p[3] - '0', p[5] >= '0' && p[5] <= '9' ? p[5] - '0' : 1);
}

HRESULT WINAPI D3DXDisassembleEffect(ID3DXEffect* effect, BOOL colour, ID3DXBuffer** out)
{
    if (!bf2gfx11::active()) return BF2_D3DX(D3DXDisassembleEffect)(effect, colour, out);
    if (out) *out = nullptr;
    bf2d9::log("D3DXDisassembleEffect is not available with Direct3D 11");
    return D3DERR_INVALIDCALL;
}

HRESULT WINAPI D3DXGetShaderConstantTable(const DWORD* function, ID3DXConstantTable** table)
{
    if (!bf2gfx11::active()) return BF2_D3DX(D3DXGetShaderConstantTable)(function, table);
    if (table) *table = nullptr;
    bf2d9::log("D3DXGetShaderConstantTable is not available with Direct3D 11");
    return D3DERR_INVALIDCALL;
}

#include "D3dxDispatch.inc"

} // extern "C"
