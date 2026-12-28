// [CHOSEN, not recovered] docs/bot-brain.md

#include "Objectives.h"

#include "BrainWorld.h"
#include "CommanderBrain.h"
#include "HuntRules.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/Information.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../AIStrategicEntity/AIStrategicObjectManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../../Game/Command/CommandDesk.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

std::vector<Objective> all;
std::vector<AIStrategicArea*> areas;        // where each comes from
bool begun = false;                         // who had them at first is known
std::vector<float> counters;                // how far each flag was at the last look
double counted = -1000.0;

IAIGame* game() { return static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame); }

// The strategic areas of the level, in its order. A flag that can change hands is open; a base is locked; an area without a
// flag is a place to be at.
void readConquest()
{
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    std::size_t count = 0;
    bool same = true;
    for (std::size_t i = 0; i < objects.size(); ++i)
        if (AIStrategicArea* const area = dynamic_cast<AIStrategicArea*>(objects[i]))
        {
            same = same && count < areas.size() && areas[count] == area;
            ++count;
        }
    if (!same || count != areas.size())
    {
        all.clear();
        areas.clear();
        begun = false;
        for (std::size_t i = 0; i < objects.size(); ++i)
            if (AIStrategicArea* const area = dynamic_cast<AIStrategicArea*>(objects[i]))
            {
                Objective one;
                one.id = static_cast<int>(all.size());
                one.name = area->m_name;
                all.push_back(one);
                areas.push_back(area);
            }
    }
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const AIStrategicArea* const area = areas[i];
        Objective& one = all[i];
        bool active = false;
        const bool flag = area->m_controlPointId != 0xFFFFFFFFu;
        one.action = flag ? ObjectiveTake : ObjectiveReach;
        one.state = flag && game()->getControlPointInfo(area->m_controlPointId, one.place, one.radius, active) && active
                    && one.radius > 2.0f ? ObjectiveOpen : ObjectiveLocked;
        // As the side knows it now; AIStrategicObject::getSide answers with who had it at first.
        for (int side = 1; side <= 2; ++side)
            one.ours[side - 1] = area->m_status[side - 1] == StatusMap::Owned;
    }
    const double time = now();
    if (time < counted || time - counted > 0.5)
    {
        const bool known = counters.size() == all.size() && time - counted < 2.0 && time >= counted;
        counters.resize(all.size(), 0.0f);
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            if (all[i].action != ObjectiveTake)
                continue;
            const float counter = game()->getControlPointTakeOverCounter(areas[i]->m_controlPointId), change = counter - counters[i];
            const int owner = game()->getOwnerOfControlPoint(areas[i]->m_controlPointId);
            for (int side = 1; side <= 2; ++side)
                if (!known || goesWell(owner, side, counter, change))
                    all[i].well[side - 1] = time;
            counters[i] = counter;
        }
        counted = time;
    }
    if (begun)
        return;
    std::vector<int> owners;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        owners.push_back(all[i].action == ObjectiveTake ? game()->getOwnerOfControlPoint(areas[i]->m_controlPointId) : 0);
        begun = begun || owners.back() == 1 || owners.back() == 2;
    }
    findHomes(all, owners);
}

} // namespace

const std::vector<Objective>& objectives()
{
    readConquest();
    return all;
}

float stalledFor(const Vec3& pole, int side)
{
    const std::vector<Objective>& known = objectives();
    for (std::size_t i = 0; i < known.size(); ++i)
        if (known[i].action == ObjectiveTake && isOpen(known[i]) && flat(known[i].place, pole) < 1.0f && (side == 1 || side == 2))
            return static_cast<float>(now() - known[i].well[side - 1]);
    return 0.0f;
}

void forgetObjectives()
{
    all.clear();
    areas.clear();
    counters.clear();
    counted = -1000.0;
}

const Objective* objective(int id)
{
    const std::vector<Objective>& known = objectives();
    return id >= 0 && id < static_cast<int>(known.size()) ? &known[id] : 0;
}

Stake stake()
{
    Stake now;
    for (int side = 1; side <= 2; ++side)
        now.lives[side - 1] = game()->getTickets(side);
    now.left = desk() ? desk()->roundLeft() : 0.0f;
    return now;
}

int orderedObjective(BotMain* bot)
{
    SquadCoordinator* const squad = squadOf(bot);
    const AIStrategicArea* const area = squad && squad->squadHasMission() ? squad->getSquadStrategicAreaAssignment() : 0;
    if (!area)
        return -1;
    objectives();
    for (std::size_t i = 0; i < areas.size(); ++i)
        if (areas[i] == area)
            return static_cast<int>(i);
    return -1;
}

Vec3 orderPlace(const Objective& objective, Information* own, int side)
{
    return areas[objective.id]->getOrderPos(own ? own->getMobile()->getVehicleNumber() : -1, side);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
