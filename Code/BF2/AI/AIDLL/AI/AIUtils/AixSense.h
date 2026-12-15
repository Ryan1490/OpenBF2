#pragma once
// [CHOSEN, not recovered] AIX: queries for the jet attack changes (anti-air near a plane, enemies near a target).
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../AIKnowledge/AIInformationGrid.h"   // [CHOSEN] AIX
#include "../AIKnowledge/BFInformationEnvironment.h"   // [CHOSEN] AIX
#include "../AIKnowledge/IPIArmament.h"   // [CHOSEN] AIX
#include "../AIKnowledge/IPIPhysical.h"   // [CHOSEN] AIX
#include "../AIKnowledge/IPIUnit.h"   // [CHOSEN] AIX
#include "../AIKnowledge/WeaponInfo.h"   // [CHOSEN] AIX
#include "../AIUtils/WeaponInfoManager.h"   // [CHOSEN] AIX
#include <map>
#include <vector>
namespace dice { namespace hfe { namespace ai {
// [CHOSEN, not recovered] AIX shared helpers: enemy anti-air near a point, enemies near a target.
namespace aixsense {
class EnemyArmedPred : public IAIInformationGridPredicate
{
public:
    explicit EnemyArmedPred(int side, bool antiAirOnly) : m_side(side), m_antiAir(antiAirOnly) {}
    bool includeInformation(Information* information) const override
    {
        if (!information || information->getSide() == m_side || information->getSide() == 0)
            return false;
        IPIPhysical* const physical = information->getPhysical();
        if (!physical || physical->getHealth() <= 0.0f)
            return false;
        if (!m_antiAir)
            return information->isOfType(ITSoldier) || information->hasMobile();
        if (information->isOfType(ITAir) && !information->isOfType(ITHelicopter))
            return false;   // an enemy plane moves: turning away from it means nothing
        // The unit's own strength against planes (CombatStrengthType 5), as the engine sums it from its
        // weapons. Reading an enemy's weapon records directly crashed: they can be stale.
        IPIUnit* const unit = information->getUnit();
        return unit && unit->getBattleStrengths() && unit->getBattleStrengths()[5] >= 6.0f;
    }
private:
    int m_side;
    bool m_antiAir;
};
inline const IAIInformationEnvironment* environment()
{
    return static_cast<const IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment);
}
} // namespace aixsense
}}}
