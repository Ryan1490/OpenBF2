#ifndef GAME_OBJECTS_FUNCTIONALLOG_H
#define GAME_OBJECTS_FUNCTIONALLOG_H
// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. The optional log of functional damage, for the
// models that set ObjectTemplate.armor.functionalDamageLog. Simulation thread only.
#include "FunctionalDamage.h"
#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../../IGameLogic.h"
#include "../../../Core/GameLogs.h"
#include "../../../Core/System.h"
#include "../../../IO/Network/INetworkable.h"
#include <cstdio>
namespace dice { namespace hfe { namespace world { namespace functional {
// Values refused while the settings load, before anything is known about the role of this process.
inline std::vector<std::string>& refusals() { static std::vector<std::string> list;return list; }
// One line: seconds, vehicle, network id, text. A local game writes the server file.
inline void note(IObject* owner,const Profile& p,const std::string& text) {
    if (!p.log || !owner || !owner->getTemplate()) return;
    static std::FILE* const file=writesGameLogs()?std::fopen(gameLogic && gameLogic->isServer()?
        "FunctionalDamage-server.log":"FunctionalDamage-client.log","w"):0;
    if (!logHasRoom(file)) return;
    for (const auto& line:refusals()) std::fprintf(file,"refused: %s\n",line.c_str());
    refusals().clear();
    const io::INetworkable* const net=owner->getNetworkable();
    std::fprintf(file,"%9.2f %s#%u %s",WorldPref::getTickCount()/30.,owner->getTemplate()->getName().c_str(),
        net?unsigned(net->m_networkableId):0u,text.c_str());
    endLogLine(file);
}
inline std::string percent(float share) { return std::to_string(int(share*100+.5f))+"%"; }
inline void noteChanges(IObject* owner,const Profile& p,const Runtime& r,const int* before,unsigned brokenBefore) {
    if (!p.log) return;
    static const char* const stages[]={"fine","damaged","critical","off"};
    for (int k=0;k<Count;++k) if (before[k]!=r.stages[k])
        note(owner,p,std::string(systemName(k))+" "+stages[before[k]]+" -> "+stages[r.stages[k]]+
            ", output "+percent(r.factor[k])+", health "+percent(r.hp[k]));
    const unsigned now=r.broken();
    for (std::size_t i=0;i<p.parts.size();++i) if (((now^brokenBefore)>>i)&1)
        note(owner,p,"part "+p.parts[i].name+(((now>>i)&1)?" broken":" working again"));
}
inline void noteStart(IObject* owner,const Profile& p,const Runtime& r,int before) {
    const int now=r.starter();
    if (!p.log || now==before) return;
    char text[64];
    std::snprintf(text,sizeof text,"starter turns, %.1f s to go",p.restartDelay-r.restartTime);
    if (now || r.stages[Motor]==3)
        note(owner,p,now==2?text:now==1?"engine repaired, waits for a driver to start it":"start interrupted");
}
} } } }
#endif
