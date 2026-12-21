// [CHOSEN, not recovered] docs/bot-brain.md

#include "Supplies.h"

#include <algorithm>
#include <map>

#include "BrainLog.h"
#include "BrainRules.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "SoldierBrain.h"
#include "TacticRules.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Navmesh/NavmeshSystem.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kErrands = 1000000;               // their tasks, never one of the squad's
const double kLooks = 2.0;                  // seconds between two thoughts about it
const double kAtMost = 60.0, kBeside = 15.0;        // seconds until he gives it up: on the way, and beside it

struct Errand
{
    unsigned int object = 0;                // 0 for none
    bool ammo = false;                      // else he wants to be healed
    int task = 0;
    Vec3 place = {0.0f, 0.0f, 0.0f};
    double since = 0.0, next = 0.0, there = -1.0;
};
std::map<unsigned int, Errand> errands;     // by bot
int lastErrand = 0;
double lastTime = 0.0;
std::vector<NavmeshSupply> known;           // as they were a moment ago
double knownAt = -1000.0;

const std::vector<NavmeshSupply>& supplies(double time)
{
    if (time - knownAt > 0.5 || time < knownAt)
    {
        known = NavmeshSystem::instance().supplies();
        knownAt = time;
    }
    return known;
}

// What is left for his gun, 0..1. Grenades and what he plants do not count.
float ammoOf(Information* own)
{
    IPIArmament* const arms = own->hasArmament() ? own->getArmament() : 0;
    int most = 0;
    float left = 1.0f;
    for (std::size_t i = 0; arms && i < arms->getWeapons().size(); ++i)
    {
        WeaponInfo* const one = WeaponInfoManager::m_instance->getInformation(arms->getWeapon(static_cast<int>(i)));
        if (!one || one->getIsThrown() || one->getMaxAmmo() <= most)
            continue;
        most = one->getMaxAmmo();
        left = std::min(1.0f, static_cast<float>(one->getAmmo()) / most);
    }
    return left;
}

const NavmeshSupply* supplyOf(unsigned int object, double time)
{
    const std::vector<NavmeshSupply>& all = supplies(time);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].object == object)
            return &all[i];
    return 0;
}

} // namespace

bool supplyTask(BotMain* bot, const Vec3& objective, bool hasObjective, bool busy, Task& task)
{
    const Tuning& t = tuning();
    if (!(t.Supply_active > 0.0f) || !MeshNavigator::serves())
        return false;
    const double time = now();
    if (time < lastTime - 1.0)
        forgetSupplies();
    lastTime = time;
    Information* const own = selfOf(bot);
    if (!own || !own->isOfType(ITSoldier) || !own->getPhysical() || swims(own) || ledByPlayer(bot))
        return false;
    Errand& errand = errands[bot->getBotId()];
    const Vec3 at = standsAt(own);
    const float foe = enemyInSight(bot);
    if (!errand.object)
    {
        if (time < errand.next)
            return false;
        errand.next = time + kLooks;
        const float ammo = ammoOf(own), health = static_cast<float>(own->getPhysical()->getHealth());
        SupplyNeed need;
        need.ammo = ammo;
        need.health = health;
        need.lowAmmo = t.Supply_ammo;
        need.lowHealth = t.Supply_health;
        if (busy || foe >= 0.0f || pressureOn(bot) > 0.3f || (ammo >= need.lowAmmo && health >= need.lowHealth))
            return false;
        const std::vector<NavmeshSupply>& all = supplies(time);
        const NavmeshSupply* best = 0;
        Vec3 where = at;
        float least = 1e9f;
        MeshNavigator feet;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const NavmeshSupply& one = all[i];
            if (!one.soldiers || (one.side && one.side != bot->getSide()) || one.speed > 0.5f)
                continue;
            const float away = flat(at, one.at), out = hasObjective ? away + flat(one.at, objective) - flat(at, objective) : away;
            if (away > t.Supply_range || away >= least || !worthSupply(need, one.ammo, one.heal, out))
                continue;
            Vec3 place = one.at;
            if (!feet.settle(at, place) || metresTo(place, one.at) > one.radius)
                continue;
            least = away;
            best = &one;
            where = place;
        }
        if (!best)
            return false;
        errand.object = best->object;
        errand.ammo = best->ammo && ammo < need.lowAmmo;
        errand.task = -(kErrands + ++lastErrand);
        errand.place = where;
        errand.since = time;
        errand.there = -1.0;
        say(LogBot, "bot %u: %.0f %% ammunition, %.0f %% health: goes to %s, %.0f m away", bot->getBotId(), ammo * 100.0f, health * 100.0f,
            best->name.c_str(), least);
    }
    else
    {
        const NavmeshSupply* const one = supplyOf(errand.object, time);
        const float ammo = ammoOf(own), health = static_cast<float>(own->getPhysical()->getHealth());
        const bool beside = one && metresTo(at, one->at) < one->radius;
        if (beside && errand.there < 0.0)
            errand.there = time;
        const bool served = errand.ammo ? ammo > 0.8f : health > 0.9f;
        const char* const why = !one ? "it is gone" : served ? "has what he needs" : foe >= 0.0f && foe < 40.0f ? "an enemy" : busy ? "his squad needs him"
                                : time - errand.since > kAtMost ? "takes too long" : errand.there >= 0.0 && time - errand.there > kBeside ? "gets nothing there" : 0;
        if (why)
        {
            say(LogBot, "bot %u: %s, back to his squad with %.0f %% ammunition, %.0f %% health", bot->getBotId(), why, ammo * 100.0f, health * 100.0f);
            errand.object = 0;
            errand.next = time + (served ? 5.0 : 30.0);
            return false;
        }
    }
    task = Task();
    task.id = errand.task;
    task.kind = TaskTravel;
    task.place = errand.place;
    task.radius = 1.5f;
    task.look = hasObjective ? objective : errand.place;
    task.since = errand.since;
    task.until = errand.since + kAtMost;
    return true;
}

void forgetSupplies()
{
    errands.clear();
    known.clear();
    knownAt = -1000.0;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
