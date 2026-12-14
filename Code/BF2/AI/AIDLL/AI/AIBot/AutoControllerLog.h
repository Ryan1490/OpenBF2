#pragma once
// [CHOSEN, not recovered] AIX build diagnostics: autoController lines in AutoController.log (the
// game image writes the file, IAIGameEffector::autoControllerLog), at most one per key every
// `period` seconds of game time.

#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>

#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"

namespace dice {
namespace hfe {
namespace ai {

inline bool autoControllerLogDue(unsigned int key, double period)
{
    static std::map<unsigned int, double> last;
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    if (!timer)
        return false;
    const double now = timer->getGameTime();
    std::map<unsigned int, double>::iterator it = last.find(key);
    if (it != last.end() && now >= it->second && now - it->second < period)
        return false;
    last[key] = now;
    return true;
}

inline void autoControllerAiLog(const char* format, ...)
{
    IAIGameEffector* const effector =
        static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    if (!effector)
        return;
    char line[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    effector->autoControllerLog(line);
}

} // namespace ai
} // namespace hfe
} // namespace dice
