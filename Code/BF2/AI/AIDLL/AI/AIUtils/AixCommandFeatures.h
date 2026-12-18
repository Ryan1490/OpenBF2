#pragma once
// [CHOSEN, not recovered] AIX build: the Advanced commander's switches - aiSettings.setCommanderSystem
// and aiSettings.commanderFeature (AixCommandMath.h, Feature). Shared by AixCommand.h and AixSquadOrders.h.
#include "AixCommandMath.h"

namespace dice { namespace hfe { namespace ai { namespace aixcmd {

// aiSettings.setCommanderSystem Legacy|Advanced. Legacy (false) by default: a mod without the line
// keeps the retail commander.
inline bool& commanderAdvanced()
{
    static bool advanced = false;
    return advanced;
}

// aiSettings.commanderFeature <Name> 0|1: each function of the Advanced commander, on by default.
inline bool* featureSwitches()
{
    static bool switches[FeatureCount];
    static bool initialised = false;
    if (!initialised)
    {
        for (int feature = 0; feature < FeatureCount; ++feature)
            switches[feature] = true;
        initialised = true;
    }
    return switches;
}

inline bool featureOn(Feature feature)
{
    return commanderAdvanced() && featureSwitches()[feature];
}

} } } }
