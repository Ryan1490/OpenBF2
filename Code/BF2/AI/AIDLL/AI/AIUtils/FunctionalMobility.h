// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Optional bridge to the client engine's
// functional vehicle mobility export; the AIDLL remains usable when the export is absent.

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
#else
typedef float (*QueryFunction)(int objectId, float* timeout, float* control);
#endif

inline QueryFunction resolve()
{
#if defined(_WIN32)
    // The executable owns the optional export. Resolve it once; a missing export is a
    // supported case (for example, the dedicated server or an unmodified client).
    static const QueryFunction query = []() -> QueryFunction {
        HMODULE executable = ::GetModuleHandleA(0);
        if (!executable)
            return 0;
        FARPROC address = ::GetProcAddress(executable, "bf2FunctionalMobility");
#if defined(_M_IX86)
        if (!address)
            address = ::GetProcAddress(executable, "_bf2FunctionalMobility");
#endif
        return reinterpret_cast<QueryFunction>(address);
    }();
    return query;
#else
    // The Linux server exports this one symbol from its executable (CMakeLists.txt).
    static const QueryFunction query =
        reinterpret_cast<QueryFunction>(::dlsym(RTLD_DEFAULT, "bf2FunctionalMobility"));
    return query;
#endif
}

/// Queries the optional mobility policy for one engine object.
/// @param objectId IObject::getObjectId(), narrowed to the export's int parameter.
/// @param timeout Receives seconds remaining before abandonment; a negative value forbids it.
/// @return -1 when the export or profile is absent, otherwise a mobility factor (0 is immobilized).
inline float query(int objectId, float& timeout, float* control=nullptr)
{
    timeout = -1.0f;
    QueryFunction function = resolve();
    return function ? function(objectId, &timeout, control) : -1.0f;
}

} // namespace functional_mobility
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIUTILS_FUNCTIONALMOBILITY_H
