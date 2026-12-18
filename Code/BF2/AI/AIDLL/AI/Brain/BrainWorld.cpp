// [CHOSEN, not recovered] docs/bot-brain.md

#include "BrainWorld.h"

#include <algorithm>
#include <map>

#include "BrainSettings.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIBotActionPlan/BAPActionInline.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIUtils/IgnoreListPredicate.h"
#include "../Main/AIPathfindingSearchTypes.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

double now()
{
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    return timer ? timer->getGameTime() : 0.0;
}

Information* selfOf(Bot* bot) { return informationManager->getInformation(bot->getCurrentEquipment()); }

bool isOnFoot(Information* info)
{
    return info && info->isOfType(ITSoldier) && info->getPhysical() && !info->getPhysical()->getManDown()
           && info->getPhysical()->getHealth() > 0.0f && info->getSoldierPose() != SPSwimming;
}

bool isFree(BotMain* bot, Information* own)
{
    IAIPlayer* const player = bot->getPlayer();
    return isOnFoot(own) && own->getArmament() && own->getMobile() && own->getControlInfo() && own->getUnit() && player
           && !bot->isAutoController() && !bot->isDead() && !bot->getManDown() && !bot->isJustSpawned()
           && !player->isClimbingLadder() && !player->isParachuting();
}

SquadCoordinator* squadOf(Bot* bot)
{
    SquadMember* const member = bot->getSquadMember();
    return member ? member->getSquad() : 0;
}

int squadKey(Bot* bot)
{
    SquadCoordinator* const squad = squadOf(bot);
    return squad ? bot->getSide() * 1000 + squad->getSquadId() : 100000 + static_cast<int>(bot->getBotId());
}

bool ledByPlayer(Bot* bot)
{
    SquadCoordinator* const squad = squadOf(bot);
    SquadMember* const leader = squad ? squad->getSquadLeader() : 0;
    return leader && !leader->isBot();
}

bool clearLine(const Vec3& from, const Vec3& to, IAIObject* ignore, IAIObject* alsoIgnore)
{
    std::vector<IAIObject*> ignored;
    ignored.reserve(2);
    if (ignore)
        ignored.push_back(ignore);
    if (alsoIgnore)
        ignored.push_back(alsoIgnore);
    IgnoreListPredicate predicate(ignored);
    Vec3 hit = {0.0f, 0.0f, 0.0f};
    return !static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)
                ->collideLineWithWorld(from, to, &predicate, &hit);
}

// ---- enemies

namespace {

struct Known { Contact contact; Vec3 by; };     // `by`: where the one who reported him stood
typedef std::map<unsigned int, Known> Book;     // by handle; fire without a face has keys of its own
std::map<int, Book> books;                      // by squad
double lastTime = 0.0;

const unsigned int kFireKey = 0x80000000u;

void freshen()
{
    const double time = now();
    if (time < lastTime - 1.0)
        books.clear();                          // the next map
    lastTime = time;
}

bool hostile(Bot* bot, Information* info)
{
    return info && info->getPhysical() && info->getSide() != 0 && info->getSide() != bot->getSide()
           && !info->getPhysical()->getManDown() && info->getPhysical()->getHealth() > 0.0f
           && (info->isOfType(ITSoldier) || (info->getUnit() && info->getUnit()->isOccupied()));
}

} // namespace

void forgetWorld() { books.clear(); }

IAIObject* objectOf(const Contact& contact)
{
    Information* const info = contact.handle == kNobody ? 0 : informationManager->getInformation(contact.handle);
    return info ? info->getAIObject() : 0;
}

void noteSeen(Bot* bot)
{
    freshen();
    const double time = now();
    Information* const own = selfOf(bot);
    if (!own)
        return;
    Book& book = books[squadKey(bot)];
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        const SensedObject* const object = it->second;
        if (!object || !(object->m_flags & SensedObject::SENSE_SEEN) || time - object->m_lastSeenTime > 2.0)
            continue;
        Information* const info = informationManager->getInformation(object->m_handle);
        if (!hostile(bot, info) || info->isOfType(ITAir))
            continue;
        Known& known = book[object->m_handle];
        if (known.contact.time > object->m_lastSeenTime)
            continue;
        known.contact.handle = object->m_handle;
        known.contact.place = object->m_lastSeenPosition;
        known.contact.time = object->m_lastSeenTime;
        known.contact.soldier = info->isOfType(ITSoldier);
        known.contact.armoured = !known.contact.soldier && info->isOfType(ITGround);
        known.contact.sure = true;
        known.by = own->getPosition();
    }
    for (Book::iterator it = book.begin(); it != book.end();)
    {
        Information* const info = it->first & kFireKey ? 0 : informationManager->getInformation(it->second.contact.handle);
        if (time - it->second.contact.time > 60.0 || (!(it->first & kFireKey) && !hostile(bot, info)))
            it = book.erase(it);
        else
            ++it;
    }
}

void noteFire(Bot* bot, const Vec3& from)
{
    freshen();
    Information* const own = selfOf(bot);
    if (!own)
        return;
    const double time = now();
    Book& book = books[squadKey(bot)];
    // Someone known is there already: nothing new.
    for (Book::iterator it = book.begin(); it != book.end(); ++it)
        if (time - it->second.contact.time < 4.0 && flat(it->second.contact.place, from) < 15.0f)
            return;
    // One hears where fire comes from, not exactly: the place is rounded to a 12 m square.
    const int x = static_cast<int>(std::floor(from.x / 12.0f)), z = static_cast<int>(std::floor(from.z / 12.0f));
    Known& known = book[kFireKey | ((static_cast<unsigned int>(x) & 0x7FFFu) << 15) | (static_cast<unsigned int>(z) & 0x7FFFu)];
    known.contact.handle = kNobody;
    known.contact.place.x = x * 12.0f + 6.0f;
    known.contact.place.y = from.y;
    known.contact.place.z = z * 12.0f + 6.0f;
    known.contact.time = time;
    known.contact.sure = false;
    known.by = own->getPosition();
}

void contactsOf(Bot* bot, const Vec3& place, std::vector<Contact>& out, double age, float range, std::size_t most)
{
    freshen();
    out.clear();
    const double time = now();
    const int own = squadKey(bot);
    const float voice = tuning().Danger_voice * difficultyOf(bot->getSide()).coordination;
    for (std::map<int, Book>::const_iterator at = books.begin(); at != books.end(); ++at)
    {
        const bool squad = at->first == own;
        if (!squad && (at->first >= 100000 || at->first / 1000 != bot->getSide() || !(voice > 0.0f)))
            continue;
        for (Book::const_iterator it = at->second.begin(); it != at->second.end(); ++it)
        {
            const Contact& contact = it->second.contact;
            if (time - contact.time > age || flat(contact.place, place) > range
                || (!squad && flat(it->second.by, place) > voice))
                continue;
            bool known = false;
            for (std::size_t i = 0; i < out.size() && !known; ++i)
                if (contact.handle != kNobody && out[i].handle == contact.handle)
                {
                    known = true;
                    if (contact.time > out[i].time)
                        out[i] = contact;
                }
            if (!known)
                out.push_back(contact);
        }
    }
    struct Press
    {
        Vec3 place;
        double time;
        float of(const Contact& c) const
        {
            return flat(c.place, place) + static_cast<float>(time - c.time) * 6.0f + (c.sure ? 0.0f : 25.0f);
        }
        bool operator()(const Contact& a, const Contact& b) const
        {
            const float x = of(a), y = of(b);
            return x != y ? x < y : a.handle < b.handle;
        }
    } press = {place, time};
    std::sort(out.begin(), out.end(), press);
    if (out.size() > most)
        out.resize(most);
}

bool seesNow(Bot* bot, unsigned int handle, double within)
{
    const SensedObject* const object = handle == kNobody ? 0 : bot->getSensedObjectFromHandle(handle);
    return object && (object->m_flags & SensedObject::SENSE_SEEN) && now() - object->m_lastSeenTime <= within;
}

float nearestSeen(Bot* bot, const Vec3& place, unsigned int& handle)
{
    float best = -1.0f;
    handle = kNobody;
    const double time = now();
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        const SensedObject* const object = it->second;
        if (!object || !(object->m_flags & SensedObject::SENSE_SEEN) || time - object->m_lastSeenTime > 1.2)
            continue;
        Information* const info = informationManager->getInformation(object->m_handle);
        if (!hostile(bot, info) || !info->isOfType(ITSoldier))
            continue;
        const float away = flat(object->m_lastSeenPosition, place);
        if (best < 0.0f || away < best)
        {
            best = away;
            handle = object->m_handle;
        }
    }
    return best;
}

// ---- navigation

namespace {

// The searches under way, by who asks.
struct Search
{
    unsigned int resource = 0xFFFFFFFFu;
    ClusterNodePath path;
    Vec3 to = {0.0f, 0.0f, 0.0f};
    double since = 0.0;
};
std::map<int, Search*> searches;

int owner(int who) { return 4000 + who; }       // bots use their own ids, the debug tool 2000

} // namespace

FootNavigator::FootNavigator(Information* own)
    : m_map(own->getMobile()->getVehicleNumber()), m_unit(own->getUnit()->getEquipmentType())
{
}

bool FootNavigator::route(int who, const Vec3& from, const Vec3& to, std::vector<Vec3>& way, bool& failed)
{
    failed = false;
    IAIPathfinding* const pathfinding = IAIPathfinding::instance;
    Search*& slot = searches[who];
    if (!slot)
        slot = new Search();
    Search& search = *slot;
    const double time = now();
    const bool running = search.resource != 0xFFFFFFFFu;
    if (running && (flat(search.to, to) > 1.0f || time - search.since > 10.0 || time < search.since))
    {
        pathfinding->releaseClusterResource(search.resource, owner(who));
        search.resource = 0xFFFFFFFFu;
    }
    unsigned int startPolygon = 0xFFFFFFFFu, goalPolygon = 0xFFFFFFFFu, startIsland = 0xFFFFFFFFu, goalIsland = 0xFFFFFFFFu;
    if (!pathfinding->getPolygon(from, m_map, startPolygon, startIsland, m_unit)
        || !pathfinding->getPolygon(to, m_map, goalPolygon, goalIsland, m_unit) || startIsland != goalIsland)
    {
        if (search.resource != 0xFFFFFFFFu)
            pathfinding->releaseClusterResource(search.resource, owner(who));
        search.resource = 0xFFFFFFFFu;
        failed = true;
        return false;
    }
    if (search.resource == 0xFFFFFFFFu)
    {
        if (!pathfinding->acquireClusterResource(search.resource, owner(who)))
            return false;                       // all searches are taken; later
        search.path = ClusterNodePath();
        search.to = to;
        search.since = time;
    }
    const int state = pathfinding->clusterSearch(static_cast<int>(search.resource), m_map, startIsland, startPolygon, from,
                                                 goalPolygon, to, m_unit, &search.path);
    if (state == 1)
        return false;
    if (state == 2 && search.path.m_nodes.empty())      // found at once: the path comes with the next call
        pathfinding->clusterSearch(static_cast<int>(search.resource), m_map, startIsland, startPolygon, from, goalPolygon,
                                   to, m_unit, &search.path);
    pathfinding->releaseClusterResource(search.resource, owner(who));
    search.resource = 0xFFFFFFFFu;
    if (state != 2)
    {
        failed = true;
        return false;
    }
    way.clear();
    way.push_back(from);
    for (unsigned int i = 0; i < search.path.m_nodes.size(); ++i)
    {
        Vec3 point = {0.0f, 0.0f, 0.0f};
        unsigned int polygon = 0;
        if (search.path.getPoint(point, polygon, i) && flat(point, way.back()) > 1.0f)
            way.push_back(point);
    }
    if (flat(way.back(), to) > 0.5f)
        way.push_back(to);
    return true;
}

bool FootNavigator::straight(const Vec3& from, const Vec3& to, Vec3& end)
{
    unsigned int polygon = 0xFFFFFFFFu;
    end = from;
    const bool through =
        IAIPathfinding::instance->trace(m_map, from, to, end, polygon, m_unit, -1, 0.0f, 0, 0);
    if (through)
        end = to;
    return through;
}

bool FootNavigator::stands(const Vec3& at)
{
    return IAIPathfinding::instance->isValidPosition(m_map, m_unit, at, false);
}

bool FootNavigator::reaches(const Vec3& from, const Vec3& to)
{
    unsigned int polygon = 0xFFFFFFFFu, here = 0xFFFFFFFFu, there = 0xFFFFFFFFu;
    return IAIPathfinding::instance->getPolygon(to, m_map, polygon, there, m_unit)
           && (!IAIPathfinding::instance->getPolygon(from, m_map, polygon, here, m_unit) || here == there);
}

bool FootNavigator::settle(const Vec3& from, Vec3& at)
{
    if (reaches(from, at))
        return true;
    static const float rings[] = {0.7f, 1.5f, 2.5f, 4.0f, 6.0f};
    for (std::size_t r = 0; r < sizeof(rings) / sizeof(rings[0]); ++r)
        for (int i = 0; i < 8; ++i)
        {
            const float angle = i * 0.78539816f;
            const Vec3 near = {at.x + std::cos(angle) * rings[r], at.y, at.z + std::sin(angle) * rings[r]};
            if (reaches(from, near))
            {
                at = near;
                return true;
            }
        }
    return false;
}

float FootNavigator::ground(float x, float z, float near)
{
    // The mesh is coarse: the height comes from the terrain, or from what lies on it.
    const float terrain =
        static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(x, z);
    Vec3 from = {x, near + 1.2f, z}, to = {x, near - 3.0f, z}, hit = {x, near, z};
    std::vector<IAIObject*> none;
    IgnoreListPredicate predicate(none);
    if (static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)
            ->collideLineWithWorld(from, to, &predicate, &hit))
        return hit.y;
    return std::fabs(terrain - near) < 6.0f ? terrain : near;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
