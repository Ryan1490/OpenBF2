// [TEMP] [CHOSEN, not recovered] Opt-in diagnostics for destructible projectiles (ArmorProjectile.h).
// BF2_TRACE_PROJECTILE_ARMOR=1 writes bf2-projectile-armor.log in the working folder: every damage
// call that reaches a projectile, its hit-point changes, its messages and its detonations, at most
// 8192 lines per process. Off without the variable: one cached getenv test per call site.
// [RETIRE-WHEN: projectile-destruction-validated] Remove the header and its call sites.
#pragma once

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../../../Core/Ids.h"
#include "../../../Core/System.h"   // WorldPref::getTickCount at the call sites

namespace dice {
namespace hfe {
namespace world {
namespace projectile_armor_trace {

inline bool on()
{
    static int armed = -1;
    if (armed < 0)
    {
        const char* value = std::getenv("BF2_TRACE_PROJECTILE_ARMOR");
        armed = value && value[0] && !(value[0] == '0' && value[1] == '\0') ? 1 : 0;
    }
    return armed != 0;
}

inline bool isProjectile(const IObject* object)
{
    return object && object->getTemplate()
        && object->getTemplate()->getClassID() == CID_GenericProjectileTemplate;
}

inline const char* name(const IObject* object)
{
    if (!object)
        return "-";
    const IObjectTemplate* const t = object->getTemplate();
    return t ? t->getName().c_str() : "?";
}

// The tick of the last armored projectile's detonation: for 60 ticks after it, every damage call
// and every hit-point change of any object is logged, to see what the blast does.
inline unsigned int& lastBlastTick() { static unsigned int tick = 0; return tick; }

inline bool inBlastWindow(unsigned int now)
{
    return lastBlastTick() != 0 && now - lastBlastTick() <= 60u;
}

inline void line(const char* format, ...)
{
    static std::FILE* file = 0;
    static bool opened = false;
    static unsigned int lines = 0;
    if (lines >= 8192)
        return;
    if (!opened)
    {
        opened = true;
        file = std::fopen("bf2-projectile-armor.log", "a");
    }
    if (!file)
        return;
    ++lines;
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}

} // namespace projectile_armor_trace
} // namespace world
} // namespace hfe
} // namespace dice
