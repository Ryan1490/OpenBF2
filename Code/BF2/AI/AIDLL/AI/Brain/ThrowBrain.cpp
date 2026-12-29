// [CHOSEN, not recovered] docs/bot-brain.md, "What he throws".

#include "ThrowBrain.h"

#include <map>

#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPActionInline.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFPhysics.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kFlights = 3;                     // of one bot each time he is asked
const int kOfAll = 6;                       // of all of them

struct Asked
{
    ThrowSearch search;
    const WeaponInfo* weapon = 0;
};

std::map<unsigned int, Asked> asked;
double tickAt = -1.0;
int left = 0;

// The level as something thrown meets it.
struct Level
{
    IAIObjectEnvironment* world;
    bool operator()(const Vec3& from, const Vec3& to, Surface& first)
    {
        SurfaceTouch touch;
        if (!world->touches(from, to, touch))
            return false;
        first.at = touch.at;
        first.normal = touch.normal;
        first.elasticity = touch.elasticity;
        first.friction = touch.friction;
        first.water = touch.water;
        return true;
    }
};

} // namespace

ThrowAnswer throwWays(Bot* bot, const WeaponInfo* weapon, const Vec3& from, const Vec3& at, float good, float clear, float slack)
{
    Asked& one = asked[bot->getBotId()];
    if (one.weapon != weapon || throwing::distance(one.search.goal(), at) > 0.5f || throwing::distance(one.search.from(), from) > slack)
    {
        ProjectileFlight what;
        if (!weapon->getFlight(what))
            return ThrowNever;
        const float gravity = static_cast<IAIPhysics*>(CommonSingletonServer::m_iaiPhysics)->getGravity() * what.gravityModifier;
        const Flight flight = {what.speed, gravity, what.drag, what.life, what.bounces, what.elasticity, what.friction, what.builds};
        one.weapon = weapon;
        one.search.start(flight, from, at, good, clear);
    }
    if (!one.search.done())
    {
        const double now = bapinline::gameTime();
        if (now != tickAt)
        {
            tickAt = now;
            left = kOfAll;
        }
        Level level = {static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)};
        for (int i = 0; i < kFlights && left > 0 && !one.search.done(); ++i, --left)
            one.search.step(1, level);
    }
    return !one.search.done() ? ThrowLooks : one.search.found() ? ThrowThere : ThrowNever;
}

const ThrowSearch* throwOf(Bot* bot)
{
    const std::map<unsigned int, Asked>::const_iterator it = asked.find(bot->getBotId());
    return it == asked.end() || !it->second.weapon ? 0 : &it->second.search;
}

void forgetThrows()
{
    asked.clear();
    tickAt = -1.0;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
