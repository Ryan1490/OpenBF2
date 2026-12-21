// [CHOSEN, not recovered] docs/navmesh.md

#include "DriverBody.h"

#include <algorithm>
#include <map>

#include "BrainRules.h"
#include "BrainWorld.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadFormation.h"
#include "../AIBot/SquadMember.h"
#include "../AIBot/WaypointList.h"
#include "../AIBotActionPlan/BAPAMoveToFinding.h"
#include "../AIBotBehaviourPattern/DepartureWait.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/InformationManager.h"
#include "../Navmesh/NavmeshSystem.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const double kLook = 0.25;                  // seconds between two decisions
const double kKeepsSight = 2.5;             // seconds an enemy that went out of sight is still shot at
const double kRefused = 2.0;                // seconds before he asks again for a way there was none for
const int kNoOrders = 8;                    // WPEmpty

struct Wheel
{
    DriverMind mind;
    double looked = -1000.0;
    DriverMove move = DriverStands;
    const char* why = "";                   // for the logs
};

Wheel& wheelOf(Bot* bot)
{
    static std::map<unsigned int, Wheel> wheels;
    return wheels[bot->getBotId()];
}

// Where his orders send him, as BBMoveTo has it.
bool sentTo(Bot* bot, Information* own, Vec3& to, bool& there)
{
    WaypointList* const orders = bot->getWaypoints();
    if (!orders || orders->getId() == kNoOrders || orders->getWayPointError() || !orders->getGoalPoint(to) || !own->getPhysical())
        return false;
    there = flat(own->getPosition(), to) < std::max(orders->getWayPointRadius(), own->getPhysical()->getSmallestRadius() + 1.0f);
    SquadMember* const member = bot->getSquadMember();
    if (member && member->isAtFormationSlot() && !member->getSquad()->getSquadFormation()->shouldSquadMoveOut())
        there = true;
    return true;
}

class DriveAsTold : public BAPAMoveToFinding
{
public:
    DriveAsTold(Bot* bot, const Vec3& to, float near, float speed, unsigned long long controls, unsigned int target, float reach,
                int patternId)
        : BAPAMoveToFinding(bot, to, speed, speed, 0, controls, patternId, near, 0.0f), m_who(bot), m_target(target),
          m_reach(reach), m_refused(-1000.0)
    {
    }

    virtual int update(Vec2& point, bool& reached, bool& stop, float slice)
    {
        reached = false;                    // the statement never ends by itself
        stop = true;
        Information* const own = selfOf(m_who);
        Vec3 to;
        bool there = false;
        if (!own || !own->getMobile() || !sentTo(m_who, own, to, there))
            return 1;
        const double time = now();
        Wheel& wheel = wheelOf(m_who);
        if (time - wheel.looked >= kLook || time < wheel.looked)
        {
            DriverFacts facts;
            facts.time = time;
            const bool waits = !there && departure::waitsForPassengers(m_who);
            facts.sent = !there && !waits;
            Information* const target = informationManager->getInformation(m_target);
            if (target)
            {
                facts.man = target->isOfType(ITSoldier);
                facts.duels = seesNow(m_who, m_target, kKeepsSight) && metresTo(own->getPosition(), target->getPosition()) < m_reach;
            }
            wheel.looked = time;
            wheel.move = driverMove(facts, wheel.mind);
            wheel.why = wheel.move == DriverGoesOn ? " holds course" : wheel.mind.stands ? " duels" : waits ? " waits for passengers" : " is there";
        }
        if (wheel.move == DriverStands)
        {
            // He stands where he means to. What takes a bot for stuck after twenty seconds in one place counts from when he goes on.
            BotNavigation* const way = m_who->getBotNavigation();
            if (!way->getIsStuck())
                way->clearProgress();
            return 1;
        }
        if (time - m_refused < kRefused && time >= m_refused)
            return 1;
        getCoordinate() = to;
        Vec2 next = point;
        bool arrived = false, waits = false;
        if (!BAPAMoveToFinding::update(next, arrived, waits, slice))
        {
            m_refused = time;
            wheel.why = " has no way";
            return 1;
        }
        point = next;
        stop = arrived || waits;
        return 1;
    }

    virtual bool isFinished(Bot*) { return false; }

private:
    Bot* m_who;
    unsigned int m_target;
    float m_reach;
    double m_refused;
};

} // namespace

bool leadsWheels(Bot* bot, Information* target)
{
    Information* const own = selfOf(bot);
    Vec3 to;
    bool there = false;
    return NavmeshSystem::instance().settings.HoldCourse >= 1.0f && target && own && own->getMobile() && own->getControlInfo()
        && !own->isOfType(ITSoldier) && !target->isOfType(ITAir) && bot->getBotNavigation()->meshServes() && sentTo(bot, own, to, there);
}

BAPStatement* driveAsTold(Bot* bot, unsigned int target, float reach, int patternId)
{
    Information* const own = selfOf(bot);
    const float speed = own->getMobile()->getMaxSpeed();
    return checkPointer(new DriveAsTold(bot, own->getPosition(), bot->getWaypoints()->getWayPointRadius() * 0.5f, speed,
                                        own->getControlInfo()->getDriveControls(), target, reach, patternId));
}

const char* drivesHow(Bot* bot)
{
    const Wheel& wheel = wheelOf(bot);
    const double since = now() - wheel.looked;
    return since < 0.0 || since > 2.0 * kLook ? "" : wheel.why;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
