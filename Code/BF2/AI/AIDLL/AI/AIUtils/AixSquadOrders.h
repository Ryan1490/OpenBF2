#pragma once
// [CHOSEN, not recovered] AIX build: squad orders, step 2 of the commander plan (docs: bots/refonte.md).
// Board a vehicle, ride to a drop point, get out, wait, regroup; the squad's previous order comes back
// after. Advanced commander with the SquadOrders function on. Decisions: AixCommandMath.h (nextPhase);
// the bots' seat changes go through BBChange (changeFor); log: Commander.log.
// Given by `aiSettings.squadOrder <side> <squad> <order> [x z | seconds]` for now (the test aid); the
// commander's menu (step 6) and the AI commander's transport (step 3) will give them later.
#include <map>
#include <vector>

#include "AixCommandFeatures.h"
#include "AixCommandLog.h"
#include "AixCommandMath.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotSquad.h"
#include "../AIKnowledge/BFInformationEnvironment.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../../../AIInterface/BFKnowledge/InformationType.h"

namespace dice { namespace hfe { namespace ai { namespace aixsquad {

using namespace aixcmd;

const float kBoardRadius = 80.0f;   // a bot farther from the vehicle gets no seat

struct Order
{
    SquadOrderKind kind;
    SquadPhase phase;
    PhaseClock clock;
    unsigned int vehicle;            // the side's information about the vehicle (its primary seat)
    const IAIObject* vehicleObject;  // its AI object: compared only, never read (it may be gone)
    Vec3 drop;
    bool hasDrop;
    std::map<unsigned int, unsigned int> seats;   // bot id -> seat handle
    std::map<unsigned int, bool> told;            // bot id -> its seat order logged
    // The order to come back to.
    bool hadMission;
    int previousType;
    Vec3 previousPosition;
    bool previousCommander;
    double loggedAt;                 // riding: the last progress line
    Vec3 vehicleAt;                  // the vehicle's last known place

    Order() : kind(SquadOrderNone), phase(PhaseNone), vehicle(0), vehicleObject(0), hasDrop(false), hadMission(false), previousType(4),
              previousCommander(false), loggedAt(0.0)
    {
        vehicleAt.x = vehicleAt.y = vehicleAt.z = 0.0f;
        clock = startPhase(0.0);
        drop.x = drop.y = drop.z = 0.0f;
        previousPosition = drop;
    }
};

struct Pending
{
    int side;                        // 1..2
    int squad;                       // the engine's squad number, 1..9
    SquadOrderKind kind;
    float x;
    float z;
    double after;                    // game time before which the order waits
};

inline int keyOf(SquadCoordinator* squad) { return (squad->getSide() + 1) * 16 + squad->getSquadId() + 1; }

inline std::map<int, Order>& orders()
{
    static std::map<int, Order> all;
    return all;
}

inline std::vector<Pending>& pending()
{
    static std::vector<Pending> queue;
    return queue;
}

inline bool active(const Order& order) { return order.phase != PhaseNone && order.phase != PhaseDone; }

// Another squad's active order already took this vehicle.
inline bool reserved(unsigned int vehicle, int key)
{
    for (std::map<int, Order>::iterator it = orders().begin(); it != orders().end(); ++it)
        if (it->first != key && active(it->second) && it->second.vehicle == vehicle)
            return true;
    return false;
}

// Where the squad is: its living leader's position (getSquadPosition lags behind a fresh spawn).
inline bool squadWhere(SquadCoordinator* squad, Vec3& at)
{
    SquadMember* const leader = squad->getSquadLeader();
    if (leader && leader->isBot() && leader->getBot())
    {
        Information* const self = informationManager->getInformation(leader->getBot()->getCurrentEquipment());
        if (self)
        {
            at = self->getPosition();
            return true;
        }
    }
    squad->getSquadPosition(at);
    return false;
}

// Whether the squad's goal is the squad order's (acceptMission keeps it, requestMission takes it).
inline bool ownsGoal(SquadCoordinator* squad)
{
    if (!featureOn(FeatureSquadOrders))
        return false;
    std::map<int, Order>::iterator it = orders().find(keyOf(squad));
    return it != orders().end() && active(it->second);
}

inline bool botAlive(Bot* bot)
{
    return bot && bot->getPlayer() && bot->getPlayer()->getIsAlive() && !bot->getManDown();
}

// The vehicle the bot sits in (its primary seat's handle), or 0 on foot.
inline unsigned int vehicleOf(Bot* bot, int side)
{
    const unsigned int equipment = bot->getCurrentEquipment();
    if (equipment == bot->getPlayer()->getSoldier()->getInformation(side))
        return 0;
    Information* const seat = informationManager->getInformation(equipment);
    return seat ? seat->getPrimaryObject(side) : 0;
}

// Whether the bot sits in the order's vehicle: same information, or the same AI object behind another.
inline bool inOrderVehicle(Bot* bot, int side, const Order& order)
{
    const unsigned int vehicle = vehicleOf(bot, side);
    if (!vehicle)
        return false;
    if (vehicle == order.vehicle)
        return true;
    Information* const info = informationManager->getInformation(vehicle);
    return info && order.vehicleObject && info->getAIObject() == order.vehicleObject;
}

inline bool usable(unsigned int vehicle)
{
    Information* const info = informationManager->getInformation(vehicle);
    IPIPhysical* const physical = info ? info->getPhysical() : 0;
    return physical && healthFraction(physical->getHealth(), physical->getMaxHealth()) > 0.0f;
}

// The nearest ground vehicle within kBoardRadius of `at` that bots may use, not manned by the enemy, its
// driver's seat free and at least 30 % health; one with a seat for every bot wins over a closer one.
inline unsigned int chooseVehicle(int side, const Vec3& at, int bots, int key)
{
    std::vector<unsigned int> handles;
    static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)
        ->getAllInformation(handles, side, true, 0, 0);
    unsigned int best = 0;
    float bestScore = 1.0e9f;
    for (unsigned int i = 0; i < handles.size(); ++i)
    {
        Information* const info = informationManager->getInformation(handles[i]);
        if (!info || !info->isPrimary() || info->isOfType(ITSoldier) || !info->isOfType(ITGround)
            || info->isOfType(ITAir) || info->isOfType(ITNaval) || !info->getMobile() || !info->getUnit()
            || !info->getAIObject() || !info->getAIObject()->getIsAllowedByBots())
            continue;
        if (info->getSide() != side && info->getSide() != 0)
            continue;
        IPIPhysical* const physical = info->getPhysical();
        if (!physical || healthFraction(physical->getHealth(), physical->getMaxHealth()) < 0.3f
            || info->getUnit()->isOccupied() || reserved(handles[i], key))
            continue;
        const float distance = distanceXZ(info->getPosition(), at);
        if (distance > kBoardRadius)
            continue;
        int seats = 1;
        int iterator = 0;
        for (unsigned int seat = info->getFirstSecondaryObject(iterator, side); informationManager->getInformation(seat);
             seat = info->getSecondaryObject(iterator, side))
            ++seats;
        const float score = distance + (seats < bots ? 1000.0f : 0.0f);
        if (score < bestScore)
        {
            bestScore = score;
            best = handles[i];
        }
    }
    return best;
}

// Seats for the squad's living bots: the leader drives when it is a bot (it leads the squad to its
// goal), the others take the free seats in order. Bots without a seat stay on foot.
inline void assignSeats(SquadCoordinator* squad, Order& order, int side)
{
    order.seats.clear();
    Information* const vehicle = informationManager->getInformation(order.vehicle);
    if (!vehicle)
        return;
    std::vector<unsigned int> free;
    free.push_back(order.vehicle);
    int iterator = 0;
    for (unsigned int seat = vehicle->getFirstSecondaryObject(iterator, side); informationManager->getInformation(seat);
         seat = vehicle->getSecondaryObject(iterator, side))
    {
        Information* const info = informationManager->getInformation(seat);
        if (info->getUnit() && !info->getUnit()->isOccupied())
            free.push_back(seat);
    }
    std::vector<Bot*> bots;
    for (int i = 0; i < squad->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const member = squad->getSquadMember(i);
        if (member && member->isBot() && botAlive(member->getBot()))
        {
            // Only the bots near the vehicle board: a member that spawned elsewhere keeps its way.
            Information* const self = informationManager->getInformation(member->getBot()->getCurrentEquipment());
            if (!self || distanceXZ(self->getPosition(), vehicle->getPosition()) > kBoardRadius)
                continue;
            if (member->isSquadLeader())
                bots.insert(bots.begin(), member->getBot());
            else
                bots.push_back(member->getBot());
        }
    }
    for (unsigned int i = 0; i < bots.size() && i < free.size(); ++i)
        order.seats[bots[i]->getBotId()] = free[i];
}

inline SquadView viewOf(SquadCoordinator* squad, Order& order, int side)
{
    SquadView v = {0, 0, usable(order.vehicle), 0.0f, 0.0f, 0.0f, order.hasDrop};
    Information* const vehicle = informationManager->getInformation(order.vehicle);
    if (vehicle)
    {
        v.distanceToDrop = distanceXZ(vehicle->getPosition(), order.drop);
        if (vehicle->getMobile())
            v.vehicleSpeed = vehicle->getMobile()->getSpeedMagnitude();
    }
    Vec3 leader;
    squadWhere(squad, leader);
    for (int i = 0; i < squad->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const member = squad->getSquadMember(i);
        if (!member || !member->isBot() || !botAlive(member->getBot()))
            continue;
        Bot* const bot = member->getBot();
        if (order.vehicle && inOrderVehicle(bot, side, order))
            ++v.aboard;
        // Boarding waits only for the bots that have a seat.
        if (order.kind != SquadOrderTransport && order.kind != SquadOrderBoard)
            ++v.alive;
        else if (order.seats.count(bot->getBotId()))
            ++v.alive;
        Information* const self = informationManager->getInformation(bot->getCurrentEquipment());
        if (self)
        {
            const float spread = distanceXZ(self->getPosition(), leader);
            if (spread > v.spreadFromLeader)
                v.spreadFromLeader = spread;
        }
    }
    return v;
}

// The squad's mission goes to `position` (a move order, taken over any mission: ownsGoal).
inline void sendSquad(SquadCoordinator* squad, const Vec3& position)
{
    squad->requestMission(static_cast<BotSquad::OrderType>(2), position, 0, true);
}

inline void finish(SquadCoordinator* squad, Order& order, const char* why)
{
    squadLine(squad, "squad order %s ends (%s)", squadOrderName(order.kind), why);
    order.phase = PhaseDone;
    order.seats.clear();
    if (order.hadMission && order.previousType >= 0 && order.previousType <= 2)
    {
        squadLine(squad, "squad order: back to %s at %.0f %.0f", orderName(order.previousType), order.previousPosition.x,
                  order.previousPosition.z);
        squad->requestMission(static_cast<BotSquad::OrderType>(order.previousType), order.previousPosition, 0,
                              order.previousCommander);
    }
    else
        squad->unAssignSquad();
}

inline void start(SquadCoordinator* squad, int side, SquadOrderKind kind, float x, float z)
{
    Order& order = orders()[keyOf(squad)];
    if (kind == SquadOrderCancel)
    {
        if (active(order))
            finish(squad, order, "cancelled");
        return;
    }
    if (!active(order))
    {
        // The order to come back to: the squad's mission, when it has one.
        const SquadCoordinator::MissionRequest request = squad->getMissionRequest();
        order.hadMission = squad->getMissionStatus() != 0;
        order.previousType = request.m_type;
        order.previousPosition = request.m_position;
        order.previousCommander = request.m_commander;
    }
    order.kind = kind;
    order.hasDrop = kind == SquadOrderTransport;
    order.drop.x = x;
    order.drop.z = z;
    order.drop.y = 0.0f;
    order.vehicle = 0;
    order.vehicleObject = 0;
    order.seats.clear();
    order.told.clear();
    const double t = now();
    order.clock = startPhase(t);
    Vec3 at;
    squadWhere(squad, at);
    if (kind == SquadOrderTransport || kind == SquadOrderBoard)
    {
        int bots = 0;
        for (int i = 0; i < squad->getNumberOfSquadMembers(); ++i)
            if (squad->getSquadMember(i) && squad->getSquadMember(i)->isBot() && botAlive(squad->getSquadMember(i)->getBot()))
                ++bots;
        order.vehicle = chooseVehicle(side, at, bots, keyOf(squad));
        if (!order.vehicle)
        {
            order.phase = PhaseDone;
            squadLine(squad, "squad order %s refused: no usable ground vehicle within %.0f m of the leader", squadOrderName(kind), kBoardRadius);
            return;
        }
        Information* const vehicle = informationManager->getInformation(order.vehicle);
        order.vehicleObject = vehicle->getAIObject();
        order.vehicleAt = vehicle->getPosition();
        assignSeats(squad, order, side);
        if (order.seats.empty())
        {
            order.phase = PhaseDone;
            squadLine(squad, "squad order %s refused: no bot of the squad within %.0f m of %s", squadOrderName(kind),
                      kBoardRadius, vehicle->getAIObject()->getName().c_str());
            return;
        }
        order.phase = PhaseBoarding;
        squadLine(squad, "squad order %s: leader at %.0f %.0f boards %s at %.0f %.0f, %.0f m away, %u seats for its bots%s",
                  squadOrderName(kind), at.x, at.z, vehicle->getAIObject()->getName().c_str(), vehicle->getPosition().x,
                  vehicle->getPosition().z, distanceXZ(vehicle->getPosition(), at),
                  static_cast<unsigned int>(order.seats.size()), order.hasDrop ? ", then the drop point" : "");
        sendSquad(squad, vehicle->getPosition());
    }
    else if (kind == SquadOrderWait)
    {
        order.phase = PhaseWaiting;
        order.clock.until = t + (x > 0.0f ? x : 30.0f);
        squadLine(squad, "squad order wait %.0f s", order.clock.until - t);
        sendSquad(squad, at);
    }
    else if (kind == SquadOrderRegroup)
    {
        order.phase = PhaseRegrouping;
        squadLine(squad, "squad order regroup on the leader");
        sendSquad(squad, at);
    }
}

// From SquadManager::update: queued orders reach their squads, then every active order moves on.
inline void tick(std::vector<SquadCoordinator*>* squadsBySide)
{
    if (!featureOn(FeatureSquadOrders))
        return;
    const double t = now();
    std::vector<Pending>& queue = pending();
    for (std::size_t i = 0; i < queue.size();)
    {
        if (t < queue[i].after)
        {
            ++i;
            continue;
        }
        SquadCoordinator* found = 0;
        std::vector<SquadCoordinator*>& squads = squadsBySide[queue[i].side - 1];
        for (unsigned int s = 0; s < squads.size(); ++s)
            if (squads[s] && squads[s]->getSquadId() + 1 == queue[i].squad && squads[s]->getNumberOfSquadMembers() > 0
                && squads[s]->getSquadLeader() && squads[s]->getSquadLeader()->isBot()
                && botAlive(squads[s]->getSquadLeader()->getBot()))
                found = squads[s];
        if (!found)
        {
            ++i;    // the squad has no living bot leader yet: it keeps its place
            continue;
        }
        start(found, queue[i].side, queue[i].kind, queue[i].x, queue[i].z);
        queue.erase(queue.begin() + i);
    }
    for (int side = 1; side <= 2; ++side)
    {
        std::vector<SquadCoordinator*>& squads = squadsBySide[side - 1];
        for (unsigned int s = 0; s < squads.size(); ++s)
        {
            SquadCoordinator* const squad = squads[s];
            if (!squad)
                continue;
            std::map<int, Order>::iterator it = orders().find(keyOf(squad));
            if (it == orders().end() || !active(it->second))
                continue;
            Order& order = it->second;
            if (squad->getNumberOfSquadMembers() == 0)
            {
                order.phase = PhaseDone;
                continue;
            }
            // The side's information about a vehicle is replaced at times (the side boards it, it ages
            // out): find the one whose AI object is the vehicle's, by comparison only.
            if (order.vehicle && order.vehicleObject && !informationManager->getInformation(order.vehicle))
            {
                std::vector<unsigned int> handles;
                static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)
                    ->getAllInformation(handles, side, true, 0, 0);
                for (unsigned int h = 0; h < handles.size(); ++h)
                {
                    Information* const info = informationManager->getInformation(handles[h]);
                    if (info && info->isPrimary() && info->getAIObject() == order.vehicleObject)
                    {
                        squadLine(squad, "squad order: the vehicle's information was replaced, found again");
                        order.vehicle = handles[h];
                        break;
                    }
                }
            }
            // Once aboard, the vehicle is the one the squad's seated bots sit in, the leader first: the
            // side's information chosen at the start can freeze and vanish (Commander.log E7, E8).
            if (order.vehicle && (order.phase == PhaseRiding || order.phase == PhaseDropping))
            {
                SquadMember* const leader = squad->getSquadLeader();
                Bot* seated = leader && leader->isBot() && botAlive(leader->getBot())
                                      && order.seats.count(leader->getBot()->getBotId()) ? leader->getBot() : 0;
                for (int i = 0; !seated && i < squad->getNumberOfSquadMembers(); ++i)
                {
                    SquadMember* const member = squad->getSquadMember(i);
                    if (member && member->isBot() && botAlive(member->getBot()) && order.seats.count(member->getBot()->getBotId())
                        && vehicleOf(member->getBot(), side))
                        seated = member->getBot();
                }
                const unsigned int sitting = seated ? vehicleOf(seated, side) : 0;
                // Only the same vehicle under new information: close to where it was (a bot that died
                // and spawned elsewhere sits in another one).
                if (sitting && sitting != order.vehicle && informationManager->getInformation(sitting)
                    && distanceXZ(informationManager->getInformation(sitting)->getPosition(), order.vehicleAt) < 40.0f)
                {
                    order.vehicle = sitting;
                    order.vehicleObject = informationManager->getInformation(sitting)->getAIObject();
                }
            }
            // A seated bot that died loses its seat; the place and the vehicle's health go to the log.
            for (std::map<unsigned int, unsigned int>::iterator seat = order.seats.begin(); seat != order.seats.end();)
            {
                Bot* dead = 0;
                for (int i = 0; i < squad->getNumberOfSquadMembers() && !dead; ++i)
                {
                    SquadMember* const member = squad->getSquadMember(i);
                    if (member && member->isBot() && member->getBot() && member->getBot()->getBotId() == seat->first
                        && !botAlive(member->getBot()))
                        dead = member->getBot();
                }
                if (!dead)
                {
                    ++seat;
                    continue;
                }
                Information* const vehicle = informationManager->getInformation(order.vehicle);
                IPIPhysical* const physical = vehicle ? vehicle->getPhysical() : 0;
                squadLine(squad, "squad order: bot %u died (%s), vehicle last at %.0f %.0f, its health %s %.0f %%", seat->first,
                          phaseName(order.phase), order.vehicleAt.x, order.vehicleAt.z, vehicle ? "" : "unknown, last",
                          physical ? 100.0f * healthFraction(physical->getHealth(), physical->getMaxHealth()) : 0.0f);
                order.seats.erase(seat++);
            }
            {
                Information* const vehicle = informationManager->getInformation(order.vehicle);
                if (vehicle)
                    order.vehicleAt = vehicle->getPosition();
            }
            if (order.vehicle && order.seats.empty())
            {
                finish(squad, order, "every seated bot died");
                continue;
            }
            const SquadView v = viewOf(squad, order, side);
            if (v.alive == 0 && order.phase != PhaseDropping)
                continue;   // all dead: the order waits for the respawn (boarding keeps its time limit)
            const SquadPhase next = nextPhase(order.phase, v, t, order.clock);
            if (next == order.phase && order.phase == PhaseRiding && t - order.loggedAt >= 20.0)
            {
                order.loggedAt = t;
                squadLine(squad, "squad order %s: riding, %d of %d aboard, %.0f m from the drop point, %.1f m/s",
                          squadOrderName(order.kind), v.aboard, v.alive, v.distanceToDrop, v.vehicleSpeed);
            }
            if (next == order.phase)
                continue;
            if (order.vehicle && !v.vehicleUsable)
            {
                Information* const lost = informationManager->getInformation(order.vehicle);
                squadLine(squad, "squad order: the vehicle is %s", !lost ? "no longer known to the side (information gone)"
                                                                   : "a wreck");
            }
            squadLine(squad, "squad order %s: %s -> %s (%d of %d aboard, %.0f m from the drop point)", squadOrderName(order.kind),
                      phaseName(order.phase), phaseName(next), v.aboard, v.alive, v.distanceToDrop);
            if (next == PhaseDone && order.phase == PhaseDropping && v.aboard > 0)
                for (int i = 0; i < squad->getNumberOfSquadMembers(); ++i)
                {
                    SquadMember* const member = squad->getSquadMember(i);
                    if (member && member->isBot() && botAlive(member->getBot())
                        && inOrderVehicle(member->getBot(), side, order))
                        squadLine(squad, "squad order: bot %u still aboard after the drop (%s)", member->getBot()->getBotId(),
                                  member->isSquadLeader() ? "leader" : "member");
                }
            order.phase = next;
            order.clock = startPhase(t);
            if (next == PhaseRiding && order.hasDrop)
                sendSquad(squad, order.drop);
            else if (next == PhaseDropping && v.vehicleUsable)
            {
                // The driver stops where the vehicle is: a goal ahead keeps the leader driving.
                Information* const vehicle = informationManager->getInformation(order.vehicle);
                if (vehicle)
                    sendSquad(squad, vehicle->getPosition());
            }
            else if (next == PhaseDone)
                finish(squad, order, order.vehicle && !v.vehicleUsable ? "vehicle lost" : "done");
        }
    }
}

enum ChangeDecision
{
    ChangeFree,    // BBChange decides as usual
    ChangeStay,    // no seat change
    ChangeGoTo     // to `handle`: a seat of the order's vehicle, or the soldier (get out)
};

// BBChange's question for a bot of a squad with an order.
inline ChangeDecision changeFor(Bot* bot, int side, unsigned int& handle)
{
    if (!featureOn(FeatureSquadOrders) || !bot || !bot->getSquadMember() || !bot->getSquadMember()->getSquad())
        return ChangeFree;
    std::map<int, Order>::iterator it = orders().find(keyOf(bot->getSquadMember()->getSquad()));
    if (it == orders().end() || !active(it->second) || !it->second.vehicle)
        return ChangeFree;
    Order& order = it->second;
    const bool aboard = inOrderVehicle(bot, side, order);
    switch (order.phase)
    {
    case PhaseBoarding:
    {
        if (aboard)
            return ChangeStay;
        std::map<unsigned int, unsigned int>::iterator seat = order.seats.find(bot->getBotId());
        if (seat == order.seats.end())
            return ChangeFree;
        Information* const info = informationManager->getInformation(seat->second);
        if (!info || !info->getUnit() || info->getUnit()->isOccupied())
            return ChangeFree;
        handle = seat->second;
        if (!order.told[bot->getBotId()])
        {
            order.told[bot->getBotId()] = true;
            Information* const self = informationManager->getInformation(bot->getCurrentEquipment());
            squadLine(bot->getSquadMember()->getSquad(), "squad order: bot %u heads for its seat, %.0f m", bot->getBotId(),
                      self ? distanceXZ(self->getPosition(), info->getPosition()) : -1.0f);
        }
        return ChangeGoTo;
    }
    case PhaseRiding:
        return aboard ? ChangeStay : ChangeFree;
    case PhaseDropping:
        if (!aboard)
            return ChangeFree;
        handle = bot->getPlayer()->getSoldier()->getInformation(side);
        if (!order.told[bot->getBotId() | 0x80000000u])
        {
            order.told[bot->getBotId() | 0x80000000u] = true;
            squadLine(bot->getSquadMember()->getSquad(), "squad order: bot %u gets out", bot->getBotId());
        }
        return ChangeGoTo;
    default:
        return ChangeFree;
    }
}

// The test aid's command: queued until the squad has a living bot leader.
inline void queue(int side, int squad, const std::string& name, float x, float z, float delay = 0.0f)
{
    const SquadOrderKind kind = squadOrderFromName(name);
    if (kind == SquadOrderNone || side < 1 || side > 2 || squad < 1 || squad > 9)
    {
        logLine("squadOrder %d %d %s: unknown side, squad or order, nothing changes", side, squad, name.c_str());
        return;
    }
    if (!featureOn(FeatureSquadOrders))
    {
        logLine("squadOrder %d %d %s: the SquadOrders function is off (Advanced commander), nothing changes", side, squad,
                name.c_str());
        return;
    }
    Pending order = {side, squad, kind, x, z, now() + (delay > 0.0f ? delay : 0.0f)};
    // A line read again (the config is executed more than once) replaces the squad's queued order.
    for (std::size_t i = 0; i < pending().size(); ++i)
        if (pending()[i].side == side && pending()[i].squad == squad)
        {
            pending()[i] = order;
            return;
        }
    pending().push_back(order);
    logLine("squadOrder side %d squad %d: %s %.0f %.0f queued, in %.0f s", side, squad, squadOrderName(kind), x, z,
            delay > 0.0f ? delay : 0.0f);
}

inline void reset()
{
    orders().clear();
    pending().clear();
}

} } } }
