// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Optional bridge to the exports of the engine about
// the functional damage of vehicles; the AIDLL remains usable when they are absent.

#ifndef AI_AIDLL_AI_AIUTILS_FUNCTIONALMOBILITY_H
#define AI_AIDLL_AI_AIUTILS_FUNCTIONALMOBILITY_H

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near                               // names in what is included after this
#undef far
#else
#include <dlfcn.h>
#endif

namespace dice {
namespace hfe {
namespace ai {
namespace functional_mobility {

#if defined(_WIN32)
typedef float(__cdecl* QueryFunction)(int objectId, float* timeout, float* control);
typedef float(__cdecl* ConditionFunction)(int objectId);
#else
typedef float (*QueryFunction)(int objectId, float* timeout, float* control);
typedef float (*ConditionFunction)(int objectId);
#endif

// The executable owns the optional exports. A missing one is a supported case (an unmodified
// client or server). The Linux programs export them by name (CMakeLists.txt).
template <class Function>
inline Function find(const char* name, const char* decorated)
{
#if defined(_WIN32)
    HMODULE executable = ::GetModuleHandleA(0);
    if (!executable)
        return 0;
    FARPROC address = ::GetProcAddress(executable, name);
#if defined(_M_IX86)
    if (!address)
        address = ::GetProcAddress(executable, decorated);
#else
    (void)decorated;
#endif
    return reinterpret_cast<Function>(address);
#else
    (void)decorated;
    return reinterpret_cast<Function>(::dlsym(RTLD_DEFAULT, name));
#endif
}

/// Queries the optional mobility policy for one engine object.
/// @param objectId IObject::getObjectId(), narrowed to the export's int parameter.
/// @param timeout Receives seconds remaining before abandonment; a negative value forbids it.
/// @return -1 when the export or profile is absent, otherwise a mobility factor (0 is immobilized).
inline float query(int objectId, float& timeout, float* control=nullptr)
{
    timeout = -1.0f;
    static const QueryFunction function = find<QueryFunction>("bf2FunctionalMobility", "_bf2FunctionalMobility");
    return function ? function(objectId, &timeout, control) : -1.0f;
}

/// What a wrench would find on one engine object beside its health.
/// @return 1 when the export or profile is absent or nothing is broken or worn, otherwise a share above 0.
inline float condition(int objectId)
{
    static const ConditionFunction function = find<ConditionFunction>("bf2FunctionalCondition", "_bf2FunctionalCondition");
    return function ? function(objectId) : 1.0f;
}

} // namespace functional_mobility
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIUTILS_FUNCTIONALMOBILITY_H
