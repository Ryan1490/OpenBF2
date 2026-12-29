// Landing-craft seat selection and disembark urgency, recovered from libaidll.so.

// static init: ELF 0x204EA0 (__tcf_0 0x204F00, _GLOBAL__I 0x204F30): <iostream>'s Init object only.
#include <iostream>

#include "BBChange.h"
#include "BBChangeLandingCraft.h"

#include "../AIUtils/CustomCurve.h"
#include "VehicleUrgencyCalculator.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotMemory.h"
#include "../AIBot/CommunicationAgent.h"
#include "../AIBot/SquadMember.h"
#include "../AIBotBehaviourPattern/BBPChange.h"
#include "../AIBotBehaviourPattern/BBPChangeLandingCraft.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIStrategicMap/BFStrategicEnvironment.h"
#include "../Main/IBotManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/AISettingsInterfaces.h"
#include "../../../../Math/Vec3.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

#include "BoatUse.h"
#include "../AIBot/AutoControllerLog.h"   // [CHOSEN] boat diagnostics

#include <string>
#include <list>
#include "../AIUtils/AixHeli.h"   // [CHOSEN, not recovered] AIX helicopters
#include "../Brain/AirBrain.h"
#include "../Brain/CrewBrain.h"   // [CHOSEN, not recovered] docs/bot-brain.md

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x2039C0 (C2) / 0x203A80 (C1); vtable GOT -0xDE0. The BBAvoid shape: the base gets getMaxNBots
// (IAISettings slot 0); a second getMaxNBots sizes the +0x08 target array (plain operator new[]),
// and every bot starts with urgency 0.0f (rodata 0x49CB34) and target 0xFFFFFFFF.
BBChangeLandingCraft::BBChangeLandingCraft(unsigned char index, unsigned char queue, PlanGenerator* pattern,
                                           UrgeCurve* curve, float* modifiers)
    : BotBehaviour(modifiers, curve, static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getMaxNBots())
{
    m_index = index;
    m_queue = queue;
    m_pattern = pattern;
    const int count = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getMaxNBots();
    m_targets = new unsigned int[count];
    for (int i = 0; i < count; ++i)
    {
        m_urgency[i] = 0.0f;
        m_targets[i] = 0xFFFFFFFFu;
    }
}

// ELF 0x203B40 (D2) / 0x203B90 (D1) / 0x203BE0 (D0): delete[] +0x08 when set, then ~BotBehaviour.
BBChangeLandingCraft::~BBChangeLandingCraft()
{
    if (m_targets)
        delete[] m_targets;
}

// ELF 0x203DD0
float BBChangeLandingCraft::calculateUrgency(Bot* bot, bool evaluate, float)
{
    // [CHOSEN, not recovered] docs/bot-brain.md, "Over the water": his squad says where he sits in a boat, and when he gets off.
    Information* const seat = informationManager->getInformation(bot->getCurrentEquipment());
    unsigned int told = 0xFFFFFFFFu;
    const brain::SeatWord word = seat && !seat->isOfType(ITAir) && !seat->isOfType(ITSoldier) ? brain::seatFor(bot, told) : brain::SeatOriginal;
    if (word == brain::SeatKeep)
    {
        const unsigned int botId = bot->getBotId();
        m_targetChanged[botId] = m_pattern->isInitiated(bot);
        m_pattern->unInit(bot);
        m_targets[botId] = 0xFFFFFFFFu;
        m_urgency[botId] = 0.0f;
        return 0.0f;
    }
    if (word == brain::SeatLeave || word == brain::SeatTake)
    {
        const unsigned int botId = bot->getBotId();
        const unsigned int handle = word == brain::SeatTake ? told : bot->getPlayer()->getSoldier()->getInformation(bot->getSide());
        m_targetChanged[botId] = m_targets[botId] != handle;
        m_targets[botId] = handle;
        static_cast<BBPChangeLandingCraft*>(m_pattern)->init(handle, word == brain::SeatTake, bot);
        m_urgency[botId] = 40.0f;
        return m_urgency[botId];
    }
    if (!evaluate)
    {
        m_urgency[bot->getBotId()] = 0.0f;
        const bool initiated = m_pattern->isInitiated(bot);
        m_targetChanged[bot->getBotId()] = initiated;
        m_pattern->unInit(bot);
        const float urgency = checkLandingCraftBookings(bot);
        m_urgency[bot->getBotId()] = urgency;
        return m_urgency[bot->getBotId()];
    }
    std::list<unsigned int> unusedObjects;
    float fireShare;
    float moveShare;
    if (bot->getMoveInclination() > 0.0f)
    {
        if (bot->getFireInclination() > 0.0f)
        {
            const float fire = bot->getFireInclination();
            const float sum = bot->getMoveInclination() + fire;
            fireShare = bot->getFireInclination() / sum;
            moveShare = bot->getMoveInclination() / sum;
        }
        else { fireShare = 0.0f; moveShare = 1.0f; }
    }
    else if (bot->getFireInclination() > 0.0f)
    { fireShare = 1.0f; moveShare = 0.0f; }
    else { fireShare = 0.5f; moveShare = 0.5f; }

    const int side = bot->getSide();
    unsigned int bestHandle = bot->getCurrentEquipment();
    Information* current = informationManager->getInformation(bestHandle);
    float orderFactor = 1.0f;
    if (bot->isOrderedBehaviour(m_index) && bot->isTakingOrders()
        && bot->getOrderList(m_index)->empty())
        orderFactor = bot->getMemory()->m_float8;
    IAIStrategicEnvironment* strategic = static_cast<IAIStrategicEnvironment*>(AISingletonServer::m_iaiStrategicEnvironment);
    const float* types = strategic->getEnemyTypes(bot);
    const float* strengths = strategic->getEnemyStrengths(bot);
    Information* primary = informationManager->getInformation(current->getPrimaryObject(side));
    IPIMobile* primaryMobile = primary ? primary->getMobile() : 0;
    float primaryFactor = 1.0f;
    float currentFactor = 1.0f;
    const float secondaryFactor = 0.25f;
    if (current->isPrimary())
        primary = current;
    else if (!primary->getUnit()->isOccupied() && !current->isOfType(ITNaval))
    {
        primaryFactor = current->isOfType(ITAir) ? 1.5f : 1.0f;
        currentFactor = 0.25f;
    }
    const bool currentIsPrimary = current == primary;
    int iterator = primary->getFirstSecondaryObjectIterator();
    unsigned int handle = current->getPrimaryObject(side);
    IPIUnit* primaryUnit = primary->getUnit();
    bool invalidPosition = false;
    float best = 0.0f;
    float currentUrgency = 0.0f;
    Information* candidate = primary;
    if (candidate)
    {
        do
        {
            const bool isCurrent = current == candidate;
            float urgency = calculateVehicleUrgency(bot, candidate, strengths, types, !isCurrent,
                                                    current, fireShare, moveShare, side);
            urgency *= isCurrent ? currentFactor : (candidate->isPrimary() ? primaryFactor : secondaryFactor);
            urgency *= orderFactor;
            if (candidate == primary && !primaryUnit->isOccupied() && primaryMobile)
            {
                const IPIMobile::ValidPos valid = primaryMobile->getLastValidPosition();
                if (valid.island == 0xFFFFFFFFu)
                { urgency = 0.0f; invalidPosition = true; }
                else urgency += 100.0f;
            }
            if (isCurrent)
                currentUrgency = urgency;
            if (urgency > best)
            { best = urgency; bestHandle = handle; }
            handle = primary->getSecondaryObject(iterator, side);
            candidate = informationManager->getInformation(handle);
        } while (candidate && !invalidPosition);
    }

    bool disembark = false;
    const bool air = primary->isOfType(ITAir);
    const Vec3& position = current->getPosition();
    bool canDisembark = false;
    if (air)
    {
        SquadMember* member = bot->getSquadMember();
        if (member && currentIsPrimary)
        {
            const bool alone = isOnlyPrimaryInVehicle(current, side);
            const int told = brain::dropsHere(bot, primary, alone);     // [CHOSEN, not recovered] docs/bot-brain.md, "Whoever flies"
            const bool close = told < 0 ? member->isCloseToNonOwnedTarget(10000.0f, 22500.0f) : told > 0;
            if (alone)
                canDisembark = told < 0 ? member->isCloseToNonOwnedTarget(625.0f, 10000.0f) : told > 0;
            else if (close && !aixheli::pilotedHelicopter(bot))   // [CHOSEN, not recovered] AIX: our drop (AixHeli.h)
            {
                CommunicationAgent* communication = bot->getCommunicationAgent();
                if (!communication->getSentMessage(static_cast<AIRadioMessageType>(0)))
                    communication->enqueueRadioMessage(static_cast<AIRadioMessageType>(0),
                        static_cast<AIRadioChannelType>(7), 10, 0.0f, -1);
            }
        }
    }
    else if (IPIPhysical* physical = primary->getPhysical())
    {
        Vec3 contact = {0.0f, 0.0f, 0.0f};
        canDisembark = !physical->isInWater() || physical->isTouchingTerrain(contact);
    }
    // [CHOSEN, not recovered] docs/retail-fixes.md: Bots use boats to cross water. One that just boarded
    // is not sent off again because the boat still touches the shore, and none is put on an islet.
    water::BoatMemory& boatMemory = water::boatMemory(bot->getBotId());
    const double boatNow = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
    const bool boat = aixsettings::advancedVehicles() && !air && water::isBoat(primary);
    const Vec3& boatAt = primary->getPosition();
    const double aboardFor = boat ? boatMemory.sit(primary->getObjectId(), boatNow, boatAt.x, boatAt.z) : 0.0;
    if (boat && canDisembark && !boatMemory.justLeft(primary->getObjectId(), boatNow, true)   // it is already getting out
        && !bot->isBotStuck())
    {
        // The hull may lie on deep water's polygon: ask for the ground the bot would step on.
        const IPIMobile* const hull = primary->getMobile();
        const Vec3 ashore = hull && hull->getLastValidInfantryPos().polygon != 0xFFFFFFFFu
                                ? hull->getLastValidInfantryPos().position : position;
        const float ax = ashore.x - position.x, az = ashore.z - position.z;
        if (water::staysForCrossing(water::crossingAhead(bot, ax * ax + az * az < 16.0f ? ashore : position),
                                    aboardFor, boatMemory.idle(boatNow)))
            canDisembark = false;
    }
    if (canDisembark)
    {
        IPIMobile* mobile = primary->getMobile();
        canDisembark = air || mobile->getSpeedMagnitude() < 2.0f;
        const int playerSide = bot->getSide();
        bot->getPlayer()->getSoldier()->getInformation(playerSide);
        if (canDisembark)
        {
            if (air)
                disembark = true;
            else
            {
                const Vec3& valid = mobile->getLastValidInfantryPos().position;
                const float dx = valid.x - position.x;
                const float dy = valid.y - position.y;
                const float dz = valid.z - position.z;
                disembark = 16.0f > dx * dx + dy * dy + dz * dz;
            }
        }
    }
    if (!air && !primary->isOfType(ITSoldier))
    {
        Vec3 normal = {0.0f, 0.0f, 0.0f};
        IAITerrain* terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
        terrain->getWaterLevel(position.x, position.z);
        terrain->getHeight(position.x, position.z);
        terrain->getNormal(position.x, position.z, normal);
    }
    const std::list<AIRadioMessageInfo>& messages = bot->getCommunicationAgent()->getReceivedMessages(static_cast<AIRadioMessageType>(0));
    if (air && !messages.empty())
        disembark = true;
    // [CHOSEN, not recovered] docs/bot-brain.md: not onto a roof or into a yard without a way out, unless a human says so.
    if (disembark && air && (messages.empty() || !liveHumanSender(messages)) && brain::keepsAboard(bot, primary))
        disembark = false;
    // [CHOSEN, not recovered] docs/bot-brain.md: where aiTemplatePlugIn.bailOutHealth stands, it decides alone.
    const bool written = brain::bailsOutBelow(bot->getBotId(), current, side) >= 0.0f;
    const bool wrecked = written && brain::bailsOut(bot);
    if (wrecked)
        disembark = true;
    if (current->getPhysical() && (!written || wrecked))
    {
        const float health = current->getPhysical()->getHealth();
        if (wrecked || IBotManager::instance->getVehicleBailValue() + 0.1f >= health)
        {
            disembark = true;
            bot->getCommunicationAgent()->sendImmediately(static_cast<AIRadioMessageType>(0),
                static_cast<AIRadioChannelType>(7), 10, 0);
        }
    }
    if (disembark || invalidPosition)
    {
        if (boat)                                   // [CHOSEN, not recovered]
        {
            if (m_targets[bot->getBotId()] != 0xFFFFFFFFu || !m_pattern->isInitiated(bot))
            {
                const water::Crossing ahead = water::crossingAhead(bot, position);
                autoControllerAiLog("boat: bot %u leaves %s at %.0f/%.0f after %.0f s, %.0f m of water in %.0f m ahead%s%s%s",
                                    bot->getBotId(), primary->getName().c_str(), boatAt.x, boatAt.z, aboardFor,
                                    ahead.deep, ahead.whole, invalidPosition ? ", off the navigation mesh" : "",
                                    bot->isBotStuck() ? ", stuck" : "",
                                    !canDisembark && !invalidPosition ? ", about to explode" : "");
            }
            boatMemory.leave(primary->getObjectId(), boatNow, boatAt.x, boatAt.z);
        }
        const int playerSide = bot->getSide();
        bestHandle = bot->getPlayer()->getSoldier()->getInformation(playerSide);
        const unsigned int botId = bot->getBotId();
        m_targetChanged[botId] = m_targets[bot->getBotId()] != 0xFFFFFFFFu;
        m_targets[bot->getBotId()] = 0xFFFFFFFFu;
        brain::hasLeft(bot, primary->getHandle());                              // [CHOSEN, not recovered] not straight back in, in mid-air or on a beach
        if (air)
        {
            static_cast<BBPChange*>(m_pattern)->init(bestHandle, false, false, bot);
        }
        else
            static_cast<BBPChangeLandingCraft*>(m_pattern)->init(bestHandle, false, bot);
        primary->getAIObject()->getPhysical(); // ELF 0x2044FC: result discarded.
        static_cast<BotMain*>(bot)->resetAllControls(true, true, true);
        m_urgency[bot->getBotId()] = wrecked ? 4000.0f : 4.0f;
    }
    else if (bestHandle == bot->getCurrentEquipment())
    {
        const bool initiated = m_pattern->isInitiated(bot);
        m_targetChanged[bot->getBotId()] = initiated;
        m_pattern->unInit(bot);
        m_targets[bot->getBotId()] = 0xFFFFFFFFu;
        m_urgency[bot->getBotId()] = 0.0f;
    }
    else
    {
        const unsigned int botId = bot->getBotId();
        m_targetChanged[botId] = m_targets[bot->getBotId()] != bestHandle;
        m_targets[bot->getBotId()] = bestHandle;
        if (air)
            static_cast<BBPChange*>(m_pattern)->init(bestHandle, true, false, bot);
        else
            static_cast<BBPChangeLandingCraft*>(m_pattern)->init(bestHandle, true, bot);
        const unsigned int urgencyId = bot->getBotId();
        const float ratio = currentUrgency > 0.0f ? (best * 0.5f) / currentUrgency : best * 0.5f;
        m_urgency[urgencyId] = DecleiningSlopeCurve::calculate(ratio) * 4.0f;
        const double now = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
        const double sincePossessed = now - current->getUnit()->getLastPlayerPossesionTime();
        if (15.0f > sincePossessed)
            m_urgency[bot->getBotId()] *= 6.0f;
    }
    const float urgency = checkLandingCraftBookings(bot);
    m_urgency[bot->getBotId()] = urgency;
    return m_urgency[bot->getBotId()];
}

// ELF 0x203C30
float BBChangeLandingCraft::checkLandingCraftBookings(Bot* bot)
{
    const unsigned int id = bot->getBotId();
    float urgency = m_urgency[id];
    Information* target = informationManager->getInformation(m_targets[id]);
    if (target && target->isBooked() && !target->isBookedBy(bot->getPlayerId()))
        if (m_urgency[id] > 0.0f)
            urgency = 0.0f;
    return urgency;
}

// ELF 0x203D00
bool BBChangeLandingCraft::isOnlyPrimaryInVehicle(Information* primary, int side)
{
    int iterator;
    Information* seat = informationManager->getInformation(primary->getFirstSecondaryObject(iterator, side));
    while (seat)
    {
        if (seat->getUnit() && seat->getUnit()->isOccupied())
            return false;
        seat = informationManager->getInformation(primary->getSecondaryObject(iterator, side));
    }
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
