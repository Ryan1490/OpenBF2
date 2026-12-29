// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever flies".

#include "AirBrain.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CommandRules.h"
#include "CommanderBrain.h"
#include "CrewBrain.h"
#include "SquadBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../Navmesh/NavmeshSystem.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const IAITerrain* terrain() { return static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain); }

// What he has been told by a player, and where that is. 0: nothing.
const Told* errandOf(Bot* bot, Information* aircraft, SquadPlan& plan)
{
    if (!bot || !aircraft || !aircraft->isOfType(ITAir) || !crewsServe())
        return 0;
    const Told* const told = toldOf(bot);
    if (told && told->mission.kind == MissionBoard)
        return 0;                           // he was to get in, and no more
    int goal = -1;
    return told && told->rank > RankBrain && goalOf(static_cast<BotMain*>(bot), aircraft, plan, goal) ? told : 0;
}

} // namespace

bool landsDry(const Vec3& from, Vec3& below)
{
    const NavmeshStore& store = NavmeshSystem::instance().store(BodySoldier);
    NavmeshSpot spot;
    if (!store.find(from, 5.0f, 1.0f, 500.0f, -1, spot))
        return false;
    below = spot.at;
    return !isWet(below, kWades);
}

bool flightTo(Bot* bot, Vec3& to, float& round, float& height)
{
    Information* const own = bot ? selfOf(bot) : 0;
    SquadPlan plan;
    const Told* const told = own && own->isPrimary() ? errandOf(bot, own, plan) : 0;
    if (!told)
        return false;
    const bool hovers = own->isOfType(ITHelicopter);
    to = plan.objective;
    // Over a ship that is its deck, not the bottom of the sea.
    to.y = std::max(to.y, std::max(terrain()->getTerrainAltitude(to.x, to.z), terrain()->getWaterLevel(to.x, to.z)));
    round = hovers ? 5.0f : 30.0f;
    height = hovers ? 22.0f : 70.0f;
    if (sayDue(0xC0210000u + bot->getBotId(), 15.0))
        say(LogSquad, "bot %u flies %s for his %s, %.0f m to go, at %.0f/%.0f", bot->getBotId(), own->getName().c_str(),
            told->rank == RankCommander ? "commander" : "leader", flat(own->getPosition(), to), to.x, to.z);
    return true;
}

int dropsHere(Bot* bot, Information* aircraft, bool alone)
{
    SquadPlan plan;
    const Told* const told = errandOf(bot, aircraft, plan);
    if (!told)
        return -1;
    // Who is to stay with his leader does, and nobody leaves a gun that flies.
    if (told->mission.kind == MissionFollow || (alone && aircraft->hasArmament()))
        return 0;
    const Vec3 at = aircraft->getPosition();
    const float level = terrain()->getWaterLevel(plan.objective.x, plan.objective.z);
    const bool deck = level > terrain()->getTerrainAltitude(plan.objective.x, plan.objective.z) + kWades;
    Vec3 below = at;
    if (flat(at, plan.objective) > (deck ? 16.0f : 60.0f) || !landsDry(at, below))
        return 0;
    if (sayDue(0xC0220000u + bot->getBotId(), 10.0))
        say(LogSquad, "bot %u: %s out of %s here, %.0f m from the place, %.0f m down", bot->getBotId(), alone ? "he gets" : "everyone",
            aircraft->getName().c_str(), flat(at, plan.objective), at.y - below.y);
    return 1;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
