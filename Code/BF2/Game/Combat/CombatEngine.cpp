// [CHOSEN, not recovered] See CombatEngine.h and docs/combat.md.
#include "CombatEngine.h"

#include "HitSound.h"
#include "../Functions/ModLog.h"
#include "../../Animation/BoneAnimation/BoneManager.h"
#include "../../Animation/BoneAnimation/Skeleton.h"
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../GameServer/GameServer.h"
#include "../GameServer/ServerSettings.h"
#include "../IGame.h"
#include "../Main/ViewNow.h"
#include "../IGameLogic.h"
#include "../Kits/WeaponVariants.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/Game/SoldierTemplate.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Functions/FunctionEngine.h"
#include "../Records/RecordEngine.h"
#if !DEDICATED
#include "../Career/CareerEngine.h"
#include "../GraphicsSettingsEngine.h"
#include "../MapPictures.h"
#include "../../Menu/HealthLoss.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace combat {

namespace {

struct Gaze                                      // of a dead one, at the one who did it
{
    int    killer = -1, seconds = 0;
    double ends = 0.0;                          // 0: he has not asked yet
};

struct Server
{
#if DEDICATED
    // It says where an enemy is to somebody who may tell his mates: whoever runs a server for others turns it on himself.
    Server() { rules.view = 0; }
#endif
    Rules rules;
    Log   log;
    std::map<int, std::vector<Hit>> waits;      // for a player: what he has done and has not been told
    std::map<int, std::vector<Hurt>> hurts;     // and what has been done to him
    struct Follower { WeakPtr<world::IObject> missile, vehicle; Vec3 at; double seen; Vec3 speed; };
    std::vector<Follower> followers;
    std::map<int, double> warned;               // players who have been told of one, and when last
    std::map<int, double> next;                 // when he may be told again
    std::map<int, Gaze> looks;                  // by the dead
    std::set<int> lived;                        // who stood at the last step
    std::set<int> greeted;                      // who knows the rules
    Rules said;                                 // that they know
} s;

struct Here
{
    Rules   rules;
    Numbers numbers;
    Loss    loss;
    Death   death;
    Killer  killer;
    bool    lived = false;
    std::vector<Hurt> hurts;
    Missile missile;
    double  missileAt = -1.0;
} s_here;

const double kPause = 0.09;                     // between two blocks to one player: a machine gun is told in bursts

double clock() { return g_system ? g_system->getExactTime() : 0.0; }
bool   hosts() { return gameLogic && gameLogic->isServer() && world::playerManager; }

world::IPlayerControlObject* seatOf(world::IObject& object) { return static_cast<world::IPlayerControlObject*>(object.queryInterface(world::IID_IPlayerControlObject)); }

float metresBetween(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// The bone that the skeletons of the game call "head".
bool intoHead(world::IObject& owner, world::IArmorGLComp& armor)
{
    static std::map<const world::IObjectTemplate*, int> s_heads;
    const world::IObjectTemplate* const made = owner.getTemplate();
    const auto known = s_heads.find(made);
    int head = -1;
    if (known != s_heads.end())
        head = known->second;
    else
    {
        const world::SoldierTemplate* const soldier = static_cast<const world::SoldierTemplate*>(made);
        const int name = anim::BoneManager::getInstance().getBoneNameIndex("head");
        head = soldier->getSkeleton3P() && name >= 0 ? soldier->getSkeleton3P()->getBoneIndex(static_cast<short>(name)) : -1;
        s_heads[made] = head;
    }
    return head >= 0 && armor.getLastHitBoneIndex() == head;
}

// "v:" before the name of a vehicle: it is called otherwise than a weapon.
std::string named(world::IObject* weapon, world::IObject* vehicle)
{
    if (vehicle && vehicle->getTemplate() && vehicle->getTemplate()->getClassID() != world::CID_SoldierTemplate)
        return "v:" + world::getRootParent(vehicle)->getTemplate()->getName();
    if (!weapon || !weapon->getTemplate())
        return std::string();
    const kits::What what = kits::whatIs(weapon->getTemplate());        // with what is on it: "usrif_scar+acog"
    std::string name = what.weapon;
    for (const std::string& accessory : what.with)
        name += '+' + accessory;
    return name;
}

int lifeOf(world::IPlayer& player)
{
    world::IObject* const body = player.getDefaultVehicle();
    world::IArmorGLComp* const armor = body ? static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(body)) : 0;
    if (!armor || !player.getIsAlive() || armor->getMaxHitPoints() <= 0.0f)
        return 0;
    return (std::max)(0, (std::min)(100, static_cast<int>(std::ceil(100.0f * armor->getHitPoints() / armor->getMaxHitPoints()))));
}

GameServer* serverOf() { return game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0; }

void send(int player, unsigned int block, const std::string& text)
{
    GameServer* const server = serverOf();
    if (server && server->getClient(player) && server->knowsKits(player))       // a client that has not answered our blocks cannot read this one
        server->sendDataBlock(player, block, text.data(), static_cast<unsigned int>(text.size()), true);
}

Rules inForce()
{
    Rules now;
    now.numbers = functions::on(functions::CombatDamageNumbers) && serverSettings && serverSettings->m_hitIndicator;        // no mark on a hit: no number either
    now.view = static_cast<int>(functions::number(functions::CombatKillerView));
    now.panel = functions::on(functions::CombatKillerPanel);
    now.hurts = functions::on(functions::CombatHurts);
    return now;
}

#if !DEDICATED
bool local(int player) { return world::playerManager->getLocalHumanPlayer() && world::playerManager->getLocalHumanPlayer()->getId() == player; }

bool tells()                                    // where a script of Platform/InputScript waits for it
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    return s_tells;
}

std::string chosen(const char* name) { return graphics::value(graphics::settingNamed(name)); }
bool s_ruled = false;                       // Menu/Combat.con has been read, for this level

// From where he looks to there.
bool sees(const Hit& hit)
{
    world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!player || !player->getCamera())
        return false;
    const Mat4 camera = player->getCamera()->getTransformation(0.0f);
    const mapviews::Point from = { camera.m[12], camera.m[13], camera.m[14] };
    const float x = hit.x - from.x, y = hit.y - from.y, z = hit.z - from.z, far = std::sqrt(x * x + y * y + z * z);
    if (far < 1.0f)
        return true;
    const mapviews::Point way = { x / far, y / far, z / far };
    return mappictures::sight(from, way, far).distance > far - 1.5f;
}

Fell s_fell;

void shows(const std::vector<Hit>& hits, double now)
{
    for (Hit hit : hits)
    {
        hit.at = now;
        // A bullet has its way; what has burst somewhere must not tell where somebody hides.
        s_here.numbers.add(hit, showNamed(chosen("field.hits")), !(hit.flags & Blast) || sees(hit));
        if (tells())
            std::fprintf(stderr, "Combat: %.1f to %d%s%s%s\n", hit.damage, hit.to, hit.flags & Head ? ", head" : "", hit.flags & Kills ? ", falls" : "", hit.flags & Blast ? ", blast" : ""), std::fflush(stderr);
        hitsound::play(hit.flags);
        if ((hit.flags & Kills) && !(hit.flags & Machine))
        {
            s_fell.at = now;
            s_fell.head = (hit.flags & Head) != 0;
        }
    }
}

void dies(const Death& death, double now)
{
    s_here.death = death;
    s_here.killer.dies(now);
    if (tells())
        std::fprintf(stderr, "Combat: killed by %d with %s, %.0f in %d, had done %.0f in %d\n", death.by, death.got.weapon.c_str(), death.got.damage, death.got.hits,
                     death.gave.damage, death.gave.hits), std::fflush(stderr);
}
#endif

} // anonymous namespace

std::string nameOf(world::IObject* weapon, world::IObject* vehicle) { return named(weapon, vehicle); }

void took(world::IObject& owner, world::IArmorGLComp& armor, float before, world::IPlayer* attacker, world::IObject* weapon, world::IObject* vehicle, const Vec3& position, bool blast,
          const std::list<world::IPlayer*>& dead)
{
    if (!attacker || !hosts() || before <= 0.0f)
        return;
    const float after = (std::max)(0.0f, armor.getHitPoints());
    if (after >= before)
        return;
    const bool soldier = owner.getTemplate() && owner.getTemplate()->getClassID() == world::CID_SoldierTemplate;
    world::IPlayerControlObject* const seat = seatOf(owner);
    std::vector<world::IPlayer*> inside;
    if (seat && soldier && seat->getOccupingPlayer())
        inside.push_back(seat->getOccupingPlayer());
    else if (seat && !soldier && seat->getPcos())
        for (const auto& one : *seat->getPcos())
            if (one.second && one.second->getOccupingPlayer())
                inside.push_back(one.second->getOccupingPlayer());
    for (world::IPlayer* const one : dead)
        if (one && std::find(inside.begin(), inside.end(), one) == inside.end())
            inside.push_back(one);
    {
        // docs/records.md: of everybody, bots as well
        const std::string with = nameOf(weapon, weapon ? 0 : vehicle);      // the gun of a vehicle, whose shots the engine counts by its name
        const double metres = attacker->getVehicle() ? metresBetween(attacker->getVehicle()->getAbsolutePosition(), owner.getAbsolutePosition()) : 0.0;
        records::hit(*attacker, inside, with, before - after, metres, after <= 0.0f);
        if (!soldier && after <= 0.0f && seat && !(seat->getTeam() && seat->getTeam() == attacker->getTeam()))
            records::wrecks(*attacker, owner, with, metres);
    }
    bool people = !attacker->getIsAIPlayer();
    for (world::IPlayer* const one : inside)
        people = people || !one->getIsAIPlayer();
    if (!people)
        return;                                 // bots among themselves: nobody is told

    Hit hit;
    hit.by = attacker->getId();
    hit.thing = static_cast<int>(owner.getObjectId());
    hit.damage = before - after;
    hit.at = clock();
    hit.weapon = nameOf(weapon, vehicle);
    hit.flags = (blast ? Blast : 0) | (after <= 0.0f ? Kills : 0) | (soldier ? 0 : Machine) | (soldier && !blast && intoHead(owner, armor) ? Head : 0);
    const Vec3 at = owner.getAbsolutePosition();
    if (attacker->getVehicle())
        hit.metres = metresBetween(attacker->getVehicle()->getAbsolutePosition(), at);
    if (soldier)
    {
        const Vec3 head = static_cast<world::Soldier&>(owner).getSkeletonRayTestPoint(world::Soldier::SkeletonRayTestPointHead);
        const bool known = metresBetween(head, at) < 3.0f;
        hit.x = known ? head.x : at.x;
        hit.y = (known ? head.y : at.y + 1.75f) + 0.32f;
        hit.z = known ? head.z : at.z;
    }
    else
    {
        hit.x = position.x;
        hit.y = position.y + 0.6f;
        hit.z = position.z;
    }

    if (inForce().hurts && armor.getMaxHitPoints() > 0.0f)
        for (world::IPlayer* const one : inside)
            if (!one->getIsAIPlayer() && s.hurts[one->getId()].size() < 16)
            {
                Hurt hurt;
                hurt.flags = hit.flags;
                hurt.share = (std::min)(1.0f, (before - after) / armor.getMaxHitPoints());
                s.hurts[one->getId()].push_back(hurt);
            }

    bool enemy = inside.empty() && !(seat && seat->getTeam() && seat->getTeam() == attacker->getTeam());
    for (world::IPlayer* const one : inside)
    {
        Hit own = hit;
        own.to = one->getId();
        s.log.hit(own);
        enemy = enemy || one->getTeam() != attacker->getTeam();
    }
    hit.to = inside.empty() ? -1 : inside.front()->getId();
    if (enemy && !attacker->getIsAIPlayer() && inForce().numbers)
        s.waits[attacker->getId()].push_back(hit);

    if (after > 0.0f)
        return;
    for (world::IPlayer* const one : inside)
    {
#if !DEDICATED
        career::killed(*attacker, *one, weapon, vehicle, blast);        // docs/career.md
#endif
        const Rules now = inForce();
        if (one == attacker || one->getIsAIPlayer() || (!now.panel && !now.view))
            continue;
        Death death;
        death.by = attacker->getId();
        if (now.panel)                          // else no more than whom he may look at: it tells of an enemy
        {
            death.life = lifeOf(*attacker);
            death.got = s.log.between(attacker->getId(), one->getId());
            death.gave = s.log.between(one->getId(), attacker->getId());
        }
        Gaze look;
        look.killer = death.by;
        look.seconds = now.view;
        s.looks[one->getId()] = look;
#if !DEDICATED
        if (local(one->getId()))
        {
            dies(death, hit.at);
            continue;
        }
#endif
        send(one->getId(), kDeathBlock, write(death));
    }
}

void follows(world::IObject& missile, world::IObject* vehicle)
{
    if (!hosts() || !functions::on(functions::CombatMissiles))
        return;
    for (size_t i = s.followers.size(); i-- > 0;)
        if (s.followers[i].missile.get() == &missile)
            s.followers.erase(s.followers.begin() + static_cast<std::ptrdiff_t>(i));
    if (!vehicle || s.followers.size() >= 64)
        return;
    Server::Follower one;
    one.missile = missile.getWeakPtr();
    one.vehicle = world::getRootParent(vehicle)->getWeakPtr();
    one.at = missile.getAbsolutePosition();
    one.seen = clock();
    one.speed = Vec3{ 0.0f, 0.0f, 0.0f };
    s.followers.push_back(one);
}

static float  s_missileFrom = 0.0f;             // [TEMP] tryMissile
static double s_missileSince = 0.0;

void tryMissile(float metres)
{
    s_missileFrom = std::getenv("OPENBF2_MENU_TRACE") ? metres : 0.0f;
    s_missileSince = clock();
}

static void tried(double now, std::map<int, std::pair<float, Missile>>& to)
{
    world::IPlayer* const self = world::playerManager->getLocalHumanPlayer();
    world::IObject* const inside = self && self->getIsAlive() ? self->getVehicle() : 0;
    world::IObject* const vehicle = inside ? world::getRootParent(inside) : 0;
    const float           metresPerSecond = 120.0f, far = s_missileFrom - metresPerSecond * static_cast<float>(now - s_missileSince);
    if (!vehicle || inside == self->getDefaultVehicle() || far < 5.0f)
    {
        s_missileFrom = 0.0f;
        return;
    }
    const Mat4& place = vehicle->getAbsoluteTransformation();
    float       way[3];
    for (int i = 0; i < 3; ++i)
        way[i] = 0.62f * place.m[i] + 0.2f * place.m[4 + i] - 0.76f * place.m[8 + i];
    Missile told;
    told.there = true;
    told.x = place.m[12] + way[0] * far;
    told.y = place.m[13] + way[1] * far;
    told.z = place.m[14] + way[2] * far;
    told.vx = -way[0] * metresPerSecond;
    told.vy = -way[1] * metresPerSecond;
    told.vz = -way[2] * metresPerSecond;
    to[self->getId()] = std::make_pair(far, told);
}

// To everybody in a vehicle the nearest one that follows it, eight times in a second; and once more when there is none any longer.
static void warnOfMissiles(double now)
{
    if (s.followers.empty() && s.warned.empty() && s_missileFrom <= 0.0f)
        return;
    std::map<int, std::pair<float, Missile>> to;
    if (s_missileFrom > 0.0f && functions::on(functions::CombatMissiles))
        tried(now, to);
    for (size_t i = s.followers.size(); i-- > 0;)
    {
        Server::Follower&      one = s.followers[i];
        world::IObject* const  missile = one.missile.get();
        world::IObject* const  vehicle = one.vehicle.get();
        if (!missile || !vehicle)
        {
            s.followers.erase(s.followers.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        const Vec3 at = missile->getAbsolutePosition();
        if (now - one.seen > 0.04)
        {
            const float by = 1.0f / static_cast<float>(now - one.seen);
            one.speed = Vec3{ (at.x - one.at.x) * by, (at.y - one.at.y) * by, (at.z - one.at.z) * by };
            one.at = at;
            one.seen = now;
        }
        world::IPlayerControlObject* const seat = seatOf(*vehicle);
        if (!seat || !seat->getPcos())
            continue;
        const float far = metresBetween(at, vehicle->getAbsolutePosition());
        for (const auto& place : *seat->getPcos())
        {
            world::IPlayer* const who = place.second ? place.second->getOccupingPlayer() : 0;
            if (!who || who->getIsAIPlayer())
                continue;
            const auto there = to.find(who->getId());
            if (there != to.end() && there->second.first <= far)
                continue;
            Missile told;
            told.there = true;
            told.x = at.x;
            told.y = at.y;
            told.z = at.z;
            told.vx = one.speed.x;
            told.vy = one.speed.y;
            told.vz = one.speed.z;
            to[who->getId()] = std::make_pair(far, told);
        }
    }
    for (const auto& one : s.warned)
        if (!to.count(one.first))
            to[one.first] = std::make_pair(0.0f, Missile());
    for (const auto& one : to)
    {
        const bool there = one.second.second.there;
        if (there && s.warned.count(one.first) && now - s.warned[one.first] < 0.12 && now >= s.warned[one.first])
            continue;
        if (there)
            s.warned[one.first] = now;
        else
            s.warned.erase(one.first);
#if !DEDICATED
        if (local(one.first))
        {
            s_here.missile = one.second.second;
            s_here.missileAt = now;
            continue;
        }
#endif
        send(one.first, kHitsBlock, write(one.second.second));
    }
}

void step()
{
    if (!hosts())
        return;
    const double now = clock();
    warnOfMissiles(now);
    const Rules force = inForce();
    if (force.numbers != s.said.numbers || force.view != s.said.view || force.panel != s.said.panel || force.hurts != s.said.hurts)
        s.greeted.clear();
    s.said = force;
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        if (!player)
            continue;
        const int id = player->getId();
        const bool stands = player->getIsAlive() && !player->getIsManDown();
        if (stands && !s.lived.count(id))
        {
            s.lived.insert(id);
            s.log.lives(id);
            s.looks.erase(id);
        }
        else if (!stands)
            s.lived.erase(id);
        if (player->getIsAIPlayer())
            continue;
        const auto waits = s.waits.find(id);
        const bool some = waits != s.waits.end() && !waits->second.empty();
        const auto felt = s.hurts.find(id);
        const bool hurt = felt != s.hurts.end() && !felt->second.empty();
        if ((!some && !hurt && s.greeted.count(id)) || now < s.next[id])
            continue;
#if !DEDICATED
        if (local(id))
        {
            s_here.rules = force;
            s.greeted.insert(id);
            if (some)
                shows(waits->second, now);
            if (hurt)
                s_here.hurts.insert(s_here.hurts.end(), felt->second.begin(), felt->second.end());
        }
        else
#endif
        {
            GameServer* const server = serverOf();
            if (!server || !server->getClient(id) || !server->knowsKits(id))
                continue;
            send(id, kHitsBlock, write(force, some ? waits->second : std::vector<Hit>(), hurt ? felt->second : std::vector<Hurt>()));
            s.greeted.insert(id);
            s.next[id] = now + kPause;
        }
        if (some)
            waits->second.clear();
        if (hurt)
            felt->second.clear();
    }
}

void roundBegins()
{
    s.log.clear();
    s.waits.clear();
    s.hurts.clear();
    s.followers.clear();
    s.warned.clear();
    s.looks.clear();
}

void playerLeft(int player)
{
    s.log.leaves(player);
    s.waits.erase(player);
    s.hurts.erase(player);
    s.warned.erase(player);
    s.next.erase(player);
    s.looks.erase(player);
    s.lived.erase(player);
    s.greeted.erase(player);
}

bool looksAt(int dead, int killer)
{
    const auto found = s.looks.find(dead);
    if (found == s.looks.end() || found->second.killer != killer || !found->second.seconds)
        return false;
    Gaze& look = found->second;
    if (look.ends <= 0.0)
        look.ends = look.seconds < 0 ? 1.0e18 : clock() + look.seconds + 1.0;       // his way through the network, too
    return clock() < look.ends;
}

static int s_burst = 0;
static double s_nextOfBurst = 0.0;

void tryHit(float damage, bool head, bool byHim)
{
    world::IPlayer* const self = std::getenv("OPENBF2_MENU_TRACE") && hosts() ? world::playerManager->getLocalHumanPlayer() : 0;
    world::IObject* const body = self && self->getIsAlive() ? self->getVehicle() : 0;
    if (!body)
        return;
    world::IPlayer* other = 0;
    float nearest = 1.0e9f;
    for (world::IPlayer* const one : world::playerManager->getPlayers())
        if (one && one->getTeam() != self->getTeam() && one->getIsAlive() && !one->getIsManDown() && one->getVehicle() && one->getVehicle() == one->getDefaultVehicle())
        {
            const Vec3 there = one->getVehicle()->getAbsolutePosition();
            float x = 0.0f, y = 0.0f;
            const bool shown = viewnow::place(there, x, y) && x > 0.1f && x < 0.9f && y > 0.1f && y < 0.9f;       // whom he sees comes first
            const float away = metresBetween(there, body->getAbsolutePosition()) + (shown ? 0.0f : 1.0e6f);
            if (away < nearest)
            {
                nearest = away;
                other = one;
            }
        }
    if (!other)
        return;
    world::IPlayer& by = byHim ? *self : *other;
    world::IPlayer& to = byHim ? *other : *self;
    world::IObject* const hit = to.getVehicle();
    world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(hit));
    if (!armor || !hit->getTemplate() || hit->getTemplate()->getClassID() != world::CID_SoldierTemplate)
        return;
    const world::SoldierTemplate* const made = static_cast<const world::SoldierTemplate*>(hit->getTemplate());
    const int name = anim::BoneManager::getInstance().getBoneNameIndex("head");
    armor->setLastHitBoneIndex(head && name >= 0 && made->getSkeleton3P() ? made->getSkeleton3P()->getBoneIndex(static_cast<short>(name)) : 2, true);
    world::IPlayerControlObject* const seat = seatOf(*by.getVehicle());
    const Vec3 from = by.getVehicle()->getAbsolutePosition(), way = { 0.0f, 0.0f, 1.0f };
    gameLogic->giveDamage(hit, damage, &by, 0, 0, by.getTeam(), seat ? seat->getActiveWeapon(0) : 0, 0, from, way, 0, true, true, false);
}

void tryBurst(int hits)
{
    s_burst = std::getenv("OPENBF2_MENU_TRACE") ? (std::max)(0, (std::min)(60, hits)) : 0;
}

double now() { return clock(); }
const Rules& told() { return s_here.rules; }
const std::vector<Number>& numbers() { return s_here.numbers.all(); }
const Loss& loss() { return s_here.loss; }
bool panel() { return s_here.rules.panel; }
const Death& death() { return s_here.death; }
Killer& killer() { return s_here.killer; }

#if !DEDICATED

const Fell& fell() { return s_fell; }
void hitsReceived(const void* data, unsigned int size)
{
    std::vector<Hit> hits;
    bool    tells = false;
    Missile missile;
    if (data && size && read(std::string(static_cast<const char*>(data), size), s_here.rules, hits, &s_here.hurts, &missile, &tells))
        shows(hits, clock());
    if (tells)
    {
        s_here.missile = missile;
        s_here.missileAt = clock();
    }
    if (s_here.hurts.size() > 64)                // nobody asks for them
        s_here.hurts.clear();
}

Missile missile()
{
    Missile      now = s_here.missile;
    const double gone = clock() - s_here.missileAt;
    if (!now.there || gone < 0.0 || gone > 0.8)
        return Missile();
    now.x += static_cast<float>(now.vx * gone);
    now.y += static_cast<float>(now.vy * gone);
    now.z += static_cast<float>(now.vz * gone);
    return now;
}

std::vector<Hurt> takeHurts()
{
    std::vector<Hurt> out;
    out.swap(s_here.hurts);
    return out;
}

void deathReceived(const void* data, unsigned int size)
{
    Death death;
    if (data && size && read(std::string(static_cast<const char*>(data), size), death))
        dies(death, clock());
}

void joins()
{
    s_here = Here();
    s_here.rules.numbers = false;               // a server that does not speak of it does not have it
    s_here.rules.view = 0;
    s_here.rules.panel = false;
}

void levelEnds()
{
    const Rules rules = s_here.rules;
    s_here = Here();
    s_here.rules = rules;
    s.greeted.clear();
    hud::healthLoss().shows = false;
    s_ruled = false;
}

// Combat.loss <red> <green> <blue> in Menu/Combat.con of the mod: 0 to 1, what he has just lost, on the bar of his life.
static void readRules()
{
    s_ruled = true;
    const char* const rules = "Menu/Combat.con";
    io::IStream* const file = io::fileManager && io::fileManager->fileExists(rules) ? io::fileManager->open(rules, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return;
    std::string text(static_cast<std::size_t>((std::min)(65536, (std::max)(0, static_cast<int>(file->getAvailableBytes())))), '\0');
    if (!text.empty())
        text.resize(file->read(&text[0], static_cast<unsigned int>(text.size())));
    file->release();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what;
        float colour[3];
        words >> what;
        std::transform(what.begin(), what.end(), what.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
        if (what == "combat.loss" && words >> colour[0] >> colour[1] >> colour[2])
            for (int i = 0; i < 3; ++i)
                hud::healthLoss().colour[i] = (std::max)(0.0f, (std::min)(1.0f, colour[i]));
        else if (!what.empty() && what != "rem")
            modlog::wrong("Combat: %s: \"%s\": it knows Combat.loss <red> <green> <blue>, each from 0 to 1", rules, line.substr(0, line.find('\r')).c_str());
    }
}

void frame()
{
    if (!s_ruled)
        readRules();
    const double now = clock();
    if (s_burst > 0 && (now >= s_nextOfBurst || now < s_nextOfBurst - 1.0))
    {
        --s_burst;
        s_nextOfBurst = now + 0.12;
        tryHit(7.0f, s_burst % 5 == 4, true);
    }
    s_here.numbers.step(now);
    world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const bool lives = player && player->getIsAlive() && !player->getIsManDown();
    hud::HealthLoss& bar = hud::healthLoss();
    const float life = lives && bar.value ? *bar.value : 0.0f;
    if (lives && !s_here.lived)
    {
        s_here.killer.lives();
        s_here.loss.begin(life > 0.0f ? life : 1.0f);
    }
    if (lives)
        s_here.loss.step(life, now);
    s_here.lived = lives;
    bar.late = s_here.loss.late();
    bar.shows = lives && functions::on(functions::HudHealthLoss) && chosen("field.hurt") != "never";
    s_here.killer.step(now, s_here.rules.view, lookNamed(chosen("field.killer")), player && player->getIsAlive() && player->getIsManDown());
    hitsound::step();
}
#endif

} // namespace combat
} // namespace hfe
} // namespace dice
