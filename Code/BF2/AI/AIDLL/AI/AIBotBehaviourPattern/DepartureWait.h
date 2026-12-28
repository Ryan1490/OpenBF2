// [CHOSEN, not recovered] docs/retail-fixes.md: Drivers wait for passengers.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOURPATTERN_DEPARTUREWAIT_H
#define AI_AIDLL_AI_AIBOTBEHAVIOURPATTERN_DEPARTUREWAIT_H

#include "../AIBot/AutoControllerLog.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadMember.h"
#include "../AIBotActionPlan/BAPAResetControls.h"
#include "../AIBotActionPlan/BAPCombinerSerial.h"
#include "../AIBotActionPlan/BAPCondition.h"
#include "../AIBotActionPlan/BAPFlowCWhile.h"
#include "../AIBotBehaviour/DepartureRules.h"
#include "../Brain/CrewBrain.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIUtils/AixSettings.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../Math/Vec3.h"

#include <cmath>
#include <map>
#include <ostream>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {
namespace departure {

inline Departure& departureOf(unsigned int botId)
{
    static std::map<unsigned int, Departure> departures;
    return departures[botId];
}

inline int freeSeats(Information* vehicle, int side)
{
    int free = vehicle->getUnit() && !vehicle->getUnit()->isOccupied() ? 1 : 0;
    int iterator;
    for (Information* seat = informationManager->getInformation(vehicle->getFirstSecondaryObject(iterator, side)); seat;
         seat = informationManager->getInformation(vehicle->getSecondaryObject(iterator, side)))
    {
        if (seat->getUnit() && !seat->getUnit()->isOccupied())
            ++free;
    }
    return free;
}

// Whether a bot on foot is on its way into `vehicle`.
inline bool headsFor(Bot* passenger, unsigned int vehicle, int side)
{
    Information* const target = informationManager->getInformation(passenger->getChangeTarget());
    if (!target || target->isOfType(ITSoldier))
        return false;
    return (target->isPrimary() ? target->getHandle() : target->getPrimaryObject(side)) == vehicle;
}

// Metres to the closest passenger to come: a human of the side on foot, a bot that heads for the
// vehicle, or one of the driver's squad. Negative without one.
inline float nearestPassenger(Bot* driver, Information* vehicle, int side)
{
    const unsigned int handle = vehicle->getHandle();
    const Vec3& at = vehicle->getPosition();
    SquadMember* const member = driver->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    float nearestSq = kPassengerRange * kPassengerRange;
    bool found = false;
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::vector<IAIPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        IAIPlayer* const player = *it;
        if (!player || player == driver->getPlayer() || player->getSide() != side || !player->getIsAlive()
            || player->isManDown())
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        Information* const soldier = object ? informationManager->getInformation(object->getHandle(side)) : 0;
        if (!soldier || !soldier->isOfType(ITSoldier))
            continue;
        const Vec3& from = soldier->getPosition();
        const float dx = from.x - at.x, dy = from.y - at.y, dz = from.z - at.z;
        const float distanceSq = dx * dx + dy * dy + dz * dz;
        if (!(distanceSq <= nearestSq))
            continue;
        if (player->getIsAIPlayer())
        {
            Bot* const other = IBotManager::instance->getBotFromPlayerId(player->getId());
            if (!other)
                continue;
            SquadMember* const otherMember = other->getSquadMember();
            if (!headsFor(other, handle, side) && !(squad && otherMember && otherMember->getSquad() == squad))
                continue;
        }
        nearestSq = distanceSq;
        found = true;
    }
    return found ? std::sqrt(nearestSq) : -1.0f;
}

inline bool waitsForPassengers(Bot* bot)
{
    if (!aixsettings::advancedVehicles())
        return false;
    Information* const vehicle = informationManager->getInformation(bot->getCurrentEquipment());
    if (!vehicle || !vehicle->isPrimary() || vehicle->isOfType(ITSoldier) || !vehicle->getMobile())
        return false;
    Vec3 to;
    float near = 0.0f;
    if (brain::wheelsTo(bot, to, near))
        return false;                       // docs/bot-brain.md: his ride knows whom he waits for
    const int side = bot->getSide();
    Surroundings seen;
    seen.moving = bot->isAirBorn() || vehicle->getMobile()->getSpeedMagnitude() > 3.0f;
    seen.underFire = bot->getIncommingFireTotalStrengthAgainstSelf() > 0.0f;
    seen.freeSeats = freeSeats(vehicle, side);
    if (seen.freeSeats > 0)
        seen.nearest = nearestPassenger(bot, vehicle, side);
    Departure& departure = departureOf(bot->getBotId());
    const double now = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
    const bool waits = departure.waits(vehicle->getObjectId(), now, seen);
    if (!waits && departure.waited() > 0.0 && autoControllerLogDue(0xDE900000u | bot->getBotId(), 60.0))
        autoControllerAiLog("wait: bot %u leaves with %s after %.1f s, %d free seats, next passenger at %.0f m%s",
                            bot->getBotId(), vehicle->getName().c_str(), departure.waited(), seen.freeSeats,
                            seen.nearest, seen.underFire ? ", under fire" : "");
    return waits;
}

// BF2142's condition 58 "Wait For Passengers"; BF2 uses that number for "Triggerable Active".
class WaitForPassengers : public BAPCondition
{
public:
    virtual bool evaluate(Bot* bot) { return waitsForPassengers(bot); }
    virtual BAPConditionType getConditionType() const { return BAPCTGeneric1Arg; }   // only for streams
    virtual void streamSelf(std::ostream& os) const { os << "Wait For Passengers"; }
};

// `while (passengers come) reset controls`, the statement a driver's route starts with.
inline BAPStatement* newWait(int patternId)
{
    return checkPointer(new BAPFlowCWhile(checkPointer(new WaitForPassengers()),
                                          checkPointer(new BAPAResetControls(true, true, true, patternId)), patternId));
}

// `route`, after the wait while there is one.
inline BAPStatement* afterWait(Bot* bot, BAPStatement* route, int patternId)
{
    if (!waitsForPassengers(bot))
        return route;
    BAPCombinerSerial* const steps = checkPointer(new BAPCombinerSerial(patternId, -1));
    steps->addStatement(newWait(patternId));
    steps->addStatement(route);
    return steps;
}

} // namespace departure
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOURPATTERN_DEPARTUREWAIT_H
