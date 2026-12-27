// Renderer loading-screen progress shared by the two effect compilers.
#ifndef BF2_RENDDX9_SHADERLOADING_H
#define BF2_RENDDX9_SHADERLOADING_H

#include "../Core/LoadStat.h"
#include "../Core/EventManager.h"
#include <string>
#include <utility>
#include <vector>
#if !defined(_MSC_VER)
#include "../Platform/X87Compat.h"
#endif

namespace dice { namespace hfe { namespace dx9rend {

// [CHOSEN, not recovered] docs/engine-shaders.md: what the engine's own shaders must know about the mod's,
// with which they share a depth buffer and a fog. Read once from the mod's shader files.
struct ModShaderRules
{
    bool logDepth;              // is made for a logarithmic depth, which its shaders write
    bool thermal;               // a fog without red means a thermal sight
};
const ModShaderRules& modShaderRules();     // ShaderManager.cpp
const char* depthOfTheShaders();            // ShaderManager.cpp: the value of OPENBF2_DEPTH (openbf2_common.fxh)
bool standsForVersionOne(const std::string& name);      // ShaderManager.cpp; `name`: of a RaShader
std::vector<std::pair<std::string, std::string> > modLooks();   // ShaderManager.cpp: engineshader::looksOfTheMod
bool shortShaders();                        // the engine's do without the weather: the card has no room for it, or nothing compiles it in time

// PE 0x10022310; also inlined at 0x10035836..0x10035891.
inline float shaderLoadingPercent(LoadStat* stat)
{
    if (stat->m_unknown0B)
        return 100.0f;
    const unsigned int total = static_cast<unsigned int>(stat->m_unknown24);
    if (total && static_cast<unsigned int>(stat->m_loadCounter) >= total)
        stat->m_loadCounter = stat->m_unknown24;
#if defined(_MSC_VER)
    if (!total)
        return stat->m_unknown38 * 100.0f;
    return (static_cast<float>(static_cast<unsigned int>(stat->m_loadCounter)) /
            static_cast<float>(total) * (stat->m_unknown3C - stat->m_unknown38) +
            stat->m_unknown38) * 100.0f;
#else
    // [CHOSEN, not recovered] Retain the PE's x87 intermediates on native processors.
    using namespace bf2x87;
    if (!total)
        return static_cast<float>(mul(wide(stat->m_unknown38), wide(100.0f)));
    return static_cast<float>(mul(add(mul(
        div(wide(static_cast<unsigned int>(stat->m_loadCounter)), wide(total)),
        sub(wide(stat->m_unknown3C), wide(stat->m_unknown38))),
        wide(stat->m_unknown38)), wide(100.0f)));
#endif
}

// PE 0x1002308D..0x100230B2 and 0x1003582C..0x100358A6.
inline void shaderLoadingEvent()
{
    if (loadStat->m_loadCallback)
    {
        float percent = shaderLoadingPercent(loadStat);
        eventManager->postEvent(static_cast<EventCategory>(10), 4, &percent, 0.0f);
    }
}

} } }
#endif
