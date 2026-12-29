// [CHOSEN, not recovered] docs/engine-shaders.md. The compiler that comes with Windows, for the engine's own shaders. It makes the
// same effects as the two of the game, up to a hundred times faster: those take twenty seconds for a wall in the rain.
// The shaders of the game and of mods stay with the compilers that they were written for.

#ifndef RENDDX9_ENGINESHADERCOMPILER_H
#define RENDDX9_ENGINESHADERCOMPILER_H

#include "../../RendDX9Abi/D3dx9Sdk.h"
#if defined(BF2_GFX_DX11)
#include "../Platform/Gfx11/Switch.h"
#endif

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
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

// A shader without its comments, spaces and ends of lines.
inline std::string bare(const std::string& source)
{
    std::string code;
    for (std::size_t i = 0; i < source.size(); ++i)
    {
        const bool line = source.compare(i, 2, "//") == 0;
        if (!line && source.compare(i, 2, "/*") != 0)
        {
            if (static_cast<unsigned char>(source[i]) > ' ')
                code += source[i];
            continue;
        }
        const std::size_t end = source.find(line ? "\n" : "*/", i + 2);
        if (end == std::string::npos)
            break;
        i = end + (line ? 0 : 1);
    }
    return code;
}

// Whether the game compiles this shader of a mod for version 1 of the pixel shaders: it says PSMODEL, for which the engine tries the oldest
// version first. Newer ones name their own.
inline bool ofVersionOne(const std::string& source)
{
    return bare(source).find("PSMODEL") != std::string::npos;
}

// What some mods have changed in their copies of the shaders of the game, for the engine's to do the same: macros and their values.
// `textOf` reads one of the mod's. Nothing for a mod that has changed none of this.
typedef std::vector<std::pair<std::string, std::string> > Looks;
template <typename Text>
Looks looksOfTheMod(const Text& textOf)
{
    Looks looks;
    const std::string grass = bare(textOf("undergrowth.fx"));
    if (grass.find("CullMode=NONE;") != std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_GRASS_BOTH_SIDES", "1"));
    if (grass.find("#defineFH2_ALPHAREF127") != std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_GRASS_ALPHA", "127"));
    if (grass.find("terrainColor.a=base.a*2.0;") != std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_THICK_GRASS", "1"));
    // By how much its lamps light the grass: less than the game's, or not at all.
    static const char kLamps[] = "LightAndScale.rgb*";
    const std::size_t lamps = grass.find(kLamps);
    if (lamps != std::string::npos && std::atof(grass.c_str() + lamps + sizeof(kLamps) - 1) == 0.125)
        looks.push_back(std::make_pair("OPENBF2_GRASS_LAMPS", "0.125"));
    else if (grass.find("uniformintlightCount") != std::string::npos && grass.find("i<lightCount") == std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_GRASS_LAMPS", "0.0"));
    // The game bends a tree by the square of its height. Forgotten Hope 2 has tall ones, and an end to that.
    const std::string leaves = bare(textOf("rashaderleaf.fx"));
    if (leaves.find("min(inPos.y,10.0)") != std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_CALM_TREES", "1"));
    // Dust has faint lamps on them, that reach far.
    if (leaves.find("LdotN=0.125;") != std::string::npos && leaves.find("Lights[0].attenuation*0.1)") != std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_FAINT_LAMPS", "1"));
    // The water of Forgotten Hope 2 mirrors more and hides more the flatter one looks along it.
    if (bare(textOf("rashaderwaterbase.fx")).find("pow(fresnel,FRESNEL_POWER)") != std::string::npos)
        looks.push_back(std::make_pair("OPENBF2_WATER_EDGES", "1"));
    return looks;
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
    HRESULT made = E_FAIL;
#if defined(BF2_GFX_DX11)
    // The Direct3D 11/12 layer makes its effects with that same compiler, and in a form of its own: it takes no byte code of Direct3D 9.
    if (bf2gfx11::active())
    {
        ID3DXEffectCompiler* effect = 0;
        made = D3DXCreateEffectCompiler(static_cast<const char*>(source), static_cast<UINT>(size), &all[0], include, flags, &effect, &errors);
        if (SUCCEEDED(made) && effect)
        {
            if (errors)
                errors->Release();
            errors = 0;
            made = effect->CompileEffect(flags, &code, &errors);
        }
        if (effect)
            effect->Release();
    }
    else
#endif
    made = compiler()(source, size, 0, &all[0], include, 0, "fx_2_0", flags, 0, &code, &errors);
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

// Whether that effect of the engine's own is there, "shaders/openbf2_hud". A mod with a manifest of its own goes without all of them, and so does a
// level of the night (BF2Engine.cpp); what needs one is left out then. Ask before shaderManagerGetEffect: the loader shows a box for a file that is
// not there, and the game stands still behind it. Asked with every picture, it looks again every two seconds.
bool isThere(const char* effect);

} // namespace engineshader
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_ENGINESHADERCOMPILER_H
