// [CHOSEN, not recovered] docs/engine-shaders.md. The compiler that comes with Windows, for the engine's own shaders. It makes the
// same effects as the two of the game, up to a hundred times faster: those take twenty seconds for a wall in the rain.
// The shaders of the game and of mods stay with the compilers that they were written for.

#ifndef RENDDX9_ENGINESHADERCOMPILER_H
#define RENDDX9_ENGINESHADERCOMPILER_H

#include "../../RendDX9Abi/D3dx9Sdk.h"

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#endif

namespace dice {
namespace hfe {
namespace dx9rend {
namespace engineshader {

// Every file of Code/Shaders begins with this, and a copy that a mod made of one.
inline bool isOne(const char* source, std::size_t size)
{
    static const char kFirst[] = "// OpenBF2 engine shaders";
    return size >= sizeof(kFirst) - 1 && std::memcmp(source, kFirst, sizeof(kFirst) - 1) == 0;
}

#if defined(_WIN32)
typedef HRESULT (WINAPI* D3DCompileFn)(const void* source, SIZE_T size, const char* name, const D3DXMACRO* macros, ID3DXInclude* include,
                                       const char* entry, const char* target, UINT flags, UINT effectFlags, ID3DXBuffer** code,
                                       ID3DXBuffer** errors);

// 0 without one: an old Windows, or OPENBF2_SHADER_COMPILER=0. Wine has one of its own under this name, and what that makes of effects was
// never compared: Microsoft's counts there too, when it has been put in its place.
inline D3DCompileFn compiler()
{
    static const D3DCompileFn found = []() -> D3DCompileFn {
        const char* const wanted = std::getenv("OPENBF2_SHADER_COMPILER");
        if (wanted && std::strcmp(wanted, "0") == 0)
            return 0;
        const HMODULE library = ::LoadLibraryExA("d3dcompiler_47.dll", 0, 0x800);        // LOAD_LIBRARY_SEARCH_SYSTEM32
        // Wine writes this behind the DOS header of what it has built itself.
        if (!library || std::memcmp(reinterpret_cast<const char*>(library) + 64, "Wine builtin DLL", 16) == 0)
            return 0;
        return reinterpret_cast<D3DCompileFn>(::GetProcAddress(library, "D3DCompile"));
    }();
    return found;
}
#endif

inline bool available()
{
#if defined(_WIN32)
    return compiler() != 0;
#else
    return false;
#endif
}

// The bytes of an effect, which every D3DX creates. 0 when it made none: the caller then asks the compiler of the game.
// On any thread. The shaders know it by OPENBF2_COMPILER: what would take the other one too long is behind that. `why`: what it says
// about one that it did not make, for the caller to release; it finds fault with every effect: they are out of fashion.
inline ID3DXBuffer* compile(const void* source, std::size_t size, const D3DXMACRO* macros, ID3DXInclude* include, unsigned long flags,
                            ID3DXBuffer** why = 0)
{
    if (why)
        *why = 0;
#if defined(_WIN32)
    if (!compiler())
        return 0;
    std::vector<D3DXMACRO> all;
    for (; macros && macros->Name; ++macros)
        all.push_back(*macros);
    const D3DXMACRO mine = { "OPENBF2_COMPILER", "47" }, none = { 0, 0 };
    all.push_back(mine);
    all.push_back(none);
    ID3DXBuffer* code = 0;
    ID3DXBuffer* errors = 0;
    const HRESULT made = compiler()(source, size, 0, &all[0], include, 0, "fx_2_0", flags, 0, &code, &errors);
    if (errors && FAILED(made) && why)
        *why = errors;
    else if (errors)
        errors->Release();
    if (FAILED(made) && code)
    {
        code->Release();
        code = 0;
    }
    return code;
#else
    (void)source; (void)size; (void)macros; (void)include; (void)flags;
    return 0;
#endif
}

// One of the engine's shaders does not compile. When the mod has brought openbf2_shaders.zip, nothing of it is used from now on and it is
// said so: compiled again, the effect is the engine's own. False when it has brought none. Effect.cpp; main thread only.
bool leaveOutThoseOfTheMod(const char* effect);
unsigned int timesLeftOut();            // what was read of the shaders before counts no more when this has changed

} // namespace engineshader
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_ENGINESHADERCOMPILER_H
