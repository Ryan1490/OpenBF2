// [CHOSEN, not recovered] See PostFlags.h.
#include "PostFlags.h"
#include "FlagWatch.h"

#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../IGameLogic.h"
#include "../Objects/Game/ArtilleryHandler.h"
#include "../Objects/Game/ObjectSpawner.h"
#include "../Objects/Game/RemoteControlledObject.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectSpawner.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace dice {
namespace hfe {
namespace command {

namespace {

typedef std::map<unsigned int, world::IObject*> Objects;

FlagWatch s_watch;
std::set<unsigned int> s_cut;                   // the posts that do not serve now
std::map<unsigned int, int> s_flags;            // of each post
std::map<unsigned int, int> s_back;             // of those whose flag is back: seconds until they serve
double s_looked = -1.0e9;
bool s_serves = false;                          // openbf2.command.lostFlag

const Objects* spawners() { return gameLogic ? static_cast<const Objects*>(gameLogic->getObjectSpawnerMap()) : 0; }

// The flag of whoever has put it there; -1: nobody has, or it hangs on none.
int flagOf(unsigned int thing)
{
    const Objects* const all = spawners();
    for (const auto& one : all ? *all : Objects())
    {
        world::IObjectSpawner* const spawner = one.second ? static_cast<world::IObjectSpawner*>(one.second->queryInterface(world::IID_IObjectSpawner)) : 0;
        if (spawner && static_cast<world::ObjectSpawner*>(one.second)->getLastSpawned() == static_cast<int>(thing))
            return spawner->getControlPointId();
    }
    return -1;
}

} // anonymous namespace

bool postServes(world::IObject& post) { return s_serves || s_cut.empty() || !s_cut.count(post.getObjectId()); }
bool lostFlagServes() { return s_serves; }

int flagOfPost(world::IObject& post)
{
    const std::map<unsigned int, int>::const_iterator known = s_flags.find(post.getObjectId());
    return known == s_flags.end() ? -1 : known->second;
}

int backOfPost(world::IObject& post)
{
    const std::map<unsigned int, int>::const_iterator known = s_back.find(post.getObjectId());
    return s_serves || known == s_back.end() ? 0 : known->second;
}

void setLostFlagServes(bool on)
{
    s_serves = on;
    s_looked = -1.0e9;
}

void postsAnew()
{
    s_watch.clear();
    s_cut.clear();
    s_flags.clear();
    s_back.clear();
    s_looked = -1.0e9;
}

void followPosts(double time)
{
    if (!gameLogic || !gameLogic->isServer() || (time - s_looked < 1.0 && time >= s_looked))
        return;
    s_looked = time;
    const Objects* const posts = static_cast<const Objects*>(gameLogic->getRemoteControlledObjectMap());
    const Objects* const flags = gameLogic->getControlPointMap();
    std::set<unsigned int> cut;
    s_flags.clear();
    s_back.clear();
    for (const auto& one : posts && !s_serves ? *posts : Objects())
    {
        world::RemoteControlledObject* const post = static_cast<world::RemoteControlledObject*>(one.second);
        const int side = post ? post->getTeam() : 0;
        const world::IObject* const whole = post ? world::getRootParent(post) : 0;
        if ((side != 1 && side != 2) || !whole)
            continue;
        const int flag = flagOf(whole->getObjectId());
        s_flags[post->getObjectId()] = flag > 0 ? flag : -1;
        const Objects::const_iterator at = flag > 0 && flags ? flags->find(static_cast<unsigned int>(flag)) : Objects::const_iterator();
        world::IControlPoint* const point = flag > 0 && flags && at != flags->end() && at->second
                                          ? static_cast<world::IControlPoint*>(at->second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!point || s_watch.serves(post->getObjectId(), side, point->getTeam(), time))
            continue;
        cut.insert(post->getObjectId());
        const double back = s_watch.back(post->getObjectId(), side, time);
        if (back > 0.0)
            s_back[post->getObjectId()] = static_cast<int>(std::ceil(back));
    }
    if (cut == s_cut)
        return;
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (s_tells)
        std::fprintf(stderr, "Command: %d posts stand at a flag that their side has lost\n", static_cast<int>(cut.size())), std::fflush(stderr);
    s_cut = cut;
    if (world::artilleryManager)
        world::artilleryManager->refresh();     // the guns are counted when one comes or goes, everything else all the time
}

} // namespace command
} // namespace hfe
} // namespace dice
