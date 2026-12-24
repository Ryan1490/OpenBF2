// [CHOSEN, not recovered] docs/command-assets.md. See Landings.h.

#include "Landings.h"

#include "AssetEngine.h"
#include "CommandDesk.h"
#include "CommandServer.h"
#include "DropPlan.h"
#include "../GameLogic/SpawnSystem/SpawnGroup.h"
#include "../GameLogic/SpawnSystem/SpawnManager.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../GameLogic/GameLogic.h"
#include "../Main/Game.h"
#include "../Objects/ControlPointTemplate.h"
#include "../Objects/GenericFireArmTemplate.h"
#include "../Objects/Game/KitTemplate.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IItemTemplate.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ISoldier.h"
#include "../Objects/SpawnPoint.h"
#include "../Objects/SpawnPointTemplate.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Math/Mat4.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <string>

namespace dice {
namespace hfe {

extern IBase* spawnManager;
namespace world { extern IBase* heightmapCluster; }

namespace command {

namespace {

const int kChute = 9;                               // the item with which every kit of the game opens its parachute
const double kCord = 0.6;                           // seconds after the jump it is opened for him, as soon as he falls fast enough (SpawnObjectFireComp::isSelectable)
const float kStands = 1.02f;                        // of a soldier over the ground: SpawnPointTemplate has the same

struct Landing
{
    int    team = 0, squad = 0, group = 0, places = 0, used = 0;
    Vec3   at = { 0.0f, 0.0f, 0.0f };
    float  radius = 0.0f, height = 0.0f, glide = 0.0f, way = 0.0f;      // height 0: on the ground
    double until = 0.0;
    std::vector<Vec3> spots;                        // where each of them comes down
    WeakPtr<world::IObject> point;                  // what makes the group one that somebody can choose
};

struct Jumper                                       // until he stands on his feet
{
    int    player = -1;
    float  way = 0.0f;
    double since = 0.0;
    Vec3   spot = { 0.0f, 0.0f, 0.0f }, opened = { 0.0f, 0.0f, 0.0f }, last = { 0.0f, 0.0f, 0.0f };
    double openedAt = 0.0, downAt = 0.0;
    bool   hangs = false;
};

std::vector<Landing> s_landings;
std::vector<Jumper> s_jumpers;
int s_rule = -1;

bool isTeam(int team) { return team == 1 || team == 2; }
double now() { return g_system ? g_system->getExactTime() : 0.0; }
bool serverSide() { return gameLogic && gameLogic->isServer(); }
SpawnManager* groups() { return static_cast<SpawnManager*>(spawnManager); }
bool tells()
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    return s_tells;
}

void heightsAt(float x, float z, float& ground, float& water)
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    ground = land ? static_cast<float>(land->getHeightInWorldCoords(x, z)) : 0.0f;
    water = land ? static_cast<float>(land->getWaterLevelInWorldCoords(x, z)) : 0.0f;
}
float landAt(float x, float z)
{
    float ground = 0.0f, water = 0.0f;
    heightsAt(x, z, ground, water);
    return (std::max)(ground, water);
}

bool isBarred(const Vec3& from, const Vec3& to, Vec3* where = 0)
{
    world::IObject* hit = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    const bool barred = checkIfRayHitAnyObjectOrGround(from, to, 0, hit, true, false, true, &point);
    if (barred && where)
        *where = point;
    return barred;
}

// Likewise, or what stands on it.
float topAt(float x, float z)
{
    const float land = landAt(x, z);
    world::IObject* hit = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    const Vec3 from = { x, land + 500.0f, z }, to = { x, land, z };
    return checkIfRayHitAnyObjectOrGround(from, to, 0, hit, false, false, true, &point) && point.y > land ? point.y : land;
}

// Nothing stands where he falls, nor on the way that the parachute then carries him. `wide`: what it takes on either side, and over his feet.
bool isFree(const drop::Jump& jump, const Vec3& spot, bool wide)
{
    const float turn = jump.way * 0.017453293f, right = std::cos(turn), back = -std::sin(turn);
    const float high = landAt(spot.x, spot.z) + jump.height;
    const float aside[4] = { 0.0f, 3.0f, -3.0f, 0.0f }, over[4] = { 0.0f, 0.0f, 0.0f, 6.0f };
    const Vec3 begins = { jump.x, high + 1.0f, jump.z }, opens = { jump.x, high - drop::kFree, jump.z };
    if (isBarred(begins, opens))
        return false;
    for (int i = 0; i < (wide ? 4 : 1); ++i)
    {
        const float x = aside[i] * right, z = aside[i] * back;
        const Vec3 from = { opens.x + x, opens.y + over[i], opens.z + z }, to = { spot.x + x, landAt(spot.x, spot.z) + 4.0f + over[i], spot.z + z };
        if (isBarred(from, to))
            return false;
    }
    return true;
}

world::IObject* bodyOf(world::IPlayer& player)
{
    world::IObject* const body = player.getIsAlive() ? player.getVehicle() : 0;
    return body ? world::getRootParent(body) : 0;
}

bool isEnemyWithin(int team, const Vec3& at, float metres)
{
    const std::list<world::IPlayer*>& enemies = world::playerManager->getPlayers(3 - team);
    for (std::list<world::IPlayer*>::const_iterator it = enemies.begin(); metres > 0.0f && it != enemies.end(); ++it)
    {
        world::IObject* const body = (*it)->getIsManDown() ? 0 : bodyOf(**it);
        if (!body)
            continue;
        const Vec3 there = body->getAbsolutePosition();
        if (std::hypot(there.x - at.x, there.z - at.z) < metres)
            return true;
    }
    return false;
}

// Degrees, clockwise from north: they come from where their side has its base, or its flags.
float wayFromHome(int team, const Vec3& at)
{
    Vec3 home = { 0.0f, 0.0f, 0.0f };
    int count = 0;
    bool base = false;
    const std::map<unsigned int, world::IObject*>* const all = gameLogic->getControlPointMap();
    for (std::map<unsigned int, world::IObject*>::const_iterator it = all ? all->begin() : std::map<unsigned int, world::IObject*>::const_iterator(); all && it != all->end(); ++it)
    {
        world::IControlPoint* const flag = it->second ? static_cast<world::IControlPoint*>(it->second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!flag || flag->getTeam() != team)
            continue;
        const bool safe = static_cast<const world::ControlPointTemplate*>(it->second->getTemplate())->getUnableToChangeTeam();
        if (base && !safe)
            continue;
        if (safe && !base)
        {
            base = true;
            count = 0;
            home.x = home.z = 0.0f;
        }
        const Vec3 there = it->second->getAbsolutePosition();
        home.x += there.x;
        home.z += there.z;
        ++count;
    }
    if (count)
    {
        home.x /= static_cast<float>(count);
        home.z /= static_cast<float>(count);
    }
    const float x = at.x - home.x, z = at.z - home.z;
    return std::hypot(x, z) > 1.0f ? std::atan2(x, z) * 57.295776f : 0.0f;
}

// One of our own: that of the squad leaders is what a mod has made of it, and Forgotten Hope 2 keeps men out of it. It is on the server alone; the group is what others see.
world::IObject* newPoint(const Vec3& at)
{
    static const std::string s_name = "openbf2_landing";
    world::ObjectTemplateManager* const all = static_cast<world::ObjectTemplateManager*>(world::objectTemplateManager);
    world::IObjectTemplate* made = all ? all->getTemplate(s_name) : 0;
    if (all && !made)
    {
        world::IObjectTemplate* const active = all->getActiveObjectTemplate();
        const world::ObjectTemplateManager::OfItsOwn numbers;       // those of the others stay what they are on every computer
        made = all->createTemplate(CID_SpawnPointTemplate, s_name);
        if (made)
            static_cast<SpawnPointTemplate*>(made)->setAllowSpawnCloseToVehicle(true);
        all->setActiveObjectTemplate(active);
    }
    world::IObject* const point = made ? made->createObject() : 0;
    if (!point)
        return 0;
    static_cast<SpawnPoint*>(point)->world::Object::init();         // its own puts it into the group of a flag
    point->setAbsolutePosition(at);
    return point;
}

void close(Landing& one, const char* why)
{
    if (tells())
        std::fprintf(stderr, "Command landings: side %d, squad %d: the one at %.0f/%.0f is over, %s; %d of %d have come\n", one.team, one.squad, one.at.x, one.at.z, why, one.used, one.places);
    world::IObject* const point = one.point.get();
    if (!point || !groups())
        return;                                     // it has gone with its level, and the group as well
    groups()->remove(getSpawnPoint(point));
    groups()->removeGroup(one.group);
    game->destroyObject(point);
}

Landing* of(int group)
{
    for (Landing& one : s_landings)
        if (one.group == group && one.point.get())
            return &one;
    return 0;
}

bool isOpen(const Landing& one) { return one.used < one.places && now() < one.until; }

// What he comes with has one: an item of the ninth place that puts a parachute over whoever takes it.
bool hasChute(world::IPlayer& player)
{
    world::IObjectTemplate* const one = gameLogic->getKitTemplate(player.getTeam(), player.getKit());
    world::KitTemplate* const kit = one ? static_cast<world::KitTemplate*>(one->queryImplementation(world::CID_KitTemplate)) : 0;
    const std::vector<world::IObjectTemplate*>* const items = kit ? kit->getUnlockItems(0) : 0;
    for (std::size_t i = 0; items && i < items->size(); ++i)
    {
        world::IObjectTemplate* const made = (*items)[i];
        world::IItemTemplate* const item = made ? static_cast<world::IItemTemplate*>(made->queryInterface(world::IID_IItemTemplate)) : 0;
        if (!item || item->getItemIndex() != kChute)
            continue;
        world::GenericFireArmTemplate* const opens = static_cast<world::GenericFireArmTemplate*>(made->queryImplementation(world::CID_GenericFireArmTemplate));
        world::IObjectTemplate* const chute = opens ? opens->getProjectileTemplate() : 0;
        if (chute && chute->getClassID() == world::CID_ParachuteTemplate)
            return true;
    }
    return false;
}

// As if he had pressed its key: Soldier refuses as long as he does not fall fast enough, or something is in the way.
void pullCord(world::IObject* own)
{
    world::ISoldier* const face = static_cast<world::ISoldier*>(own->queryInterface(world::IID_ISoldier));
    world::Soldier* const soldier = face ? static_cast<world::Soldier*>(face) : 0;
    if (world::IObject* const chute = soldier ? soldier->getWeaponFromIndex(kChute) : 0)
        soldier->setActiveWeapon(chute, 0);
}

// A bot looks about him while he falls, and nobody steers his parachute, which goes where he has looked as it opened: so it is turned to where he is wanted.
void turn(world::IObject* chute, float way)
{
    const Vec3 at = chute->getAbsolutePosition();
    Mat4 stands = Mat4::getIdentity();
    setRotateYDeg(stands, way);
    stands.m[12] = at.x;
    stands.m[13] = at.y;
    stands.m[14] = at.z;
    chute->setAbsoluteTransformation(stands);
}

void followJumpers(double time)
{
    for (std::size_t i = 0; i < s_jumpers.size();)
    {
        Jumper& one = s_jumpers[i];
        world::IPlayer* const player = world::playerManager->getPlayerFromId(one.player);
        world::IObject* const own = player && player->getIsAlive() ? player->getDefaultVehicle() : 0;
        world::IObject* const rides = own ? player->getVehicle() : 0;
        bool over = !own || !rides || time < one.since || time - one.since > 180.0;
        if (one.downAt > 0.0)                       // he is down: whether he has come to harm is known a moment later
        {
            over = over || time - one.downAt > 1.5;
            if (over && tells())
            {
                const float down = (std::max)(1.0f, one.opened.y - one.last.y), ahead = std::hypot(one.last.x - one.opened.x, one.last.z - one.opened.z);
                world::IArmorGLComp* const body = own ? static_cast<world::IArmorGLComp*>(own->getArmorComponent()) : 0;
                std::fprintf(stderr, "Command landings: %s is down after %.0f s, %.0f metres from his place, with %.0f of his health; %.2f ahead for each metre down, %.1f metres down a second\n",
                             player ? player->getName().c_str() : "somebody", one.downAt - one.since, std::hypot(one.last.x - one.spot.x, one.last.z - one.spot.z), body ? body->getHitPoints() : 0.0f,
                             ahead / down, down / (std::max)(0.1, one.downAt - one.openedAt));
            }
        }
        else if (!over && rides != own)
        {
            one.last = rides->getAbsolutePosition();
            if (!one.hangs)
            {
                one.hangs = true;
                one.opened = one.last;
                one.openedAt = time;
                if (player->getIsAIPlayer())
                    turn(rides, one.way);
            }
        }
        else if (!over && one.hangs)
            one.downAt = time;
        else if (!over && time - one.since > kCord)
        {
            over = time - one.since > 15.0;         // he stands somewhere
            if (!over)
                pullCord(own);
        }
        if (over)
            s_jumpers.erase(s_jumpers.begin() + i);
        else
            ++i;
    }
}

} // anonymous namespace

const char* openLanding(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int squad)
{
    if (!serverSide() || !isTeam(team) || !groups() || !world::playerManager)
        return "none";
    if (isEnemyWithin(team, at, valueOf(sheet, notches, "clear", 80.0f)))
        return "enemies";
    Landing one;
    one.team = team;
    one.squad = squad > 0 && wordOf(sheet, notches, "who", "squad") == "squad" ? squad : 0;
    one.places = (std::max)(1, (std::min)(64, static_cast<int>(valueOf(sheet, notches, "places", 6.0f) + 0.5f)));
    one.at = Vec3{ at.x, landAt(at.x, at.z), at.z };
    one.radius = valueOf(sheet, notches, "radius", 25.0f);
    one.height = valueOf(sheet, notches, "height", 200.0f);
    one.glide = valueOf(sheet, notches, "glide", drop::kGlide);
    one.way = wayFromHome(team, at);
    if (one.height > 0.0f)
    {
        one.height = (std::max)(one.height, drop::kLowest);
        drop::Jump way;
        const auto comesIn = [&](const drop::Jump& jump) { return isFree(jump, one.at, true); };
        const auto stays = [&](const drop::Jump& jump) { return isInside(Vec3{ jump.x, 0.0f, jump.z }) && comesIn(jump); };       // nobody jumps from beyond the map, if he can help it
        if (!drop::plan(at.x, at.z, one.height, one.glide, one.way, stays, way) && !drop::plan(at.x, at.z, one.height, one.glide, one.way, comesIn, way))
            return "sky";
        one.height = way.height;
        one.way = way.way;
    }
    // Four times as many as are wanted, all over the circle: on dry and open ground first, else wherever somebody can stand.
    const unsigned int lot = static_cast<unsigned int>(WorldPref::getTickCount()) * 7919u + static_cast<unsigned int>(team);
    const int most = one.places * 4;
    for (int turn = 0; turn < 2 && one.spots.empty(); ++turn)
        for (int i = 0; i < most && static_cast<int>(one.spots.size()) < one.places; ++i)
        {
            float x = 0.0f, z = 0.0f, ground = 0.0f, water = 0.0f;
            spread((i * 4 + i / one.places) % most, most, one.radius, lot, x, z);
            const Vec3 spot = { at.x + x, 0.0f, at.z + z };
            heightsAt(spot.x, spot.z, ground, water);
            if (!isInside(spot) || (!turn && (water > ground + 0.6f || topAt(spot.x, spot.z) > ground + 0.6f))
                || (one.height > 0.0f && !isFree(drop::jumpTo(spot.x, spot.z, one.height, one.glide, one.way), spot, false)))
                continue;
            one.spots.push_back(spot);
        }
    if (one.spots.empty())
        return "sky";
    one.until = now() + valueOf(sheet, notches, "duration", 45.0f);

    world::IObject* const point = newPoint(one.at);
    if (!point)
        return "object";
    one.group = groups()->createDynamicSpawnGroup();
    ISpawnGroup* const group = one.group > 0 ? groups()->getSpawnGroup(one.group) : 0;
    if (!group)                                     // the game has no more than 64 of those that come and go
    {
        game->destroyObject(point);
        return "object";
    }
    group->setTeam(team);
    group->setSquad(one.squad ? one.squad : -1);
    groups()->addSpawnPoint(getSpawnPoint(point), one.group);
    one.point = point->getWeakPtr();
    s_landings.push_back(one);
    if (tells())
        std::fprintf(stderr, "Command landings: side %d, squad %d: %d men at %.0f/%.0f from %.0f metres, on the way %.0f, %d places, group %d\n", team, one.squad, one.places, at.x, at.z,
                     one.height, one.way, static_cast<int>(one.spots.size()), one.group);
    // A bot who waits has made up his mind already: he thinks again.
    const std::list<world::IPlayer*>& mates = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = mates.begin(); it != mates.end(); ++it)
        if ((*it)->getIsAIPlayer() && !(*it)->getIsAlive() && (*it)->getSpawnGroup() > 0 && (!one.squad || (*it)->getSquadId() == one.squad))
            (*it)->setSpawnGroup(0);
    return 0;
}

void followLandings(double time)
{
    for (std::size_t i = 0; i < s_landings.size();)
    {
        Landing& one = s_landings[i];
        const char* const why = !one.point.get() ? "its level has gone" : one.used >= one.places ? "all have come" : time >= one.until ? "its time is up" : 0;
        if (why)
        {
            close(one, why);
            s_landings.erase(s_landings.begin() + i);
        }
        else
            ++i;
    }
    if (!s_jumpers.empty() && world::playerManager)
        followJumpers(time);
}

void landingsAnew()
{
    for (Landing& one : s_landings)
        close(one, "another round");
    s_landings.clear();
    s_jumpers.clear();
}

Entrance entranceOf(world::IPlayer& player, Vec3& at, Vec3& turned)
{
    if (s_landings.empty())
        return EntersAsEver;
    const Landing* const one = of(player.getSpawnGroup());
    if (!one || one->team != player.getTeam() || (one->squad > 0 && one->squad != player.getSquadId()))
        return EntersAsEver;                        // the game says no to the last two
    if (!isOpen(*one))
        return EntersLater;
    const Vec3 spot = one->spots[one->used % one->spots.size()];
    at = Vec3{ spot.x, topAt(spot.x, spot.z) + kStands, spot.z };
    if (one->height > 0.0f && hasChute(player))
    {
        const drop::Jump jump = drop::jumpTo(spot.x, spot.z, one->height, one->glide, one->way);
        at = Vec3{ jump.x, landAt(spot.x, spot.z) + jump.height, jump.z };
    }
    turned = Vec3{ one->way, 0.0f, 0.0f };
    return EntersThere;
}

void hasEntered(world::IPlayer& player, int group)
{
    Landing* const one = of(group);
    world::IObject* const body = bodyOf(player);
    if (!one || !body)
        return;
    Jumper jumper;
    jumper.player = player.getId();
    jumper.since = now();
    jumper.way = one->way;
    jumper.spot = one->spots[one->used % one->spots.size()];
    ++one->used;
    const Vec3 at = body->getAbsolutePosition();
    if (tells())
        std::fprintf(stderr, "Command landings: %s (squad %d%s) comes in at %.0f/%.0f/%.0f for %.0f/%.0f, %d of %d\n", player.getName().c_str(), player.getSquadId(),
                     player.getIsAIPlayer() ? ", a bot" : "", at.x, at.y, at.z, jumper.spot.x, jumper.spot.z, one->used, one->places);
    if (at.y > landAt(at.x, at.z) + drop::kFree)
        s_jumpers.push_back(jumper);
}

int landingFor(int team, int squad)
{
    for (const Landing& one : s_landings)
        if (one.team == team && squad > 0 && one.squad == squad && one.point.get() && isOpen(one))
            return one.group;
    return 0;
}

void tellLandings(world::IPlayer& player, State& state)
{
    const bool commands = player.getIsCommander();
    for (const Landing& one : s_landings)
    {
        if (one.team != player.getTeam() || !isOpen(one) || (one.squad > 0 && !commands && one.squad != player.getSquadId()))
            continue;
        LandingState it;
        it.group = one.group;
        it.squad = one.squad;
        it.x = static_cast<int>(std::floor(one.at.x + 0.5f));
        it.z = static_cast<int>(std::floor(one.at.z + 0.5f));
        it.radius = static_cast<int>(one.radius + 0.5f);
        it.places = one.places - one.used;
        it.left = (std::max)(1, static_cast<int>(std::ceil(one.until - now())));
        state.landings.push_back(it);
    }
}

int paradropRule() { return s_rule; }

void setParadropRule(int rule)
{
    const int wanted = rule < 0 ? -1 : rule ? 1 : 0;
    if (wanted == s_rule)
        return;
    s_rule = wanted;
    bookIsOld();
}

bool hasParadrop() { return s_rule < 0 ? !isDedicated() : s_rule > 0; }

} // namespace command
} // namespace hfe
} // namespace dice
