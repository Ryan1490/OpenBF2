// [CHOSEN, not recovered] docs/bot-brain.md

#include "BrainWorld.h"

#include <algorithm>
#include <map>

#include "BrainSettings.h"
#include "CommanderBrain.h"
#include "EarBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIBotActionPlan/BAPActionInline.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/IgnoreListPredicate.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/AIPathfindingSearchTypes.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"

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

Vec3 standsAt(Information* info) { return above(info->getPosition(), info->isOfType(ITSoldier) ? -kOrigin : 0.0f); }

bool isOnFoot(Information* info)
{
    return info && info->isOfType(ITSoldier) && info->getPhysical() && !info->getPhysical()->getManDown()
           && info->getPhysical()->getHealth() > 0.0f && info->getSoldierPose() != SPSwimming;
}

bool swims(Information* info)
{
    return info && info->isOfType(ITSoldier) && info->getPhysical() && !info->getPhysical()->getManDown()
           && info->getPhysical()->getHealth() > 0.0f && info->getSoldierPose() == SPSwimming;
}

bool isWet(const Vec3& at, float deep)
{
    const IAITerrain* const terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    const float level = terrain->getWaterLevel(at.x, at.z);
    // Where nobody can stand the mesh lies on the surface. getTerrainAltitude would be the water there, not the ground.
    return level > at.y + deep || (level > at.y - 0.2f && level > terrain->getHeight(at.x, at.z) + deep);
}

bool isLand(const Vec3& at)
{
    const IAITerrain* const terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    return terrain->getHeight(at.x, at.z) > terrain->getWaterLevel(at.x, at.z) - kWades;
}

bool isFree(BotMain* bot, Information* own)
{
    IAIPlayer* const player = bot->getPlayer();
    return (isOnFoot(own) || swims(own)) && own->getArmament() && own->getMobile() && own->getControlInfo() && own->getUnit() && player
           && !bot->isAutoController() && !bot->isDead() && !bot->getManDown() && !bot->isJustSpawned()
           && !player->isClimbingLadder() && !player->isParachuting() && !player->hangsOn();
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
    return leader && !leader->isBot() && !isLeaderAway(bot->getSide(), squad->getSquadId() + 1);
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
const int kHeavy = 2;                           // CombatStrengthType

// What a seat's weapons are worth against men: 60 for a tank or a carrier, 10 for a machine gun, 0 without a weapon.
float gunsOf(Information* info)
{
    IPIUnit* const unit = info->getUnit();
    return unit && unit->getBattleStrengths() ? unit->getBattleStrengths()[0] : 0.0f;
}

void freshen()
{
    const double time = now();
    if (time < lastTime - 1.0)
        books.clear();                          // the next map
    lastTime = time;
}

bool hostile(Bot* bot, Information* info)
{
    return info && info->getSide() != 0 && info->getSide() != bot->getSide() && !isGone(info)
           && (info->isOfType(ITSoldier) || (info->getUnit() && info->getUnit()->isOccupied()));
}

} // namespace

bool isGone(Information* info)
{
    IAIObject* const object = info ? info->getAIObject() : 0;
    IAIObjectPhysical* const physical = object ? object->getPhysical() : 0;
    return !physical || physical->getManDown() || !(physical->getHealth() > 0.0f);
}

// Shells do nothing to him in there: a roof, and walls on five sides of eight. Under a lean-to they are killed from the side.
bool isShelter(const Vec3& at)
{
    if (clearLine(above(at, 1.8f), above(at, 10.0f)))
        return false;
    int walls = 0;
    const Vec3 from = above(at, 1.3f);
    for (int i = 0; i < 8 && walls < 5 && walls + 8 - i >= 5; ++i)
    {
        const Vec3 to = {from.x + std::cos(i * 0.7853982f) * 9.0f, from.y, from.z + std::sin(i * 0.7853982f) * 9.0f};
        walls += clearLine(from, to) ? 0 : 1;
    }
    return walls >= 5;
}

void teamContacts(int side, double age, std::vector<Contact>& out)
{
    freshen();
    const double time = now();
    out.clear();
    std::map<unsigned int, std::size_t> place;
    for (std::map<int, Book>::const_iterator book = books.begin(); book != books.end(); ++book)
    {
        if (book->first >= 100000 || book->first / 1000 != side)
            continue;
        for (Book::const_iterator it = book->second.begin(); it != book->second.end(); ++it)
        {
            const Contact& contact = it->second.contact;
            if (time - contact.time > age || (contact.handle == kNobody && !contact.sure && !(it->first & kFireKey)))
                continue;
            const std::map<unsigned int, std::size_t>::const_iterator known = place.find(it->first);
            if (known == place.end())
            {
                place[it->first] = out.size();
                out.push_back(contact);
            }
            else if (out[known->second].time < contact.time)
                out[known->second] = contact;
        }
    }
}

void nobodyThere(Bot* bot, const Vec3& place, float within, double before)
{
    freshen();
    const int own = squadKey(bot), side = bot->getSide();
    for (std::map<int, Book>::iterator book = books.begin(); book != books.end(); ++book)
        if (book->first == own || (book->first < 100000 && book->first / 1000 == side))     // of a man on his own nobody knows whose he is
            for (Book::iterator it = book->second.begin(); it != book->second.end(); ++it)
                if (it->second.contact.soldier && it->second.contact.time <= before && flat(it->second.contact.place, place) < within)
                    it->second.contact.time = -1000.0;
}

void tellSquad(int key, const Vec3& at, bool soldier)
{
    freshen();
    const double time = now();
    Book& book = books[key];
    for (Book::iterator it = book.begin(); it != book.end(); ++it)
        if (it->second.contact.sure && time - it->second.contact.time < 4.0 && flat(it->second.contact.place, at) < 15.0f)
            return;
    // A point on the map, not a face: rounded as what one hears.
    const int x = static_cast<int>(std::floor(at.x / 8.0f)), z = static_cast<int>(std::floor(at.z / 8.0f));
    Known& known = book[kFireKey | ((static_cast<unsigned int>(x) & 0x7FFFu) << 15) | (static_cast<unsigned int>(z) & 0x7FFFu)];
    known.contact.handle = kNobody;
    known.contact.place.x = x * 8.0f + 4.0f;
    known.contact.place.y = soldier ? at.y - kOrigin : at.y;
    known.contact.place.z = z * 8.0f + 4.0f;
    known.contact.time = time;
    known.contact.soldier = soldier;
    known.contact.armoured = false;
    known.contact.sure = false;
    known.by = at;
}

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
        const bool soldier = info->isOfType(ITSoldier);
        if (!soldier && !(gunsOf(info) > 0.0f))
            continue;                           // a car without a gunner threatens nobody
        Known& known = book[object->m_handle];
        if (known.contact.time > object->m_lastSeenTime)
            continue;
        known.contact.handle = object->m_handle;
        known.contact.soldier = soldier;
        known.contact.place = above(object->m_lastSeenPosition, known.contact.soldier ? -kOrigin : 0.0f);
        known.contact.time = object->m_lastSeenTime;
        known.contact.armoured = !soldier && info->getPhysical()->getStrengthType() == kHeavy && !info->isOfType(ITFixed);
        known.contact.sure = true;
        known.contact.fell = false;
        known.by = own->getPosition();
    }
    for (Book::iterator it = book.begin(); it != book.end();)
    {
        Contact& contact = it->second.contact;
        if (contact.handle != kNobody && !hostile(bot, informationManager->getInformation(contact.handle)))
        {
            // Dead: where he came from others may come from. Nothing comes out of a wreck.
            contact.sure = false;
            contact.fell = true;
            if (!contact.soldier)
                contact.time = -1000.0;
            contact.handle = kNobody;
        }
        if (time - contact.time > 60.0)
            it = book.erase(it);
        else
            ++it;
    }
}

void noteFire(Bot* bot, const Vec3& shooter, bool heard)
{
    freshen();
    Information* const own = selfOf(bot);
    if (!own)
        return;
    const double time = now();
    Book& book = books[squadKey(bot)];
    const unsigned int who = static_cast<unsigned int>(std::floor(shooter.x / 8.0f)) * 31u + static_cast<unsigned int>(std::floor(shooter.z / 8.0f));
    earStats(bot->getSide()).quiet += heard ? 0 : 1;
    const Vec3 from = heard ? shooter : whence(own->getPosition(), shooter, bot->getBotId(), who, static_cast<unsigned int>(time / 6.0));
    // Someone known is there already: nothing new.
    for (Book::iterator it = book.begin(); it != book.end(); ++it)
        if (time - it->second.contact.time < 4.0 && flat(it->second.contact.place, from) < 15.0f)
            return;
    // One hears where fire comes from, not exactly: the place is rounded to a 12 m square.
    const int x = static_cast<int>(std::floor(from.x / 12.0f)), z = static_cast<int>(std::floor(from.z / 12.0f));
    Known& known = book[kFireKey | ((static_cast<unsigned int>(x) & 0x7FFFu) << 15) | (static_cast<unsigned int>(z) & 0x7FFFu)];
    known.contact.handle = kNobody;
    known.contact.place.x = x * 12.0f + 6.0f;
    known.contact.place.y = from.y - kOrigin;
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
                || (!squad && flat(it->second.by, place) > voice)
                || (contact.handle != kNobody && isGone(informationManager->getInformation(contact.handle))))
                continue;
            bool known = false;
            for (std::size_t i = 0; i < out.size() && !known; ++i)
                if (out[i].handle == contact.handle
                    && (contact.handle != kNobody || flat(out[i].place, contact.place) < 4.0f))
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
            return flat(c.place, place) * (c.armoured ? 0.5f : 1.0f) + static_cast<float>(time - c.time) * 6.0f
                   + (c.sure ? 0.0f : 25.0f);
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

float reachOfAnswer(Information* own, int strengthType)
{
    IPIArmament* const armament = own->getArmament();
    float best = 0.0f, reach = 0.0f;
    for (std::size_t i = 0; armament && i < armament->getWeapons().size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(static_cast<int>(i)));
        if (!weapon || weapon->getWeaponType() != 0 || weapon->getIsThrown() || weapon->getAmmo() == 0 || !(weapon->getStrength(strengthType) > best))
            continue;
        best = static_cast<float>(weapon->getStrength(strengthType));
        reach = weapon->getMaxRange();
    }
    return reach;
}

bool gunPoints(Information* vehicle, Vec2& way)
{
    IPIArmament* const armament = isGone(vehicle) ? 0 : vehicle->getArmament();
    WeaponInfo* const gun = !armament || armament->getWeapons().empty() ? 0 : WeaponInfoManager::m_instance->getInformation(armament->getWeapon(0));
    if (!gun)
        return false;
    const Mat4& points = gun->getAbsoluteTransformation();
    way.x = points.m[8];
    way.y = points.m[10];
    return way.x * way.x + way.y * way.y > 0.01f;
}

bool aimsAt(Information* vehicle, const Vec3& at, float degrees)
{
    if (isGone(vehicle))
        return false;
    IPIArmament* const armament = vehicle->getArmament();
    WeaponInfo* const gun = !armament || armament->getWeapons().empty()
                                ? 0 : WeaponInfoManager::m_instance->getInformation(armament->getWeapon(0));
    if (!gun)
        return true;
    const Mat4& points = gun->getAbsoluteTransformation();
    const float x = at.x - points.m[12], z = at.z - points.m[14];
    const float away = std::sqrt(x * x + z * z), ahead = std::sqrt(points.m[8] * points.m[8] + points.m[10] * points.m[10]);
    if (away < 0.1f || ahead < 0.1f)
        return true;
    return (points.m[8] * x + points.m[10] * z) / (away * ahead) > std::cos(degrees * kPi / 180.0f);
}

float answerTo(Information* own, int strengthType)
{
    IPIArmament* const armament = own->getArmament();
    float best = 0.0f;
    for (std::size_t i = 0; armament && i < armament->getWeapons().size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(static_cast<int>(i)));
        if (weapon && weapon->getWeaponType() == 0 && !weapon->getIsThrown() && weapon->getAmmo() != 0)
            best = std::max(best, static_cast<float>(weapon->getStrength(strengthType)));
    }
    return best;
}

bool seesNow(Bot* bot, unsigned int handle, double within)
{
    const SensedObject* const object = handle == kNobody ? 0 : bot->getSensedObjectFromHandle(handle);
    return object && (object->m_flags & SensedObject::SENSE_SEEN) && now() - object->m_lastSeenTime <= within;
}

bool seesAnEnemy(Bot* bot)
{
    const double time = now();
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
        if (it->second && (it->second->m_flags & SensedObject::SENSE_SEEN) && time - it->second->m_lastSeenTime < 1.2
            && hostile(bot, informationManager->getInformation(it->second->m_handle)))
            return true;
    return false;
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
    double since = 0.0, asked = 0.0;
};
std::map<int, Search> searches;

int owner(int who) { return 4000 + who; }       // bots use their own ids, the debug tool 2000

void letGo(Search& search, int who)
{
    if (search.resource != 0xFFFFFFFFu && IAIPathfinding::instance)
        IAIPathfinding::instance->releaseClusterResource(search.resource, owner(who));
    search.resource = 0xFFFFFFFFu;
}

} // namespace

void forgetWorld()
{
    books.clear();
    for (std::map<int, Search>::iterator it = searches.begin(); it != searches.end(); ++it)
        letGo(it->second, it->first);
    searches.clear();
}

void tidyWorld()
{
    const double time = now();
    for (std::map<int, Search>::iterator it = searches.begin(); it != searches.end(); ++it)
        if (time - it->second.asked > 1.5 || time < it->second.asked)
            letGo(it->second, it->first);
}

FootNavigator::FootNavigator(Information* own)
    : m_mobile(own->getMobile()), m_map(own->getMobile()->getVehicleNumber()), m_unit(own->getUnit()->getEquipmentType()),
      m_ours(MeshNavigator::serves())
{
}

float metresTo(const Vec3& a, const Vec3& b)
{
    const float up = std::fabs(a.y - b.y);
    return flat(a, b) + (up > 1.5f && MeshNavigator::serves() ? 2.0f * up : 0.0f);
}

// Where he stands, the engine keeps for his own navigation, and it knows the floor he is on; any other place is looked up.
bool FootNavigator::locate(const Vec3& at, unsigned int& polygon, unsigned int& island, Vec3& on)
{
    const IPIMobile::ValidPos& last = m_mobile->getLastValidInfantryPos();
    if (last.polygon != 0xFFFFFFFFu && last.island != 0xFFFFFFFFu && flat(last.position, at) < 4.0f
        && std::fabs(last.position.y - kOrigin - at.y) < 3.0f)
    {
        polygon = last.polygon;
        island = last.island;
        on = last.position;
        return true;
    }
    on = at;
    return IAIPathfinding::instance->getPolygon(at, m_map, polygon, island, m_unit);
}

bool FootNavigator::route(int who, const Vec3& from, const Vec3& to, std::vector<Vec3>& way, bool& failed)
{
    if (m_ours)
        return m_mesh.route(who, from, to, way, failed);
    failed = false;
    IAIPathfinding* const pathfinding = IAIPathfinding::instance;
    Search& search = searches[who];
    const double time = now();
    search.asked = time;
    if (flat(search.to, to) > 1.0f || time - search.since > 10.0 || time < search.since)
        letGo(search, who);
    unsigned int startPolygon = 0xFFFFFFFFu, goalPolygon = 0xFFFFFFFFu, startIsland = 0xFFFFFFFFu;
    Vec3 start = from;
    if (!locate(from, startPolygon, startIsland, start)
        || !pathfinding->getPolygonFromIsland(to, m_map, goalPolygon, startIsland, m_unit))
    {
        letGo(search, who);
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
    const int state = pathfinding->clusterSearch(static_cast<int>(search.resource), m_map, startIsland, startPolygon, start,
                                                 goalPolygon, to, m_unit, &search.path);
    if (state == 1)
        return false;
    if (state == 2 && search.path.m_nodes.empty())      // found at once: the path comes with the next call
        pathfinding->clusterSearch(static_cast<int>(search.resource), m_map, startIsland, startPolygon, start, goalPolygon,
                                   to, m_unit, &search.path);
    letGo(search, who);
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
    if (m_ours)
        return m_mesh.straight(from, to, end);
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
    if (m_ours)
        return m_mesh.stands(at);
    return IAIPathfinding::instance->isValidPosition(m_map, m_unit, at, false);
}

bool FootNavigator::reaches(const Vec3& from, const Vec3& to)
{
    if (m_ours)
        return m_mesh.reaches(from, to);
    unsigned int here = 0xFFFFFFFFu, island = 0xFFFFFFFFu;
    unsigned int there = 0xFFFFFFFFu;       // left as it is when nothing is found
    Vec3 on = from;
    return locate(from, here, island, on)
               ? IAIPathfinding::instance->getPolygonFromIsland(to, m_map, there, island, m_unit)
               : IAIPathfinding::instance->getPolygon(to, m_map, there, island, m_unit);
}

bool FootNavigator::settle(const Vec3& from, Vec3& at)
{
    if (m_ours)
        return m_mesh.settle(from, at);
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
    if (m_ours)
        near = m_mesh.ground(x, z, near);
    // The mesh is coarse: the height comes from the terrain, or from what lies on it.
    const float terrain =
        static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(x, z);
    Vec3 from = {x, near + 1.2f, z}, to = {x, near - 3.0f, z}, hit = {x, near, z};
    std::vector<IAIObject*> none;
    IgnoreListPredicate predicate(none);
    if (static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)
            ->collideLineWithWorld(from, to, &predicate, &hit))
        return m_ours && terrain < from.y ? std::max(hit.y, terrain) : hit.y;       // not the rock buried under his feet
    return std::fabs(terrain - near) < 6.0f ? terrain : near;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
