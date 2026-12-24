#pragma once
// [CHOSEN, not recovered] AIX: bot helicopters (aiSettings.flightSystem Advanced).
// Design: Ryan's workshop, docs\OpenBf2\bots\helicopteres.md. Retail flew every helicopter from
// HeliControl: a fixed 20 m ground clearance for the whole trip, no anticipation of the terrain, no
// landing, and an attack that closed to 25 m, backed away and came back twice.
//
// Here every helicopter movement and aim statement ends in fly(): a cascade from a point to reach
// (and a heading, or an aim) to a wanted horizontal velocity (braking profile, terrain ahead, other
// aircraft, missile evasion), to an acceleration, to a tilt held by the retail attitude loops, with the
// collective holding a vertical speed around a learned hover trim. Each airframe's capabilities (top
// speed, braking, climb, acceleration per tilt, hover trim) are measured in flight; the retail
// ControlInfo gains are not used (HeliControl never read them either).
// Above fly(), per bot: the role (aiTemplatePlugIn.equipmentTypeName TransportHelicopter, or a pilot
// with a weapon: attack, else scout), a mission (drop passengers at a landing zone near the goal, go
// home and wait for passengers, go home to be repaired and rearmed) and, for an attack, phases
// (approach low to a standoff point, rise until the target is in sight and fire nose-on while the
// nose-down aim carries the helicopter towards the target, break away from the anti-air, again).
// Everything is written to HeliFlight.log in the game folder.

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "AixHeliMath.h"
#include "AixTransportMath.h"
#include "AixAttackRun.h"
#include "AixSettings.h"
#include "../AIPlanInterpreter/HeliControl.h"
#include "../AIBot/WaypointList.h"
#include "../AIBot/WPAltitudeMoveTo.h"
#include <list>
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../Main/AISettingsInterfaces.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/IBotManager.h"
#include "../AIBot/CommunicationAgent.h"
#include "../../../../Core/GameLogs.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIBot/SquadManager.h"

namespace dice { namespace hfe { namespace ai { namespace aixheli {

enum Role { RoleAttack = 0, RoleTransport, RoleScout };
enum Mission { MissionNone = 0, MissionUnload, MissionReturn, MissionRepair, MissionPickup };
enum Phase { PhaseNone = 0, PhaseApproach, PhaseEngage, PhaseBreak };

inline const char* roleName(int role) { static const char* n[] = { "attack", "transport", "scout" }; return n[role]; }
inline const char* missionName(int m) { static const char* n[] = { "-", "unload", "return", "repair", "pickup" }; return n[m]; }
inline const char* phaseName(int p) { static const char* n[] = { "-", "approach", "engage", "break" }; return n[p]; }

// Measured capabilities of one airframe (keyed by the helicopter's name, shared by every helicopter of
// that type), starting from cautious values.
struct Airframe
{
    Airframe() : trim(0.15f), maxSpeed(40.0f), decel(4.0f), climb(8.0f), gain(1.0f), pitch0(0.0f), roll0(0.0f),
                 loggedAt(-100.0) {}
    float trim;       // collective for a hover
    float maxSpeed;   // horizontal, m/s
    float decel;      // braking, m/s2
    float climb;      // full collective, m/s
    float gain;       // acceleration per tilt, relative to g * tan
    float pitch0;     // pitch (m[9]) that holds the speed: a UH-60 hovers 0.07 nose up, not level
    float roll0;      // the same for the roll (m[1])
    double loggedAt;
};

inline std::map<std::string, Airframe>& airframes() { static std::map<std::string, Airframe> m; return m; }

// What the mission layer asks of the flight.
struct Command
{
    Command() : arrive(10.0f), clearance(15.0f), cruise(30.0f), hold(0.0f), speedCap(0.0f), land(false), hasFace(false),
                aimPitch(false), aimY(0.0f), aimFeed(0.0f), heightSet(false), height(0.0f)
    {
        point.x = point.y = point.z = 0.0f;
        face.x = face.y = face.z = 0.0f;
    }
    Vec3 point;        // y unused unless heightSet
    float arrive;      // radius where the helicopter has arrived
    float clearance;   // minimum height above terrain and statics
    float cruise;      // height above the ground in transit
    float hold;        // least height above the ground at the point (not when landing)
    float speedCap;    // 0 = the airframe's cruise speed
    bool land;         // touch down on the point
    bool fastDescent = false;   // descend at up to 12 m/s high (the landing pattern's turn)
    bool hasFace;      // heading to keep (horizontal part of face)
    Vec3 face;
    bool aimPitch;     // hold the nose on aimY (fixed weapons) once the heading is right
    float aimY;
    float aimFeed;
    bool heightSet;    // hold this absolute height near the point (at least the clearance)
    float height;
    bool hover = false;   // near the point, hold heightSet's height even below the clearance when
                          // nothing around is higher than it (a swimmer, a soldier on flat ground)
};

struct State
{
    State() : vehicle(0xFFFFFFFFu), role(RoleAttack), trim(0.15f), lastTick(-1.0), landed(false), landedSince(0.0),
              evadeUntil(0.0), evadeSide(1.0f), emergency(false), mission(MissionNone), missionSince(0.0),
              passengers(0), passengerChange(0.0), lzValid(false), droppedAt(-1000.0), target(0xFFFFFFFFu),
              phase(PhaseNone), phaseSince(0.0), bearing(0.0f), attempt(0), nextLog(0.0), wantAlt(0.0f),
              wantSpeed(0.0f), throttle(0.0f), pitchWant(0.0f), rollWant(0.0f), turn(0.0f), sawMissile(false), choose(false)
    {
        lastSpeed.x = lastSpeed.y = lastSpeed.z = 0.0f;
        lz = lzFor = dropGoal = phasePoint = lastSpeed;
    }
    unsigned int vehicle;
    Role role;
    // flight
    float trim;
    double lastTick;
    Vec3 lastSpeed;
    bool landed;
    double landedSince;
    double evadeUntil;
    float evadeSide;
    bool emergency;
    // mission
    Mission mission;
    double missionSince;
    int passengers;
    double passengerChange;
    Vec3 lz, lzFor;
    bool lzValid;
    Vec3 dropGoal;
    double droppedAt;
    // attack
    unsigned int target;
    Phase phase;
    double phaseSince;
    Vec3 phasePoint;
    float bearing;
    int attempt;
    // log
    double nextLog;
    float wantAlt, wantSpeed, throttle, pitchWant, rollWant, turn;
    float ay = 0.0f;   // vertical acceleration, smoothed
    double repairAgain = 0.0;   // no new repair mission before
    unsigned int sightLogged = 0xFFFFFFFFu;   // target whose blocked line was logged
    int stayers = 0;            // passengers that stayed aboard at the last drop
    int aaSeen = 0;             // enemy anti-air within 1200 m with a line to the helicopter
    bool atSafeBase = false;    // inside a friendly base, nothing threatening
    bool departSafe = false;    // took off from a safe base: climb before speeding up
    int lzStage = 0;            // landing pattern: 0 transit and survey, 1 descending turn, 2 final
    Vec3 lzEntry;               // where the final starts
    double stageSince = 0.0;
    int lzSide = 0;             // 0 undecided, 1 survey from the safe side, 2 survey overhead
    float lastThrottle = 0.0f;  // collective of the last frame
    int pickupId = -1;          // player picked up (MissionPickup)
    int pickupKind = 0;         // DemandKind: 0 a player's request, 1 swimming, 2 a squad (or a bot's request)
    int pickupDemand = -1;      // the dispatcher's demand key (lot H)
    SquadCoordinator* pickupSquad = 0;   // a squad picked up as a whole
    bool dropHere = false;      // a player aboard asked out: only he gets out
    bool pickupZone = false;    // a landing zone found near him (else a hover over the water)
    Vec3 pickupAt, pickupFor;   // the zone; where he was when it was chosen
    double scanAt = 0.0;        // next look for soldiers to pick up
    double callAt = 0.0;        // next "get in" on the radio
    bool parkChosen = false;    // a parking spot chosen for this return
    Vec3 park;
    double diveUntil = 0.0;     // missile on it, no flare ready: diving to the ground
    float lastHp = -1.0f;       // health a moment ago (an impact without a missile is logged)
    double waitAgain = 0.0;     // no new wait at home before
    double lzRetry = 0.0;       // no new landing zone search before
    double lzCheck = 0.0;       // next safety check of the landing zone
    double threatCheck = 0.0;   // next look for enemies around
    bool threatened = false;    // enemy vehicles or anti-air within 400 m, soldiers within 200 m
    float hpAtLand = 1.0f;      // health when it touched down
    bool sawMissile;
    bool choose;   // the phase's point is still to choose
};

inline std::map<int, State>& states() { static std::map<int, State> m; return m; }
inline std::map<unsigned int, Vec3>& homes() { static std::map<unsigned int, Vec3> m; return m; }      // helicopter -> pad
inline std::map<unsigned int, double>& unloading() { static std::map<unsigned int, double> m; return m; }   // helicopter -> until

using aixrun::make;
using aixrun::now;
using aixrun::flatDistance;

// ---------------------------------------------------------------------------------------------
// HeliFlight.log

inline std::FILE* logFile()
{
    static std::FILE* file = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        file = writesGameLogs() ? std::fopen("HeliFlight.log", "w") : 0;
        if (file)
        {
            std::fprintf(file, "# OpenBF2 AIX bot helicopters (AixHeli.h). One status line per helicopter and second, events in between.\n"
                               "# t bot vehicle role mission phase pos agl hspeed vy | want alt speed | collective trim pitch(want/now) "
                               "roll(want/now) turn | passengers health | airframe vmax decel climb gain trim\n");
            std::fflush(file);
        }
    }
    return file;
}

inline void logLine(const char* format, ...)
{
    std::FILE* const file = logFile();
    if (!logHasRoom(file))
        return;
    char line[640];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    std::fputs(line, file);
    endLogLine(file);
}

inline void event(Bot* bot, Information* heli, const char* format, ...)
{
    char text[480];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    logLine("%.1f bot %d %s: %s", now(), bot->getBotId(), heli ? heli->getName().c_str() : "?", text);
}

// ---------------------------------------------------------------------------------------------
// The helicopter

inline Role roleOf(Information* heli);

// The pilot of an attack helicopter, with the advanced flight on.
// [CHOSEN, not recovered] AIX (18/12/2026): the transport and scout roles are flown and run by the
// retail code again (their missions, pick-ups and drops did not work); only the attack flight stays.
inline Information* pilotedHelicopter(Bot* bot)
{
    if (!aixsettings::advancedFlight() || !bot)
        return 0;
    Information* const heli = informationManager->getInformation(bot->getCurrentEquipment());
    if (!heli || !heli->isOfType(ITHelicopter) || !heli->getMobile() || !heli->getControlInfo() || !heli->isPrimary())
        return 0;
    return roleOf(heli) == RoleAttack ? heli : 0;
}

inline bool armed(Information* equipment)
{
    IPIArmament* const armament = equipment ? equipment->getArmament() : 0;
    if (!armament)
        return false;
    const std::vector<unsigned int>& weapons = armament->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
        if (WeaponInfo* const w = WeaponInfoManager::m_instance->getInformation(weapons[i]))
            if (w->getWeaponFire() != io::PIFlareFire && w->getMaxRange() > 50.0f)
                return true;
    return false;
}

inline Role roleOf(Information* heli)
{
    const IAISettings* const settings = static_cast<const IAISettings*>(CommonSingletonServer::m_iaiSettings);
    if (settings && heli->getUnit())
    {
        const int transport = settings->getVehicle(std::string("TransportHelicopter"));
        if (transport >= 0 && heli->getUnit()->getEquipmentType() == transport)
            return RoleTransport;
    }
    return armed(heli) ? RoleAttack : RoleScout;
}

// Occupied seats other than the pilot's that carry no weapon: the people to drop.
inline int passengersOf(Information* heli, int side)
{
    int count = 0;
    int iterator;
    for (Information* seat = informationManager->getInformation(heli->getFirstSecondaryObject(iterator, side)); seat;
         seat = informationManager->getInformation(heli->getSecondaryObject(iterator, side)))
        if (seat->getUnit() && seat->getUnit()->isOccupied() && !armed(seat))
            ++count;
    return count;
}

inline int freeSeatsOf(Information* heli, int side)
{
    int count = 0;
    int iterator;
    for (Information* seat = informationManager->getInformation(heli->getFirstSecondaryObject(iterator, side)); seat;
         seat = informationManager->getInformation(heli->getSecondaryObject(iterator, side)))
        if (seat->getUnit() && !seat->getUnit()->isOccupied())
            ++count;
    return count;
}

inline float healthShare(Information* heli)
{
    IPIPhysical* const physical = heli->getPhysical();
    return physical ? clampHealth(physical->getHealth()) : 1.0f;   // already a share of the maximum
}

// The pilot's weapons are all empty (flares aside); false without any.
inline bool outOfAmmo(Information* heli)
{
    IPIArmament* const armament = heli->getArmament();
    if (!armament)
        return false;
    bool any = false;
    const std::vector<unsigned int>& weapons = armament->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
        if (WeaponInfo* const w = WeaponInfoManager::m_instance->getInformation(weapons[i]))
            if (w->getWeaponFire() != io::PIFlareFire && w->getMaxRange() > 50.0f)
            {
                any = true;
                if (w->getAmmo() != 0)   // negative: unlimited
                    return false;
            }
    return any;
}

inline float retreatShare(Information* heli)
{
    const float own = heli->getControlInfo()->getHeliRetreatHealth();
    return own >= 0.0f ? own : aixsettings::heliRetreatHealth();
}

inline float cruiseHeight(Information* heli, Role role)
{
    const float own = heli->getControlInfo()->getHeliCruiseHeight();
    if (own > 0.0f)
        return own;
    return role == RoleAttack ? aixsettings::heliCruiseAttack() : aixsettings::heliCruiseTransport();
}

// Highest of terrain and statics (the aerial height map); the terrain alone without that map.
inline float groundAt(float x, float z)
{
    const float g = aixrun::ground(x, z);
    if (g > -9000.0f)
        return g;
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    return terrain ? terrain->getHeight(x, z) : 0.0f;
}

inline float agl(const Vec3& position)
{
    return position.y - groundAt(position.x, position.z);
}

inline State& stateOf(Bot* bot, Information* heli)
{
    State& s = states()[bot->getBotId()];
    const unsigned int vehicle = bot->getCurrentEquipment();
    if (s.vehicle != vehicle)
    {
        const std::map<std::string, Airframe>::const_iterator known = airframes().find(heli->getName());
        s = State();
        s.vehicle = vehicle;
        s.role = roleOf(heli);
        s.trim = known != airframes().end() ? known->second.trim : 0.15f;
        s.passengers = passengersOf(heli, bot->getSide());
        s.passengerChange = now();
        event(bot, heli, "pilot takes the controls: role %s, %d passengers, cruise %.0f m", roleName(s.role),
              s.passengers, cruiseHeight(heli, s.role));
    }
    return s;
}

// ---------------------------------------------------------------------------------------------
// Other aircraft close by

class AirPred : public IAIInformationGridPredicate
{
public:
    AirPred() {}
    bool includeInformation(Information* information) const override
    {
        if (!information || !information->isOfType(ITAir))
            return false;
        IPIPhysical* const physical = information->getPhysical();
        return physical && physical->getHealth() > 0.0f;
    }
};

// Velocity away from flying aircraft within 70 m (and a height change to pass over or under them).
inline Vec3 separation(Bot* bot, Information* heli, float& heightBias)
{
    Vec3 push = make(0.0f, 0.0f, 0.0f);
    heightBias = 0.0f;
    std::vector<unsigned int> found;
    AirPred pred;
    const Vec3 position = heli->getPosition();
    aixsense::environment()->getObjectsWithinRadius(found, position, 70.0f, bot->getSide(), true, &pred);
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        if (found[i] == bot->getCurrentEquipment())
            continue;
        Information* const other = informationManager->getInformation(found[i]);
        if (!other)
            continue;
        const Vec3& p = other->getPosition();
        if (agl(p) < 5.0f)
            continue;   // standing on a pad: nothing to keep away from in the air
        const float dx = position.x - p.x, dy = position.y - p.y, dz = position.z - p.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance < 1.0f || distance > 70.0f)
            continue;
        const float weight = (70.0f - distance) / 70.0f * 15.0f;
        const float flat = std::sqrt(dx * dx + dz * dz);
        if (flat > 1.0f)
        {
            push.x += dx / flat * weight;
            push.z += dz / flat * weight;
        }
        heightBias += (dy >= 0.0f ? 1.0f : -1.0f) * weight;   // keep the vertical gap growing
    }
    return push;
}

// Enemies on the ground around a point: vehicles (anti-air counted apart) and soldiers.
struct Threats
{
    Threats() : vehicles(0), antiAir(0), soldiers(0), nearestVehicle(1.0e9f), nearestSoldier(1.0e9f) {}
    int vehicles, antiAir, soldiers;
    float nearestVehicle, nearestSoldier;
    Vec3 nearestPosition;      // the nearest threat of any kind
    float nearest = 1.0e9f;
    std::string vehicleName;   // the nearest vehicle's
};

inline Threats threatsAround(Bot* bot, const Vec3& point, float radius)
{
    Threats t;
    std::vector<unsigned int> found;
    aixsense::EnemyArmedPred enemy(bot->getSide(), false);
    aixsense::environment()->getObjectsWithinRadius(found, point, radius, bot->getSide(), true, &enemy);
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        Information* const other = informationManager->getInformation(found[i]);
        if (!other || other->isOfType(ITAir))
            continue;   // aircraft are the separation's and the fight's
        const float d = flatDistance(point, other->getPosition());
        if (d > radius)
            continue;
        if (other->isOfType(ITSoldier) || (other->getUnit() && other->getUnit()->isOccupied()))
            if (d < t.nearest) { t.nearest = d; t.nearestPosition = other->getPosition(); }
        if (other->isOfType(ITSoldier))
        {
            ++t.soldiers;
            if (d < t.nearestSoldier) t.nearestSoldier = d;
            continue;
        }
        IPIUnit* const unit = other->getUnit();
        if (!unit || !unit->isOccupied())
            continue;   // an empty vehicle shoots nobody
        if (unit->getBattleStrengths() && unit->getBattleStrengths()[5] >= 6.0f)
            ++t.antiAir;
        ++t.vehicles;
        if (d < t.nearestVehicle)
        {
            t.nearestVehicle = d;
            t.vehicleName = other->getName();
        }
    }
    return t;
}

// Is anything in the way of a line, the last 20 m (the target and its own cell) left out.
inline bool sightClear(const Vec3& from, const Vec3& to)
{
    const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (length < 25.0f)
        return true;
    const float end = (length - 20.0f) / length;
    for (int i = 1; i <= 30; ++i)
    {
        const float f = end * static_cast<float>(i) / 30.0f;
        const float x = from.x + dx * f, y = from.y + dy * f, z = from.z + dz * f;
        if (y - groundAt(x, z) < 1.0f)
            return false;
    }
    return true;
}

// Occupied enemy anti-air within `radius` with a line (terrain and statics) to `point`.
inline int antiAirSeeing(Bot* bot, const Vec3& point, float radius)
{
    std::vector<unsigned int> found;
    aixsense::EnemyArmedPred antiAir(bot->getSide(), true);
    aixsense::environment()->getObjectsWithinRadius(found, point, radius, bot->getSide(), true, &antiAir);
    int seeing = 0;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        Information* const site = informationManager->getInformation(found[i]);
        if (!site || site->isOfType(ITAir))
            continue;
        IPIUnit* const unit = site->getUnit();
        if (!unit || !unit->isOccupied())
            continue;
        const Vec3& p = site->getPosition();
        if (flatDistance(p, point) > radius)
            continue;
        if (sightClear(make(p.x, p.y + 3.0f, p.z), point))
            ++seeing;
    }
    return seeing;
}

// Friendly bases: control points of the side, the uncapturable ones first, then by parked aircraft,
// spawn points and distance from the enemy's points. Refreshed every 10 s; a captured one drops out.
struct Base
{
    Vec3 position;
    float radius;
    bool main;       // the side's main base
    bool aircraft;   // aircraft parked there (an airfield, a carrier)
    float score;
};

class FriendAirPred : public IAIInformationGridPredicate
{
public:
    explicit FriendAirPred(int side) : m_side(side) {}
    bool includeInformation(Information* information) const override
    {
        return information && information->getSide() == m_side && information->isOfType(ITAir) && information->isPrimary();
    }
private:
    int m_side;
};

inline const std::vector<Base>& basesOf(Bot* bot)
{
    static std::map<int, std::vector<Base> > cache;
    static std::map<int, double> refreshed;
    static std::map<unsigned int, int> aircraftSeen;   // control point -> most aircraft parked there
    const int side = bot->getSide();
    std::vector<Base>& bases = cache[side];
    const double t = now();
    if (refreshed.count(side) && t - refreshed[side] < 10.0)
        return bases;
    refreshed[side] = t;
    bases.clear();
    IAIGame* const game = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame);
    if (!game)
        return bases;
    std::map<unsigned int, int> spawns;
    const std::list<int>& points = game->getSpawnPointList(side);
    for (std::list<int>::const_iterator it = points.begin(); it != points.end(); ++it)
    {
        const int cp = game->getControlPointId(*it);
        if (cp >= 0)
            ++spawns[static_cast<unsigned int>(cp)];
    }
    std::vector<Vec3> enemy;
    game->getControlPointPositions(enemy, static_cast<unsigned char>(side == 1 ? 2 : 1));
    float best = -1.0f;
    std::size_t bestIndex = 0;
    for (std::map<unsigned int, int>::const_iterator it = spawns.begin(); it != spawns.end(); ++it)
    {
        Base b;
        bool active = true;
        if (!game->getControlPointInfo(it->first, b.position, b.radius, active) || game->getOwnerOfControlPoint(it->first) != side)
            continue;
        std::vector<unsigned int> found;
        FriendAirPred air(side);
        aixsense::environment()->getObjectsWithinRadius(found, b.position, b.radius + 250.0f, 0, false, &air);
        int parked = 0;
        for (std::size_t i = 0; i < found.size(); ++i)
            if (Information* const a = informationManager->getInformation(found[i]))
                if (agl(a->getPosition()) < 5.0f)
                    ++parked;
        int& seen = aircraftSeen[it->first];
        seen = parked > seen ? parked : seen;
        float front = 3000.0f;
        for (std::size_t i = 0; i < enemy.size(); ++i)
            front = flatDistance(enemy[i], b.position) < front ? flatDistance(enemy[i], b.position) : front;
        b.aircraft = seen > 0;
        b.main = false;
        b.score = (active ? 0.0f : 1000.0f) + 30.0f * static_cast<float>(seen) + 5.0f * static_cast<float>(it->second) + 0.01f * front;
        bases.push_back(b);
        if (b.score > best) { best = b.score; bestIndex = bases.size() - 1; }
    }
    if (!bases.empty())
        bases[bestIndex].main = true;
    // Logged when the list changes: count and main base.
    static std::map<int, std::string> logged;
    char line[400];
    line[0] = 0;
    for (std::size_t i = 0; i < bases.size() && std::strlen(line) < 300; ++i)
        std::snprintf(line + std::strlen(line), sizeof(line) - std::strlen(line), "%s(%.0f %.0f r%.0f score %.0f%s%s)",
                      i ? " " : "", bases[i].position.x, bases[i].position.z, bases[i].radius, bases[i].score,
                      bases[i].main ? " MAIN" : "", bases[i].aircraft ? " aircraft" : "");
    if (logged[side] != line)
    {
        logged[side] = line;
        logLine("%.1f bases of side %d: %s", t, side, bases.empty() ? "none" : line);
    }
    return bases;
}

inline const Base* baseAt(Bot* bot, const Vec3& point)
{
    const std::vector<Base>& bases = basesOf(bot);
    for (std::size_t i = 0; i < bases.size(); ++i)
        if (flatDistance(bases[i].position, point) < (bases[i].radius > 150.0f ? bases[i].radius : 150.0f) + 100.0f)
            return &bases[i];
    return 0;
}

// A landing zone is safe with no enemy vehicle within 250 m and no enemy soldier within 120 m; a
// contested goal often has none: then 150 m and 60 m do.
inline bool landingSafe(Bot* bot, const Vec3& zone, bool loose = false)
{
    const Threats t = threatsAround(bot, zone, loose ? 150.0f : 250.0f);
    if (t.vehicles != 0 || t.nearestSoldier <= (loose ? 60.0f : 120.0f))
        return false;
    // Strict: no anti-air sees the zone (5 m up) within 1200 m: behind a hill or a building is best.
    return loose || antiAirSeeing(bot, make(zone.x, zone.y + 5.0f, zone.z), 1200.0f) == 0;
}

// A flare launcher loaded and ready.
inline bool flaresReady(Information* heli)
{
    IPIArmament* const armament = heli ? heli->getArmament() : 0;
    if (!armament)
        return false;
    const std::vector<unsigned int>& weapons = armament->getWeapons();
    for (std::size_t i = 0; i < weapons.size(); ++i)
        if (WeaponInfo* const w = WeaponInfoManager::m_instance->getInformation(weapons[i]))
            if (w->getWeaponFire() == io::PIFlareFire)
            {
                // Logged once per helicopter type: what the game says about its flare launcher.
                static std::map<std::string, bool> logged;
                if (!logged[heli->getName()])
                {
                    logged[heli->getName()] = true;
                    logLine("%.1f flares of %s: ammo %d, in magazine %d, mags %d, ready %d", now(), heli->getName().c_str(),
                            w->getAmmo(), w->getCurrentAmmo(), w->getNumberOfMags(), w->isReadyToFire() ? 1 : 0);
                }
                if (w->getAmmo() > 0 || w->getCurrentAmmo() > 0)
                    return true;
            }
    return false;
}

// ---------------------------------------------------------------------------------------------
// Flight

inline float rateFor(float error) { return clampf(std::fabs(error) * 1.5f + 0.05f, 0.05f, 0.3f); }

inline void status(Bot* bot, Information* heli, State& s, const Airframe& air, float height, float hspeed, float vy)
{
    const double t = now();
    if (t < s.nextLog)
        return;
    s.nextLog = t + 1.0;
    const Vec3& p = heli->getPosition();
    const Mat4& m = heli->getTransformation();
    logLine("%.1f bot %d %s %s %s %s pos %.0f %.0f %.0f agl %.1f hs %.1f vy %.1f | want %.0f %.1f | coll %.2f trim %.2f "
            "pitch %.2f/%.2f roll %.2f/%.2f turn %.0f | pax %d hp %.2f | vmax %.0f dec %.1f clb %.1f gain %.2f p0 %.2f trim %.2f%s%s",
            t, bot->getBotId(), heli->getName().c_str(), roleName(s.role), missionName(s.mission), phaseName(s.phase),
            p.x, p.y, p.z, height, hspeed, vy, s.wantAlt, s.wantSpeed, s.throttle, s.trim, s.pitchWant, m.m[9],
            s.rollWant, m.m[1], s.turn, s.passengers, healthShare(heli), air.maxSpeed, air.decel, air.climb, air.gain, air.pitch0,
            air.trim, s.landed ? " landed" : "", s.emergency ? " EMERGENCY" : "");
}

inline void fly(Bot* bot, Information* heli, State& s, const Command& c)
{
    io::PlayerInput* const input = bot->getInput();
    IPIMobile* const mobile = heli->getMobile();
    IPIControlInfo* const controls = heli->getControlInfo();
    Airframe& air = airframes()[heli->getName()];
    const double t = now();
    const float dt = s.lastTick < 0.0 || t <= s.lastTick ? 0.05f : clampf(static_cast<float>(t - s.lastTick), 0.005f, 0.25f);
    const bool fresh = s.lastTick < 0.0 || t - s.lastTick > 1.0;
    s.lastTick = t;

    const Vec3 position = heli->getPosition();
    const Vec3& v = mobile->getSpeed();
    const Mat4& m = heli->getTransformation();
    Mat4 inverse = Mat4::getIdentity();
    inverse.setInverse(m);
    const Vec3& w = mobile->getRotationalSpeed();
    const Vec3 rot = make(w.x * inverse.m[0] + w.y * inverse.m[4] + w.z * inverse.m[8],
                          w.x * inverse.m[1] + w.y * inverse.m[5] + w.z * inverse.m[9],
                          w.x * inverse.m[2] + w.y * inverse.m[6] + w.z * inverse.m[10]);
    float fx = m.m[8], fz = m.m[10];
    float fl = std::sqrt(fx * fx + fz * fz);
    if (fl < 0.01f) { fx = 0.0f; fz = 1.0f; fl = 1.0f; }
    fx /= fl; fz /= fl;
    float rx = m.m[0], rz = m.m[2];
    float rl = std::sqrt(rx * rx + rz * rz);
    if (rl < 0.01f) { rx = fz; rz = -fx; rl = 1.0f; }
    rx /= rl; rz /= rl;
    const float hspeed = std::sqrt(v.x * v.x + v.z * v.z);
    // Near a landing point, its own ground: on a pad at a deck's edge the ground under the rotor may
    // be the sea, 20 m lower (a UH-60 sank fast onto the carrier's edge and slid off).
    const float pointGround = c.land ? std::max(groundAt(c.point.x, c.point.z), c.point.y - 1.5f) : groundAt(c.point.x, c.point.z);
    float height = agl(position);
    if (c.land && flatDistance(position, c.point) < 15.0f)
        height = position.y - pointGround;

    if (!bot->isAirBorn() && height > 5.0f)
        bot->event_airborn();

    // Touching down: low, slow and not sinking.
    IPIPhysical* const physical = heli->getPhysical();
    const bool onGround = height < 6.0f && std::fabs(v.y) < 1.0f && hspeed < 2.5f
        && ((physical && !physical->isInAir()) || height < 2.5f);
    if (onGround && !s.landed) { s.landed = true; s.landedSince = t; s.hpAtLand = healthShare(heli); }
    else if (!onGround && s.landed && (height > 6.0f || hspeed > 4.0f))
    {
        s.landed = false;
        s.departSafe = s.atSafeBase;
        event(bot, heli, s.departSafe ? "takeoff from a safe base: climbing before speeding up"
                                      : "takeoff: climbing while speeding up");
    }

    // Horizontal guidance: a braking profile to the point.
    const float tx = c.point.x - position.x, tz = c.point.z - position.z;
    const float distance = std::sqrt(tx * tx + tz * tz);
    float dirX = distance > 0.5f ? tx / distance : fx, dirZ = distance > 0.5f ? tz / distance : fz;
    float cruise = 0.85f * air.maxSpeed;
    if (c.speedCap > 0.0f && c.speedCap < cruise)
        cruise = c.speedCap;
    float speed = brakeSpeed(distance - c.arrive, air.decel, cruise);
    if (c.land && distance < 25.0f)
        speed = speed < 8.0f ? speed : 8.0f;   // the rest is the braking profile: a fast final

    // The ground ahead along the wanted path (terrain and statics, the rotor's width on each side).
    const float horizon = clampf(speed / air.decel + 4.0f, 4.0f, 12.0f);
    float times[8], grounds[8];
    for (int k = 0; k < 8; ++k)
    {
        const float time = horizon * static_cast<float>(k) / 7.0f;
        const float run = speed * time < distance + 30.0f ? speed * time : distance + 30.0f;
        const float x = position.x + dirX * run, z = position.z + dirZ * run;
        float g = groundAt(x, z);
        // Also where it is actually going (turning, drifting): a crane beside the wanted path.
        const float along = groundAt(position.x + v.x * time, position.z + v.z * time);
        if (along > g) g = along;
        // Sides: off in the last 80 m to a landing point (a carrier's island beside the pad kept the
        // UH-60 60 m up until over the pad).
        const bool sides = !(c.land && distance < 80.0f);
        const float side1 = sides ? groundAt(x + dirZ * 12.0f, z - dirX * 12.0f) : g;
        const float side2 = sides ? groundAt(x - dirZ * 12.0f, z + dirX * 12.0f) : g;
        if (side1 > g) g = side1;
        if (side2 > g) g = side2;
        times[k] = time;
        grounds[k] = g;
    }
    const float clearance = c.clearance > 5.0f ? c.clearance : 5.0f;
    const float needMin = requiredAltitude(times, grounds, 8, clearance, air.climb);
    const float needSafe = requiredAltitude(times, grounds, 8, 8.0f, air.climb);   // the ground itself, 8 m
    const float needCruise = requiredAltitude(times, grounds, 8, c.cruise > clearance ? c.cruise : clearance, air.climb);

    // Wanted height: cruise in transit, the point's height (or the clearance) close to it.
    const float groundAtPoint = pointGround;
    float arrival = groundAtPoint + clearance;
    if (c.heightSet && c.height > arrival)
        arrival = c.height;
    if (!c.land && groundAtPoint + c.hold > arrival)
        arrival = groundAtPoint + c.hold;
    // Cruise height until 300 m from the point, then down to the arrival height by 100 m.
    const float far = clampf((distance - 100.0f) / 200.0f, 0.0f, 1.0f);
    float wantAlt = arrival + (needCruise - arrival) * far;
    if (wantAlt < needMin)
        wantAlt = needMin;
    // A low hover by a soldier: below the clearance when nothing within 8 m of the path is higher
    // than the hover's floor.
    const bool lowHover = c.hover && c.heightSet && distance < 30.0f && needSafe < c.height + 7.0f;
    if (lowHover)
        wantAlt = c.height;

    // Touching down: over the spot, sink to the ground.
    bool landing = false;
    if (c.land && distance < 12.0f && hspeed < 4.0f)
    {
        landing = true;
        // Centred within 4 m before the last 8 m.
        wantAlt = distance < 4.0f || height > 9.0f ? groundAtPoint - 2.0f : groundAtPoint + 8.0f;
    }

    // Taking off: straight up first.
    if (!c.land && height < 8.0f && wantAlt > position.y + 3.0f)
        speed = speed < 2.0f ? speed : 2.0f;
    speed *= terrainSpeedFactor(needSafe, position.y);   // slowed only when the ground itself is close
    // From a safe base: a long climb over it before speeding up (out of reach of what may wait
    // outside). Elsewhere it climbs while speeding up (a human pilot's takeoff: 3 m/s at 25 m/s).
    if (s.departSafe)
    {
        const float deficit = wantAlt - position.y;
        if (c.land || deficit < 10.0f || s.aaSeen > 0)
            s.departSafe = false;
        else
            speed = speed < 4.0f ? speed : 4.0f;
    }

    // Missile in flight on us: hard sideways and down, flares are the plan's.
    IPIUnit* const unit = heli->getUnit();
    const bool missile = unit && unit->getMissileLockStatus() == 2;
    if (missile)
    {
        const bool flares = flaresReady(heli);
        if (!s.sawMissile)
        {
            s.evadeSide = -s.evadeSide;
            event(bot, heli, "missile in flight: evading to the %s%s", s.evadeSide > 0.0f ? "right" : "left",
                  flares ? "" : ", no flare ready: diving to the ground");
        }
        s.evadeUntil = t + 2.5;
        if (!flares && !c.land)
            s.diveUntil = t + 6.0;
    }
    s.sawMissile = missile;
    float wantX = dirX * speed, wantZ = dirZ * speed;
    if (t < s.evadeUntil)
    {
        wantX += rx * s.evadeSide * 25.0f;
        wantZ += rz * s.evadeSide * 25.0f;
        if (wantAlt > needMin + 5.0f)
            wantAlt -= 10.0f;
    }
    // No flare: down to the ground, fast, the hard turn on (the missile loses it in the clutter).
    if (t < s.diveUntil)
    {
        wantAlt = needSafe + 4.0f;
        const float fast = air.maxSpeed;   // away at full speed while diving
        if (s.wantSpeed < fast)
        {
            wantX += fx * (fast - s.wantSpeed);
            wantZ += fz * (fast - s.wantSpeed);
        }
    }
    if (!landing && !s.landed)
    {
        float heightBias = 0.0f;
        const Vec3 push = separation(bot, heli, heightBias);
        wantX += push.x;
        wantZ += push.z;
        wantAlt += clampf(heightBias, -15.0f, 15.0f);
    }
    s.wantAlt = wantAlt;
    s.wantSpeed = std::sqrt(wantX * wantX + wantZ * wantZ);

    // Acceleration towards the wanted velocity, as tilts, steering on the velocity the current tilts
    // will give in a second (the attitude follows its input late: steering on the speed now pumps).
    const float aF = tiltAccel(m.m[9] - air.pitch0, air.gain), aR = tiltAccel(m.m[1] - air.roll0, air.gain);
    const float leadX = lead(v.x, fx * aF + rx * aR, 1.2f), leadZ = lead(v.z, fz * aF + rz * aR, 1.2f);
    float ax = 0.35f * (wantX - leadX), az = 0.35f * (wantZ - leadZ);
    // Fast: turn banked, pitching at the same time (a pilot's 0.5-0.6 bank at -0.4 pitch); slow,
    // hovering or firing: the gentle limits.
    const bool banked = hspeed > 12.0f && !c.aimPitch && !landing;
    const float pitchLimit = banked ? 0.45f : 0.35f, rollLimit = banked ? 0.55f : 0.3f;
    const float maxAccel = 9.81f * air.gain * (banked ? 0.66f : 0.37f);   // tan(asin(0.55)), tan(asin(0.35))
    const float accel = std::sqrt(ax * ax + az * az);
    if (accel > maxAccel) { ax *= maxAccel / accel; az *= maxAccel / accel; }
    const float forwardAccel = ax * fx + az * fz;
    const float rightAccel = ax * rx + az * rz;
    float pitchWant = air.pitch0 - tiltFor(forwardAccel, air.gain, pitchLimit);
    float rollWant = air.roll0 - tiltFor(rightAccel, air.gain, rollLimit);
    // Full collective and still well below the wanted height: the power goes into the climb, not the
    // speed (less nose down).
    if (s.lastThrottle > 0.95f && wantAlt - position.y > 10.0f && !landing && pitchWant < -0.1f)
        pitchWant = -0.1f;
    if (height < 4.0f && !s.landed)
    {
        pitchWant = clampf(pitchWant, air.pitch0 - 0.1f, air.pitch0 + 0.1f);
        rollWant = clampf(rollWant, air.roll0 - 0.1f, air.roll0 + 0.1f);
    }

    // Heading: the one asked, else the way it flies, else as it is.
    float headX = fx, headZ = fz;
    if (c.hasFace)
    {
        const float l = std::sqrt(c.face.x * c.face.x + c.face.z * c.face.z);
        if (l > 0.01f) { headX = c.face.x / l; headZ = c.face.z / l; }
    }
    else if (s.wantSpeed > 8.0f || (s.wantSpeed > 1.5f && distance > 6.0f && height > 6.0f))
    {
        headX = wantX / s.wantSpeed;
        headZ = wantZ / s.wantSpeed;
    }
    float turn = 0.0f;
    if ((s.landed && (c.land || height < 1.5f)) || (height < 5.0f && !c.hasFace))
        input->setInput(controls->getDriveTurnControl(), 0.0f);   // no yaw on a deck or close to it
    else
        turn = HeliControl::turnTowardsDirection(bot, make(headX, 0.0f, headZ), rot);
    s.turn = turn;

    // Vertical: a vertical speed around the hover trim.
    float descent = landing ? (height > 15.0f ? 6.0f : (height > 5.0f ? 3.0f : 1.0f)) : (height < 25.0f ? 3.0f : 6.0f);
    if (c.fastDescent && !landing && height > 20.0f)
        descent = 12.0f;
    if (t < s.diveUntil && height > 15.0f)
        descent = height > 40.0f ? 20.0f : 15.0f;
    // An impact with no missile in flight (a crane, a mast): logged with the map under it, to find
    // what the aerial height map misses.
    {
        const float hp = healthShare(heli);
        if (s.lastHp >= 0.0f && s.lastHp - hp > 0.12f && !missile && t - s.evadeUntil > 3.0)
        {
            IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
            event(bot, heli, "impact: health %.2f -> %.2f at %.0f %.0f %.0f, %.0f m/s; map under it %.1f (terrain %.1f), "
                  "5 m ahead %.1f", s.lastHp, hp, position.x, position.y, position.z, hspeed, groundAt(position.x, position.z),
                  terrain ? terrain->getTerrainAltitude(position.x, position.z) : 0.0f,
                  groundAt(position.x + v.x * 0.3f, position.z + v.z * 0.3f));
        }
        s.lastHp = hp;
    }
    const float wantVy = wantedClimb(wantAlt - position.y, air.climb, descent);
    // Emergency: sinking close to the ground, or far below what the ground ahead needs.
    const bool emergency = !c.land && !s.landed && !lowHover && ((height < 8.0f && v.y < -3.0f) || (needSafe - position.y > 10.0f && v.y < 1.0f));
    // The trim learns in flight only (on the ground or at full collective it would wind up); the
    // collective steers on the vertical speed the engine is heading for.
    if (!fresh)
        s.ay += (clampf((v.y - s.lastSpeed.y) / dt, -20.0f, 20.0f) - s.ay) * clampf(dt * 4.0f, 0.0f, 1.0f);
    if (s.landed)
        s.trim = air.trim;
    else if (!emergency)
        s.trim = clampf(s.trim + 0.05f * (wantVy - v.y) * dt, -0.6f, 0.95f);
    float throttle = throttleFor(wantVy, lead(v.y, s.ay, 0.8f), s.trim);
    s.lastThrottle = throttle;
    if (emergency && !s.emergency)
        event(bot, heli, "emergency climb: %.1f m above the ground, vy %.1f, %.0f m under the height needed", height, v.y,
              needSafe - position.y);
    s.emergency = emergency;
    if (emergency)
    {
        throttle = 1.0f;
        pitchWant = clampf(pitchWant, -0.05f, 0.25f);   // brake, nose up
        rollWant = 0.0f;
    }
    if (c.land && s.landed && distance < 20.0f)
    {
        throttle = -0.4f;
        pitchWant = 0.0f;
        rollWant = 0.0f;
    }
    s.throttle = throttle;
    input->setInput(controls->getDriveThrottleControl(), throttle);

    // Attitude: the retail loops hold the tilts (fixed weapons: the nose on the aim).
    if (c.land && s.landed && distance < 20.0f)
    {
        // Parked: no attitude hold at all; its small corrections walk a helicopter along a deck.
        input->setInput(controls->getDrivePitchControl(), 0.0f);
        input->setInput(controls->getDriveRollControl(), 0.0f);
    }
    else if (c.aimPitch && turn < 10.0f && !emergency)
    {
        pitchWant = clampf(c.aimY, -0.6f, 0.4f);
        HeliControl::keepPitchAt(bot, pitchWant, 1.0f, 0.3f, rot, c.aimFeed);
    }
    else
        HeliControl::keepPitchAt(bot, pitchWant, 1.0f, rateFor(pitchWant - m.m[9]), rot, 0.0f);
    if (!(c.land && s.landed && distance < 20.0f))
        HeliControl::keepRollAt(bot, rollWant, 1.0f, rateFor(rollWant - m.m[1]), rot);
    s.pitchWant = pitchWant;
    s.rollWant = rollWant;

    // Learning, from what the helicopter did since the last frame.
    // The attitude that holds the speed, slow (no drag to speak of): the measured acceleration put back
    // on the tilt. A UH-60 sat 4 m from its point for a minute: level was taken for "no acceleration".
    if (!fresh && !s.landed && height > 3.0f && hspeed < 8.0f && std::fabs(v.y) < 1.5f && !emergency)
    {
        const float mx = clampf((v.x - s.lastSpeed.x) / dt, -6.0f, 6.0f), mz = clampf((v.z - s.lastSpeed.z) / dt, -6.0f, 6.0f);
        air.pitch0 = learn(air.pitch0, m.m[9] + tiltFor(mx * fx + mz * fz, air.gain, 0.4f), 0.004f, -0.15f, 0.15f);
        air.roll0 = learn(air.roll0, m.m[1] + tiltFor(mx * rx + mz * rz, air.gain, 0.4f), 0.004f, -0.15f, 0.15f);
    }
    if (!fresh && !s.landed && height > 10.0f)
    {
        const float mx = (v.x - s.lastSpeed.x) / dt, mz = (v.z - s.lastSpeed.z) / dt;
        const float measuredForward = mx * fx + mz * fz;
        const float hv = v.x * fx + v.z * fz;
        if (hspeed > air.maxSpeed)
            air.maxSpeed = learn(air.maxSpeed, hspeed, 0.2f, 15.0f, 120.0f);
        else if (hspeed > 0.95f * cruise && std::fabs(m.m[9]) < 0.25f && c.speedCap <= 0.0f)
            air.maxSpeed = learn(air.maxSpeed, air.maxSpeed * 1.1f, 0.01f, 15.0f, 120.0f);   // easy: try faster
        if (forwardAccel < -2.0f && hv > 5.0f && measuredForward < -0.5f)
            air.decel = learn(air.decel, -measuredForward, 0.02f, 1.5f, 12.0f);
        // Climb: measured near a hover only (at speed the collective goes into the speed, not the climb:
        // a UH-60 learnt 2 m/s and took a minute to leave the carrier).
        if (hspeed < 10.0f && std::fabs(m.m[9]) < 0.1f && ((throttle > 0.95f && v.y > 0.5f) || v.y > air.climb))
            air.climb = learn(air.climb, v.y, 0.02f, 5.0f, 20.0f);
        const float tilt = -(m.m[9] - air.pitch0);
        if (hspeed < 10.0f && std::fabs(tilt) > 0.08f && std::fabs(pitchWant - m.m[9]) < 0.03f && std::fabs(v.y) < 1.0f)
        {
            const float expected = 9.81f * tilt / std::sqrt(1.0f - tilt * tilt);
            const float sample = measuredForward / expected;
            if (sample > 0.0f)
                air.gain = learn(air.gain, sample, 0.01f, 0.4f, 2.5f);
        }
        if (std::fabs(v.y) < 0.5f && hspeed < 3.0f && std::fabs(wantAlt - position.y) < 2.0f)
            air.trim = learn(air.trim, s.trim, 0.01f, -0.6f, 0.95f);
    }
    s.lastSpeed = v;
    status(bot, heli, s, air, height, hspeed, v.y);
}

// ---------------------------------------------------------------------------------------------
// Missions

inline void setMission(Bot* bot, Information* heli, State& s, Mission mission, const char* why)
{
    if (s.mission == mission)
        return;
    event(bot, heli, "mission %s -> %s (%s)", missionName(s.mission), missionName(mission), why);
    s.mission = mission;
    s.missionSince = now();
    s.lzStage = 0;
    s.lzSide = 0;
    s.parkChosen = false;
    s.dropHere = false;
    s.stageSince = now();
}

// Transit height and least height at a point: low and fast where anti-air sees the helicopter (the
// terrain and statics hide it), high where only guns and launchers are below.
inline float transitCruise(const State& s, float cruise) { return s.aaSeen > 0 ? (cruise < 30.0f ? cruise : 30.0f) : cruise; }
inline float transitHold(const State& s, float cruise)
{
    return s.aaSeen > 0 ? 25.0f : (s.threatened ? cruise : 0.6f * cruise);
}

inline bool homeOf(Information* heli, unsigned int vehicle, Vec3& home)
{
    const std::map<unsigned int, Vec3>::const_iterator it = homes().find(vehicle);
    if (it == homes().end())
        return false;
    home = it->second;
    (void)heli;
    return true;
}

// The pad: where the helicopter was first seen standing.
inline void trackHome(Bot* bot, Information* heli, unsigned int vehicle)
{
    if (homes().count(vehicle))
        return;
    const Vec3& v = heli->getMobile()->getSpeed();
    if (agl(heli->getPosition()) < 6.0f && v.x * v.x + v.y * v.y + v.z * v.z < 4.0f)
    {
        homes()[vehicle] = heli->getPosition();
        const Vec3& p = heli->getPosition();
        event(bot, heli, "home pad at %.0f %.0f %.0f", p.x, p.y, p.z);
    }
}

// A landing zone within 150 m of the goal: even ground (the aerial height map within 1.5 m over the
// rotor's radius, no static there), inside the combat area, the nearest to the goal first.
// The nearest safe landing zone to the goal, up to 420 m from it: flat within 2 m over the rotor's
// radius, the bare ground (no roof, no bridge, no water), inside the combat area, no enemy close.
// Zones found hot: none chosen within 150 m of one for 60 s.
inline std::vector<std::pair<Vec3, double> >& hotSpots()
{
    static std::vector<std::pair<Vec3, double> > spots;
    return spots;
}

inline bool nearHotSpot(const Vec3& p)
{
    const double t = now();
    std::vector<std::pair<Vec3, double> >& spots = hotSpots();
    for (std::size_t i = 0; i < spots.size(); ++i)
        if (t < spots[i].second && flatDistance(spots[i].first, p) < 150.0f)
            return true;
    return false;
}

// Rings round the goal, nearest first; in a ring the safe zone nearest `toward` (home, or where it
// comes from). Within 25 m of the goal's ground height (no mountain top), 120 m inside the combat
// area (not at the map's edge), away from zones found hot.
// The soldiers' navmesh, from an AI passenger of `heli`: map and equipment type. False with none aboard.
inline bool passengerNavmesh(Bot* bot, Information* heli, int& map, int& equipment)
{
    IAIPlayerFactory* const factory = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory);
    if (!factory || !IAIPathfinding::instance)
        return false;
    const int side = bot->getSide();
    for (int id = 0; id < 0x200; ++id)
    {
        IAIPlayer* const player = factory->getPlayerFromId(id);
        if (!player || !player->getIsAIPlayer() || !player->getIsAlive() || player->getSide() != side)
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        Information* const seat = object ? informationManager->getInformation(object->getInformation(side)) : 0;
        if (!seat || seat == heli || seat->isPrimary() || informationManager->getInformation(seat->getPrimaryObject(side)) != heli)
            continue;
        IAIObject* const body = player->getSoldier();
        Information* const soldier = body ? informationManager->getInformation(body->getInformation(side)) : 0;
        if (!soldier || !soldier->getMobile() || !soldier->getUnit())
            continue;
        map = soldier->getMobile()->getVehicleNumber();
        equipment = soldier->getUnit()->getEquipmentType();
        return map >= 0;
    }
    return false;
}

// Navmesh island of a point (or of one within 15 m), -1 when none.
inline unsigned int navmeshIsland(int map, int equipment, const Vec3& point)
{
    for (int k = 0; k < 9; ++k)
    {
        const float a = 0.7853982f * static_cast<float>(k);
        const Vec3 p = k == 0 ? point : make(point.x + std::cos(a) * 15.0f, groundAt(point.x + std::cos(a) * 15.0f, point.z + std::sin(a) * 15.0f),
                                             point.z + std::sin(a) * 15.0f);
        unsigned int polygon = 0, island = 0;
        if (IAIPathfinding::instance->getPolygon(p, map, polygon, island, equipment))
            return island;
    }
    return 0xFFFFFFFFu;
}

struct ZoneKey
{
    int x, z, radius, map, equipment, side;
    bool operator<(const ZoneKey& o) const
    {
        if (x != o.x) return x < o.x;
        if (z != o.z) return z < o.z;
        if (radius != o.radius) return radius < o.radius;
        if (map != o.map) return map < o.map;
        if (equipment != o.equipment) return equipment < o.equipment;
        return side < o.side;
    }
};
struct ZoneCell
{
    bool usable;
    float ground;
    unsigned int island;
};
inline std::map<ZoneKey, ZoneCell>& zoneCells() { static std::map<ZoneKey, ZoneCell> m; return m; }

// navMap -2: the navmesh of the AI passengers (none aboard: no navmesh); -1: none; else that map.
inline bool findLandingZone(Bot* bot, Information* heli, const Vec3& goal, const Vec3& toward, Vec3& zone, int& unsafe, bool loose,
                            int navMap = -2, int navEquipment = 0, int ringCount = 7)
{
    // Bots aboard: a zone on their navmesh, on the goal's island (they can walk there); decks and roofs
    // then are fine. Humans only: any flat ground, no roof.
    if (navMap == -2 && !passengerNavmesh(bot, heli, navMap, navEquipment))
        navMap = -1;
    const bool bots = navMap >= 0 && IAIPathfinding::instance;
    const unsigned int goalIsland = bots ? navmeshIsland(navMap, navEquipment, goal) : 0xFFFFFFFFu;
    IPIPhysical* const physical = heli->getPhysical();
    float radius = physical ? physical->getRadius() : 8.0f;
    radius = clampf(radius, 5.0f, 14.0f);
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    static const float rings[7] = { 0.0f, 40.0f, 80.0f, 130.0f, 190.0f, 260.0f, 340.0f };
    const float goalGround = groundAt(goal.x, goal.z);
    unsafe = 0;
    for (int r = 0; r < 7 && r < ringCount; ++r)
    {
        bool found = false;
        const int count = r == 0 ? 1 : 16;
        for (int i = 0; i < count; ++i)
        {
            const float angle = 6.2831853f * (static_cast<float>(i) + 0.5f * static_cast<float>(r % 2)) / static_cast<float>(count);
            const float x = goal.x + std::cos(angle) * rings[r], z = goal.z + std::sin(angle) * rings[r];
            // What does not change (flat, dry, on the navmesh or not a roof, inside the combat area):
            // measured once per spot and kept for the game (lot H5).
            const ZoneKey key = { static_cast<int>(std::floor(x * 2.0f)), static_cast<int>(std::floor(z * 2.0f)),
                                  static_cast<int>(radius), navMap, navEquipment, bot->getSide() };
            std::map<ZoneKey, ZoneCell>::iterator cell = zoneCells().find(key);
            if (cell == zoneCells().end())
            {
                ZoneCell fresh;
                fresh.usable = false;
                fresh.island = 0xFFFFFFFFu;
                float heights[9];
                heights[0] = groundAt(x, z);
                for (int k = 0; k < 8; ++k)
                {
                    const float a = 0.7853982f * static_cast<float>(k);
                    heights[k + 1] = groundAt(x + std::cos(a) * radius, z + std::sin(a) * radius);
                }
                fresh.ground = heights[0];
                do
                {
                    if (heights[0] < -9000.0f || !flat(heights, 9, 3.0f))
                        break;
                    if (terrain && terrain->getWaterLevel(x, z) > heights[0] - 0.5f)
                        break;   // water
                    const Vec3 spot = make(x, heights[0], z);
                    if (bots)
                    {
                        unsigned int polygon = 0, island = 0;
                        if (!IAIPathfinding::instance->getPolygon(spot, navMap, polygon, island, navEquipment)
                            || !IAIPathfinding::instance->isValidPosition(navMap, navEquipment, spot, island, true))
                            break;   // off their navmesh
                        fresh.island = island;
                    }
                    else if (terrain && std::fabs(heights[0] - terrain->getTerrainAltitude(x, z)) > 3.0f)
                        break;   // a roof or a bridge, not the ground
                    if (terrain)
                    {
                        bool inside = terrain->isInsideCombatAreaAt(bot->getPlayer(), spot);
                        for (int k = 0; k < 4 && inside; ++k)
                            inside = terrain->isInsideCombatAreaAt(bot->getPlayer(),
                                make(x + (k == 0 ? 120.0f : (k == 1 ? -120.0f : 0.0f)), heights[0], z + (k == 2 ? 120.0f : (k == 3 ? -120.0f : 0.0f))));
                        if (!inside)
                            break;
                    }
                    fresh.usable = true;
                } while (false);
                cell = zoneCells().insert(std::make_pair(key, fresh)).first;
            }
            if (!cell->second.usable || std::fabs(cell->second.ground - goalGround) > 25.0f
                || (bots && goalIsland != 0xFFFFFFFFu && cell->second.island != goalIsland))
                continue;   // unusable, too high or low, or cut off from the goal
            const Vec3 candidate = make(x, cell->second.ground, z);
            if (nearHotSpot(candidate))
                continue;
            if (!landingSafe(bot, candidate, loose))
            {
                ++unsafe;
                continue;
            }
            if (!found || flatDistance(candidate, toward) < flatDistance(zone, toward))
                zone = candidate;
            found = true;
        }
        if (found)
            return true;
    }
    return false;
}

// Bots put out of a helicopter do not climb back into it for 60 s.
inline std::map<const void*, std::pair<Information*, double> >& noBoarding()
{
    static std::map<const void*, std::pair<Information*, double> > players;
    return players;
}

inline bool refusesBoarding(const void* player, Information* vehicle)
{
    std::map<const void*, std::pair<Information*, double> >::const_iterator it = noBoarding().find(player);
    return it != noBoarding().end() && it->second.first == vehicle && now() < it->second.second;
}

// AI passengers (unarmed seats) of `heli` out, through the game's own exit (what BotManager uses).
// Once per player and landing.
inline void putPassengersOut(Bot* bot, Information* heli)
{
    IAIPlayerFactory* const factory = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory);
    IAIGameEffector* const effector = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    if (!factory || !effector)
        return;
    static std::map<int, double> sent;   // player -> when
    const double t = now();
    const int side = bot->getSide();
    for (int id = 0; id < 0x200; ++id)
    {
        IAIPlayer* const player = factory->getPlayerFromId(id);
        if (!player || !player->getIsAIPlayer() || !player->getIsAlive() || player->getSide() != side)
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        Information* const seat = object ? informationManager->getInformation(object->getInformation(side)) : 0;
        if (!seat || seat == heli || seat->isPrimary() || armed(seat)
            || informationManager->getInformation(seat->getPrimaryObject(side)) != heli)
            continue;
        if (sent.count(id) && t - sent[id] < 3.0)
            continue;
        sent[id] = t;
        noBoarding()[player] = std::make_pair(heli, t + 60.0);
        event(bot, heli, "passenger %s out", player->getName().c_str());
        effector->exitVehicle(player);
    }
}

struct FireRequest
{
    FireRequest() : input(-1), until(-1.0e9), pressed(false) {}
    int input;
    double until;
    bool pressed;
};

inline std::map<int, FireRequest>& fireRequests()
{
    static std::map<int, FireRequest> requests;
    return requests;
}

// After the plan, every frame: a fire request of the attack presses and releases the trigger in turn.
inline void pilotFire(Bot* bot, io::PlayerInput* input)
{
    std::map<int, FireRequest>::iterator it = fireRequests().find(bot->getBotId());
    if (it == fireRequests().end() || !input || it->second.input < 0)
        return;
    FireRequest& f = it->second;
    if (now() > f.until)
    {
        if (f.pressed)
            input->setInput(static_cast<io::PlayerInputMap>(f.input), 0.0f);
        f.pressed = false;
        return;
    }
    f.pressed = !f.pressed;
    input->setInput(static_cast<io::PlayerInputMap>(f.input), f.pressed ? 1.0f : 0.0f);
}

inline Command landAt(const Vec3& point, float cruise)
{
    Command c;
    c.point = point;
    c.arrive = 2.0f;
    c.clearance = 12.0f;
    c.cruise = cruise;
    c.land = true;
    return c;
}

// ---- Lot C: passengers' objectives, the radio, pick-ups

inline IAIPlayerFactory* playerFactory() { return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory); }

// The soldier of a player on foot (null in a vehicle or dead).
inline Information* onFoot(IAIPlayer* player, int side)
{
    if (!player || !player->getIsAlive())
        return 0;
    IAIObject* const object = player->getCurrentVehicle();
    Information* const info = object ? informationManager->getInformation(object->getInformation(side)) : 0;
    return info && info->isOfType(ITSoldier) ? info : 0;
}

inline bool aboardOf(IAIPlayer* player, Information* heli, int side)
{
    IAIObject* const object = player ? player->getCurrentVehicle() : 0;
    Information* const info = object ? informationManager->getInformation(object->getInformation(side)) : 0;
    return info && (info == heli || informationManager->getInformation(info->getPrimaryObject(side)) == heli);
}

// A player's squad (bots and players alike), 0 for none. Sides are 1 and 2.
inline SquadCoordinator* squadOfPlayer(int playerId, int side)
{
    if (!SquadManager::m_instance || (side != 1 && side != 2))
        return 0;
    return SquadManager::m_instance->getSquadFromPlayer(playerId, side);
}

// The objective of a player's squad (its mission target), from whoever gives the orders.
inline bool squadObjective(int playerId, Vec3& out)
{
    IAIPlayer* const player = playerFactory() ? playerFactory()->getPlayerFromId(playerId) : 0;
    SquadCoordinator* const squad = player ? squadOfPlayer(playerId, player->getSide()) : 0;
    return squad && squad->getSquadMissionTargetPos(out);
}

// ---- Lot H1: one list of the players, twice a second, shared by every helicopter (the helpers
// walked 512 player ids each, every frame, for every helicopter).
const unsigned int kNoHandle = 0xFFFFFFFFu;

struct RosterEntry
{
    int id;
    int side;
    bool ai;
    unsigned int foot;            // the soldier's information on foot, kNoHandle in a vehicle
    const Information* vehicle;   // the primary object of its vehicle (compared only), 0 on foot
    Vec3 position;
    SquadCoordinator* squad;
};

inline const std::vector<RosterEntry>& roster()
{
    static std::vector<RosterEntry> list;
    static double at = -1.0;
    const double t = now();
    if (at >= 0.0 && t >= at && t - at < 0.5)
        return list;
    at = t;
    list.clear();
    IAIPlayerFactory* const factory = playerFactory();
    for (int id = 0; factory && id < 0x100; ++id)
    {
        IAIPlayer* const player = factory->getPlayerFromId(id);
        if (!player || !player->getIsAlive())
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        if (!object)
            continue;
        const int side = player->getSide();
        const unsigned int handle = object->getInformation(side);
        Information* const info = informationManager->getInformation(handle);
        if (!info)
            continue;
        RosterEntry e;
        e.id = id;
        e.side = side;
        e.ai = player->getIsAIPlayer();
        e.position = info->getPosition();
        const bool soldier = info->isOfType(ITSoldier);
        e.foot = soldier ? handle : kNoHandle;
        e.vehicle = soldier ? 0 : informationManager->getInformation(info->getPrimaryObject(side));
        e.squad = squadOfPlayer(id, side);
        list.push_back(e);
    }
    return list;
}

inline const RosterEntry* rosterEntry(int id)
{
    const std::vector<RosterEntry>& list = roster();
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id)
            return &list[i];
    return 0;
}

// The objective of a passenger's squad: a bot's first, else a player's.
inline bool passengerGoal(Bot* bot, Information* heli, Vec3& goal)
{
    const std::vector<RosterEntry>& list = roster();
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const RosterEntry& e = list[i];
            if (e.side != bot->getSide() || e.vehicle != heli || e.id == bot->getPlayerId() || e.ai != (pass == 0) || !e.squad)
                continue;
            if (e.squad->getSquadMissionTargetPos(goal))
                return true;
        }
    return false;
}

inline int friendsOnFootWithin(Bot* bot, const Vec3& point, float radius)
{
    const std::vector<RosterEntry>& list = roster();
    int count = 0;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].side == bot->getSide() && list[i].foot != kNoHandle && flatDistance(list[i].position, point) < radius)
            ++count;
    return count;
}

// "Get in" on the radio (message 1, what a human sends from the commo rose): bots that hear it count
// this helicopter as calling them (BBChange::isCallingVehicle). Every 10 s.
// Channel 6 (the engine's local team): channel 7 is the vehicle's own, heard by its occupants only
// (a swimmer under a hovering UH-60 never got in). Only with a friend on foot within 120 m.
inline void callGetIn(Bot* bot, Information* heli, State& s)
{
    const double t = now();
    if (t < s.callAt || freeSeatsOf(heli, bot->getSide()) == 0)
        return;
    s.callAt = t + 10.0;
    const int around = friendsOnFootWithin(bot, heli->getPosition(), 120.0f);
    if (around == 0)
        return;
    bot->getCommunicationAgent()->enqueueRadioMessage(static_cast<AIRadioMessageType>(1), static_cast<AIRadioChannelType>(6), 3u, 0.0f, -1);
    if (autoControllerLogDue(0x48480000u + static_cast<unsigned int>(bot->getBotId()), 30.0))
        event(bot, heli, "radio: get in (%d free seats, %d on foot within 120 m)", freeSeatsOf(heli, bot->getSide()), around);
}

// "Go go go" (message 11) from someone aboard in the last 6 s.
inline bool goGoGo(Bot* bot, Information* heli)
{
    IAIPlayerFactory* const factory = playerFactory();
    const double t = now();
    const std::list<AIRadioMessageInfo>& said = bot->getCommunicationAgent()->getReceivedMessages(static_cast<AIRadioMessageType>(11));
    for (std::list<AIRadioMessageInfo>::const_iterator it = said.begin(); factory && it != said.end(); ++it)
        if (t - it->m_time < 6.0 && it->m_senderPlayerId >= 0 && it->m_senderPlayerId < 0x200
            && factory->getPlayerFromId(it->m_senderPlayerId)
            && !factory->getPlayerFromId(it->m_senderPlayerId)->getIsAIPlayer()   // a player's, not the bots' chatter
            && aboardOf(factory->getPlayerFromId(it->m_senderPlayerId), heli, bot->getSide()))
            return true;
    return false;
}

inline int humansAboard(Information* heli, int side)
{
    const std::vector<RosterEntry>& list = roster();
    int count = 0;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (!list[i].ai && list[i].side == side && list[i].vehicle == heli)
            ++count;
    return count;
}

// A player aboard said "get out" (radio message 0) in the last 6 s.
inline bool playerSaysOut(Bot* bot, Information* heli)
{
    const double t = now();
    const std::list<AIRadioMessageInfo>& said = bot->getCommunicationAgent()->getReceivedMessages(static_cast<AIRadioMessageType>(0));
    for (std::list<AIRadioMessageInfo>::const_iterator it = said.begin(); it != said.end(); ++it)
    {
        if (t - it->m_time > 6.0)
            continue;
        const RosterEntry* const e = rosterEntry(it->m_senderPlayerId);
        if (e && !e->ai && e->vehicle == heli)
            return true;
    }
    return false;
}

// The water's height: a lake's level, else the sea's (the lake grid reads 0 outside its maps).
inline float waterAt(float x, float z)
{
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (!terrain)
        return -1.0e6f;
    const float lake = terrain->getWaterLevel(x, z), sea = terrain->getSeaWaterLevel();
    return lake > sea ? lake : sea;
}

inline bool swimming(const Vec3& p)
{
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (!terrain)
        return false;
    const float water = waterAt(p.x, p.z);
    return water > terrain->getTerrainAltitude(p.x, p.z) + 1.0f && p.y < water + 1.5f;
}

// A free spot near the pad: flat, at the pad's height, on the soldiers' navmesh, no aircraft within 15 m.
inline bool parkingSpot(Bot* bot, Information* heli, const Vec3& pad, int map, int equipment, Vec3& spot)
{
    if (!IAIPathfinding::instance)
        return false;
    const float padGround = std::max(groundAt(pad.x, pad.z), pad.y - 1.5f);
    static const float rings[4] = { 0.0f, 20.0f, 40.0f, 60.0f };
    for (int r = 0; r < 4; ++r)
    {
        const int count = r == 0 ? 1 : 12;
        for (int i = 0; i < count; ++i)
        {
            const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(count);
            const float x = pad.x + std::cos(a) * rings[r], z = pad.z + std::sin(a) * rings[r];
            float heights[9];
            heights[0] = groundAt(x, z);
            for (int k = 0; k < 8; ++k)
                heights[k + 1] = groundAt(x + std::cos(0.7853982f * k) * 9.0f, z + std::sin(0.7853982f * k) * 9.0f);
            if (std::fabs(heights[0] - padGround) > 2.0f || !flat(heights, 9, 1.5f))
                continue;
            const Vec3 candidate = make(x, heights[0], z);
            unsigned int polygon = 0, island = 0;
            if (!IAIPathfinding::instance->getPolygon(candidate, map, polygon, island, equipment))
                continue;
            std::vector<unsigned int> found;
            FriendAirPred air(bot->getSide());
            aixsense::environment()->getObjectsWithinRadius(found, candidate, 15.0f, 0, false, &air);
            bool taken = false;
            for (std::size_t k = 0; k < found.size() && !taken; ++k)
                if (Information* const other = informationManager->getInformation(found[k]))
                    taken = other != heli && flatDistance(other->getPosition(), candidate) < 15.0f;
            if (taken)
                continue;
            spot = candidate;
            return true;
        }
    }
    return false;
}

inline void startPickup(Bot* bot, Information* heli, State& s, int id, int kind, const char* why, float distance)
{
    s.pickupId = id;
    s.pickupKind = kind;
    s.pickupZone = false;
    s.pickupFor = make(1.0e6f, 0.0f, 1.0e6f);
    s.lzRetry = 0.0;
    IAIPlayer* const player = playerFactory()->getPlayerFromId(id);
    event(bot, heli, "pickup: %s %s, %.0f m", why, player ? player->getName().c_str() : "?", distance);
    setMission(bot, heli, s, MissionPickup, why);
}

inline std::map<int, double>& pickupGivenUp()
{
    static std::map<int, double> until;   // player -> no new pick-up before
    return until;
}

// Pick-up requests already filed: player -> the time of the last call heard.
inline std::map<int, double>& requestAnswered()
{
    static std::map<int, double> at;
    return at;
}

// ---- Lot H2: one transport dispatcher per side. Every transport offers itself each frame; every 2 s
// the dispatcher lists the demands (a player's request first, swimmers, squads far from their
// objective) and gives each helicopter at most one (AixTransportMath.h).

struct TransportStats
{
    TransportStats() : requests(0), served(0), givenUp(0), boarded(0), dropped(0), jumped(0), waitSum(0.0) {}
    int requests, served, givenUp, boarded, dropped, jumped;
    double waitSum;
};

struct OfferSlot
{
    int side;
    double seen;
    TransportOffer offer;
};

struct SideDispatch
{
    SideDispatch() : at(-1.0), reportAt(-1.0), negative(false), lastDemands(0), lastPlayers(0), lastSwimmers(0), lastSquads(0) {}
    double at, reportAt;
    bool negative;                                  // a player's request no helicopter takes: "negative" once
    int lastDemands, lastPlayers, lastSwimmers, lastSquads;
    std::map<int, double> requests;                 // player -> asked at (the first time)
    std::map<int, double> declined;                 // player -> the request answered "negative"
    std::map<int, double> seenSince;                // swimmer or squad key -> first seen
    std::map<int, std::pair<int, int> > assigned;   // helicopter -> demand key, kind
    std::map<int, SquadCoordinator*> squadOfKey;    // squad demand key -> the squad
    std::map<int, int> memberOfKey;                 // demand key -> the soldier to fly to
    std::map<SquadCoordinator*, double> squadBan;   // squad -> no pick-up before
    TransportStats stats;
};

// What a soldier sees of a transport when rating its seats (lot H4).
struct HeliPlan
{
    HeliPlan() : at(-1.0), hasGoal(false), squad(0), pickupId(-1) { goal.x = goal.y = goal.z = 0.0f; }
    double at;
    bool hasGoal;
    Vec3 goal;
    SquadCoordinator* squad;   // the squad it comes for
    int pickupId;              // the soldier it comes for
};

inline std::map<int, OfferSlot>& offerSlots() { static std::map<int, OfferSlot> m; return m; }
inline SideDispatch& dispatchOf(int side) { static std::map<int, SideDispatch> m; return m[side]; }
inline std::map<const Information*, HeliPlan>& heliPlans() { static std::map<const Information*, HeliPlan> m; return m; }

// A squad's demand key, the same for the whole game (players are 0..255).
inline int squadKey(SquadCoordinator* squad)
{
    static std::map<SquadCoordinator*, int> keys;
    const std::map<SquadCoordinator*, int>::const_iterator it = keys.find(squad);
    if (it != keys.end())
        return it->second;
    const int key = 0x10000 + static_cast<int>(keys.size());
    keys[squad] = key;
    return key;
}

// Other transports of the side within `radius` of a point.
inline int transportsNear(int side, const Vec3& point, float radius, int self)
{
    int count = 0;
    for (std::map<int, OfferSlot>::const_iterator it = offerSlots().begin(); it != offerSlots().end(); ++it)
    {
        const float dx = it->second.offer.x - point.x, dz = it->second.offer.z - point.z;
        if (it->first != self && it->second.side == side && dx * dx + dz * dz < radius * radius)
            ++count;
    }
    return count;
}

// A "need a pickup" (radio message 2) heard by a transport pilot, filed once for the side (every
// pilot hears the same call).
inline void noteRequests(Bot* bot, int side)
{
    SideDispatch& d = dispatchOf(side);
    const std::list<AIRadioMessageInfo>& asks = bot->getCommunicationAgent()->getReceivedMessages(static_cast<AIRadioMessageType>(2));
    for (std::list<AIRadioMessageInfo>::const_iterator it = asks.begin(); it != asks.end(); ++it)
    {
        const int id = it->m_senderPlayerId;
        if (id < 0 || id >= 0x100)
            continue;
        const std::map<int, double>::const_iterator seen = requestAnswered().find(id);
        if (seen != requestAnswered().end() && it->m_time <= seen->second + 1.0)
            continue;
        requestAnswered()[id] = it->m_time;
        if (d.requests.count(id))
            continue;
        d.requests[id] = it->m_time;
        ++d.stats.requests;
        IAIPlayer* const player = playerFactory() ? playerFactory()->getPlayerFromId(id) : 0;
        logLine("%.1f transport side %d: %s asks for a pickup", now(), side, player ? player->getName().c_str() : "?");
    }
}

inline void dispatch(int side)
{
    SideDispatch& d = dispatchOf(side);
    const double t = now();
    if (d.at >= 0.0 && t >= d.at && t - d.at < 2.0)
        return;
    d.at = t;
    const std::vector<RosterEntry>& list = roster();

    // Offers seen in the last 3 s.
    std::vector<TransportOffer> offers;
    for (std::map<int, OfferSlot>::iterator it = offerSlots().begin(); it != offerSlots().end();)
    {
        if (t < it->second.seen || t - it->second.seen > 3.0)
        {
            offerSlots().erase(it++);
            continue;
        }
        if (it->second.side == side)
            offers.push_back(it->second.offer);
        ++it;
    }

    std::vector<TransportDemand> demands;
    std::map<int, double> seen;
    std::map<int, const char*> why;   // why a squad is not a demand (logged when a helicopter was on it)
    d.squadOfKey.clear();
    d.memberOfKey.clear();
    int players = 0, swimmers = 0, squads = 0;
    // Requests: a player's first; a bot's as a squad of one.
    for (std::map<int, double>::iterator it = d.requests.begin(); it != d.requests.end();)
    {
        const RosterEntry* const e = rosterEntry(it->first);
        if (!e || e->side != side || e->foot == kNoHandle || t < it->second || t - it->second > 120.0)
        {
            d.requests.erase(it++);
            continue;
        }
        if (!e->ai || t >= pickupGivenUp()[it->first])
        {
            const TransportDemand demand = { it->first, e->ai ? DemandSquad : DemandPlayer, it->second, e->position.x, e->position.z, 1 };
            demands.push_back(demand);
            d.memberOfKey[it->first] = it->first;
            ++(e->ai ? squads : players);
        }
        ++it;
    }
    // Swimmers, and bots of squads without a player far from their objective.
    std::map<SquadCoordinator*, std::vector<const RosterEntry*> > bySquad;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const RosterEntry& e = list[i];
        if (!e.ai || e.side != side || e.foot == kNoHandle || d.requests.count(e.id))
            continue;
        if (swimming(e.position))
        {
            if (t < pickupGivenUp()[e.id])
                continue;
            const std::map<int, double>::const_iterator was = d.seenSince.find(e.id);
            seen[e.id] = was != d.seenSince.end() ? was->second : t;
            const TransportDemand demand = { e.id, DemandSwimmer, seen[e.id], e.position.x, e.position.z, 1 };
            demands.push_back(demand);
            d.memberOfKey[e.id] = e.id;
            ++swimmers;
            continue;
        }
        if (e.squad)
            bySquad[e.squad].push_back(&e);
    }
    for (std::map<SquadCoordinator*, std::vector<const RosterEntry*> >::iterator it = bySquad.begin(); it != bySquad.end(); ++it)
    {
        SquadCoordinator* const squad = it->first;
        const std::map<SquadCoordinator*, double>::const_iterator ban = d.squadBan.find(squad);
        if (ban != d.squadBan.end() && t < ban->second)
        {
            why[squadKey(squad)] = "rests after a pickup";
            continue;
        }
        Vec3 objective;
        if (squad->squadHasHumanPlayer() || !squad->getSquadMissionTargetPos(objective))
        {
            why[squadKey(squad)] = "a player in it, or no objective";
            continue;
        }
        const std::vector<const RosterEntry*>& members = it->second;
        Vec3 centre = make(0.0f, 0.0f, 0.0f);
        for (std::size_t m = 0; m < members.size(); ++m)
        {
            centre.x += members[m]->position.x / static_cast<float>(members.size());
            centre.z += members[m]->position.z / static_cast<float>(members.size());
        }
        // 700 m to become a demand; one a helicopter is on stays one down to 400 m (its objective moves).
        bool served = false;
        for (std::map<int, std::pair<int, int> >::const_iterator a = d.assigned.begin(); a != d.assigned.end() && !served; ++a)
            served = a->second.first == squadKey(squad);
        if (flatDistance(centre, objective) <= (served ? 400.0f : 700.0f))
        {
            why[squadKey(squad)] = "within 700 m of its objective";
            continue;
        }
        int key = -1, size = 0;
        float best = 1.0e9f;
        for (std::size_t m = 0; m < members.size(); ++m)
        {
            const float distance = flatDistance(members[m]->position, centre);
            if (distance < 80.0f)
                ++size;
            if (distance < best)
            {
                best = distance;
                key = members[m]->id;
            }
        }
        // A squad far away for 15 s (not one getting into its vehicles at a base).
        const int stable = squadKey(squad);
        const std::map<int, double>::const_iterator was = d.seenSince.find(stable);
        seen[stable] = was != d.seenSince.end() ? was->second : t;
        if (t - seen[stable] < 15.0 || t < seen[stable])
            continue;
        const TransportDemand demand = { stable, DemandSquad, seen[stable], centre.x, centre.z, size > 0 ? size : 1 };
        demands.push_back(demand);
        d.squadOfKey[stable] = squad;
        d.memberOfKey[stable] = key;
        ++squads;
    }
    d.seenSince.swap(seen);
    for (std::map<int, std::pair<int, int> >::const_iterator it = d.assigned.begin(); it != d.assigned.end(); ++it)
    {
        bool still = false;
        for (std::size_t i = 0; i < demands.size() && !still; ++i)
            still = demands[i].key == it->second.first;
        if (!still)
        {
            const std::map<int, const char*>::const_iterator reason = why.find(it->second.first);
            logLine("%.1f transport side %d: demand %d of helicopter %d gone: %s", t, side, it->second.first, it->first,
                    reason != why.end() ? reason->second : (it->second.first >= 0x10000 ? "nobody of the squad on foot" : "no longer on foot, or request expired"));
        }
    }
    d.lastDemands = static_cast<int>(demands.size());
    d.lastPlayers = players;
    d.lastSwimmers = swimmers;
    d.lastSquads = squads;

    std::vector<int> result;
    assignTransport(demands, offers, result);
    std::map<int, std::pair<int, int> > next;
    std::map<int, bool> taken;
    for (std::size_t o = 0; o < offers.size(); ++o)
        if (result[o] >= 0)
        {
            next[offers[o].key] = std::make_pair(demands[result[o]].key, demands[result[o]].kind);
            taken[demands[result[o]].key] = true;
        }
    // A player's request no helicopter takes within 4 s: "negative", once.
    for (std::size_t i = 0; i < demands.size(); ++i)
        if (demands[i].kind == DemandPlayer && !taken.count(demands[i].key) && t - demands[i].since > 4.0
            && d.declined[demands[i].key] != demands[i].since)
        {
            d.declined[demands[i].key] = demands[i].since;
            d.negative = !offers.empty();
            logLine("%.1f transport side %d: no helicopter for the request of player %d", t, side, demands[i].key);
        }
    d.assigned.swap(next);

    // The minute's report.
    if (d.reportAt < 0.0 || t < d.reportAt - 120.0)
        d.reportAt = t + 60.0;
    else if (t >= d.reportAt)
    {
        const TransportStats& c = d.stats;
        logLine("%.1f transport side %d, last minute: %d transports, demands now %d (players %d, swimmers %d, squads %d), "
                "requests %d, pickups served %d (mean %.0f s), given up %d, boarded %d, dropped %d, jumped %d",
                t, side, static_cast<int>(offers.size()), d.lastDemands, d.lastPlayers, d.lastSwimmers, d.lastSquads,
                c.requests, c.served, c.served > 0 ? c.waitSum / c.served : 0.0, c.givenUp, c.boarded, c.dropped, c.jumped);
        d.stats = TransportStats();
        d.reportAt = t + 60.0;
    }
}

// The end of a pick-up: the dispatcher forgets it; served, the demand rests 30 s, given up 90 s.
inline void finishPickup(Bot* bot, Information* heli, State& s, const char* why, bool served)
{
    const double t = now();
    SideDispatch& d = dispatchOf(bot->getSide());
    d.assigned.erase(static_cast<int>(bot->getCurrentEquipment()));
    if (served)
    {
        ++d.stats.served;
        d.stats.waitSum += t - s.missionSince;
    }
    else
        ++d.stats.givenUp;
    const double rest = t + (served ? 30.0 : 90.0);
    if (s.pickupDemand >= 0)
        pickupGivenUp()[s.pickupDemand] = rest;
    pickupGivenUp()[s.pickupId] = rest;
    if (s.pickupSquad)
        d.squadBan[s.pickupSquad] = rest;
    d.requests.erase(s.pickupDemand);
    s.pickupDemand = -1;
    setMission(bot, heli, s, MissionNone, why);
}

// A transport's turn: offers itself, takes what the dispatcher gives it.
inline void transportTick(Bot* bot, Information* heli, State& s, int passengers, unsigned int vehicle)
{
    const int side = bot->getSide();
    const double t = now();
    const int key = static_cast<int>(vehicle);
    noteRequests(bot, side);
    const bool working = s.mission == MissionPickup;
    const Vec3 position = heli->getPosition();
    OfferSlot& slot = offerSlots()[key];
    slot.side = side;
    slot.seen = t;
    const TransportOffer offer = { key, position.x, position.z, freeSeatsOf(heli, side),
                                   (s.mission == MissionNone || s.mission == MissionReturn || working) && (passengers == 0 || working),
                                   working ? s.pickupDemand : -1 };
    slot.offer = offer;
    dispatch(side);
    SideDispatch& d = dispatchOf(side);
    if (d.negative)
    {
        d.negative = false;
        bot->getCommunicationAgent()->enqueueRadioMessage(static_cast<AIRadioMessageType>(7), static_cast<AIRadioChannelType>(6), 3u, 0.5f, -1);
    }
    const std::map<int, std::pair<int, int> >::const_iterator a = d.assigned.find(key);
    if (a == d.assigned.end())
    {
        if (working && passengers > 0)
            finishPickup(bot, heli, s, "pickup: nobody left on foot", true);   // they got in
        else if (working)
        {
            s.pickupDemand = -1;
            setMission(bot, heli, s, MissionNone, "pickup: no longer asked, or given to another helicopter");
        }
        return;
    }
    if (working && s.pickupDemand == a->second.first)
        return;
    const std::map<int, int>::const_iterator member = d.memberOfKey.find(a->second.first);
    const RosterEntry* const e = member != d.memberOfKey.end() ? rosterEntry(member->second) : 0;
    if (!e)
        return;
    const int kind = a->second.second;
    if (working)
        setMission(bot, heli, s, MissionNone, "pickup: reassigned by the dispatcher");
    if (kind == DemandPlayer)   // "roger that" to the player who asked
        bot->getCommunicationAgent()->enqueueRadioMessage(static_cast<AIRadioMessageType>(6), static_cast<AIRadioChannelType>(6), 3u, 0.5f, -1);
    const std::map<int, SquadCoordinator*>::const_iterator squad = d.squadOfKey.find(a->second.first);
    s.pickupSquad = squad != d.squadOfKey.end() ? squad->second : 0;
    startPickup(bot, heli, s, e->id, kind, kind == DemandPlayer ? "asked for by a player"
                : (kind == DemandSwimmer ? "swimmer" : (s.pickupSquad ? "squad far from its objective" : "asked for")),
                flatDistance(e->position, position));
    s.pickupDemand = a->second.first;
}

inline bool pickupCommand(Bot* bot, Information* heli, State& s, Command& c, float cruise)
{
    const double t = now();
    const int side = bot->getSide();
    const Vec3 position = heli->getPosition();
    // A squad: lands by the member on foot nearest the helicopter; done once some are aboard and nobody
    // else comes (none on foot within 120 m), full, or 30 s on the ground.
    // The squad still exists (a squad can be disbanded: its pointer is only used while a member
    // of the roster still points at it).
    if (s.pickupSquad)
    {
        const std::vector<RosterEntry>& list = roster();
        bool exists = false;
        for (std::size_t i = 0; i < list.size() && !exists; ++i)
            exists = list[i].squad == s.pickupSquad;
        if (!exists)
            s.pickupSquad = 0;
    }
    const bool squad = s.pickupKind == DemandSquad && s.pickupSquad;
    int squadAboard = 0;
    if (squad)
    {
        const std::vector<RosterEntry>& list = roster();
        // The soldier flown to stays the same while he is on foot; else the member nearest to where
        // he was (members can be spread over the map: never the one nearest the helicopter).
        const RosterEntry* const current = rosterEntry(s.pickupId);
        const bool keep = current && current->foot != kNoHandle && current->squad == s.pickupSquad;
        const Vec3 from = keep ? current->position : (s.pickupZone ? s.pickupFor : position);
        int nearest = keep ? s.pickupId : -1, around = 0;
        float best = 1.0e9f;
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const RosterEntry& e = list[i];
            if (e.squad != s.pickupSquad || e.side != side || e.id == bot->getPlayerId())
                continue;
            if (e.vehicle == heli) { ++squadAboard; continue; }
            if (e.foot == kNoHandle)
                continue;
            if (flatDistance(e.position, position) < 120.0f) ++around;
            const float d = flatDistance(e.position, from);
            if (!keep && d < best) { best = d; nearest = e.id; }
        }
        if (squadAboard > 0 && (around == 0 || freeSeatsOf(heli, side) == 0 || (s.landed && t - s.landedSince > 30.0)))
        {
            finishPickup(bot, heli, s, "squad aboard", true);
            return false;
        }
        if (nearest >= 0)
            s.pickupId = nearest;
    }
    IAIPlayer* const player = playerFactory() ? playerFactory()->getPlayerFromId(s.pickupId) : 0;
    if (!squad && player && aboardOf(player, heli, side))
    {
        finishPickup(bot, heli, s, "picked up", true);
        return false;
    }
    Information* const soldier = onFoot(player, side);
    const double waited = s.landed ? t - (s.landedSince > s.missionSince ? s.landedSince : s.missionSince) : 0.0;
    if (!soldier || t - s.missionSince > 150.0 || waited > 45.0)
    {
        finishPickup(bot, heli, s, squadAboard > 0 ? "squad aboard" : (!soldier ? "pickup: gone or in a vehicle" : "pickup: nobody came"),
                     squadAboard > 0);
        return false;
    }
    const Vec3 target = soldier->getPosition();
    const bool human = !player->getIsAIPlayer();
    // Already on the ground by him (a carrier's deck): waits there, calling.
    if (s.landed && flatDistance(position, target) < 50.0f && !swimming(target))
    {
        c = landAt(position, cruise);
        callGetIn(bot, heli, s);
        if (goGoGo(bot, heli))
            finishPickup(bot, heli, s, "go go go", true);
        return true;
    }
    // A zone he can walk to (his navmesh island; a human: any flat ground), within 130 m; a swimmer
    // too far from one: a hover over the water by him.
    if ((!s.pickupZone || flatDistance(s.pickupFor, target) > 60.0f) && t > s.lzRetry)
    {
        s.lzRetry = t + 5.0;
        s.pickupFor = target;
        int map = -1, equipment = 0;
        if (soldier->getMobile() && soldier->getUnit())
        {
            map = soldier->getMobile()->getVehicleNumber();
            equipment = soldier->getUnit()->getEquipmentType();
        }
        int unsafe = 0;
        // A squad: 30 m ahead of it on the way to its objective (it walks into the helicopter); within
        // 80 m of the point, inside the 75 m a soldier looks for a vehicle in (BFInformationEnvironment).
        Vec3 ahead = target, objective;
        if (squad && s.pickupSquad->getSquadMissionTargetPos(objective) && flatDistance(objective, target) > 100.0f)
        {
            const float l = flatDistance(objective, target);
            ahead.x += (objective.x - target.x) / l * 30.0f;
            ahead.z += (objective.z - target.z) / l * 30.0f;
            ahead.y = groundAt(ahead.x, ahead.z);
        }
        s.pickupZone = !swimming(target) && findLandingZone(bot, heli, ahead, ahead, s.pickupAt, unsafe, true, map, equipment, 3);
        // A player walks anywhere: any flat ground near him (no roof) when his navmesh has none.
        if (!s.pickupZone && human && !swimming(target))
            s.pickupZone = findLandingZone(bot, heli, target, target, s.pickupAt, unsafe, true, -2, 0, 4);
        if (s.pickupZone)
            event(bot, heli, "pickup zone %.0f %.0f %.0f, %.0f m from %s", s.pickupAt.x, s.pickupAt.y, s.pickupAt.z,
                  flatDistance(s.pickupAt, target), player->getName().c_str());
    }
    if (s.pickupZone)
    {
        c = landAt(s.pickupAt, cruise);
        c.cruise = transitCruise(s, cruise);
        if (s.landed && flatDistance(position, s.pickupAt) < 25.0f)
            callGetIn(bot, heli, s);
        return true;
    }
    // A swimmer, or a player with no zone near him: a hover 1.5 m over the water or the ground, 5 m
    // beside him (the rotor not on him), "get in" on the radio.
    if (s.pickupKind == 1 || swimming(target) || human)
    {
        float ux = position.x - target.x, uz = position.z - target.z;
        const float l = std::sqrt(ux * ux + uz * uz);
        if (l > 1.0f) { ux /= l; uz /= l; } else { ux = 1.0f; uz = 0.0f; }
        const float hx = target.x + ux * 5.0f, hz = target.z + uz * 5.0f;
        const float water = waterAt(hx, hz), ground = groundAt(hx, hz);
        const float floor = water > ground ? water : ground;
        const bool close = flatDistance(position, target) < 60.0f;
        c = Command();
        c.point = make(hx, floor, hz);
        c.arrive = 1.0f;
        c.cruise = transitCruise(s, cruise);
        c.clearance = close ? 5.0f : 10.0f;
        c.heightSet = true;
        c.height = floor + (close ? 1.5f : 15.0f);
        c.hover = close;
        if (flatDistance(position, target) < 25.0f)
            callGetIn(bot, heli, s);
        return true;
    }
    if (t - s.missionSince > 20.0)
    {
        finishPickup(bot, heli, s, "pickup: no zone near him", false);
        return false;
    }
    c = Command();
    c.point = target;
    c.cruise = transitCruise(s, cruise);
    c.hold = transitHold(s, cruise);
    return true;
}

// A bot in a seat of a helicopter flown by a bot (advanced flight), in the air and not burning:
// stays aboard (the drop puts it out).
inline bool keepAboard(Information* seat, int side)
{
    if (!seat || seat->isPrimary() || !aixsettings::advancedFlight())
        return false;
    Information* const heli = informationManager->getInformation(seat->getPrimaryObject(side));
    if (!heli || !heli->isOfType(ITHelicopter) || !heli->getAIObject() || roleOf(heli) != RoleAttack)
        return false;
    IAIPlayer* const pilot = playerFactory() ? playerFactory()->getPlayerFromId(heli->getAIObject()->getPlayerId()) : 0;
    if (!pilot || !pilot->getIsAIPlayer())
        return false;
    return agl(heli->getPosition()) > 4.0f && healthShare(heli) > 0.3f;
}


// The mission layer: may replace the command the plan asked for. True when it did.
inline bool missionCommand(Bot* bot, Information* heli, State& s, const Vec3& asked, Command& c)
{
    const int side = bot->getSide();
    const unsigned int vehicle = bot->getCurrentEquipment();
    const double t = now();
    trackHome(bot, heli, vehicle);
    Vec3 home;
    const bool hasHome = homeOf(heli, vehicle, home);
    const float cruise = cruiseHeight(heli, s.role);
    const Vec3 position = heli->getPosition();

    const int aboard = passengersOf(heli, side);
    if (aboard != s.passengers)
    {
        event(bot, heli, "passengers %d -> %d", s.passengers, aboard);
        TransportStats& counts = dispatchOf(side).stats;
        if (aboard > s.passengers)
            counts.boarded += aboard - s.passengers;
        else if (s.landed)
            counts.dropped += s.passengers - aboard;
        else
            counts.jumped += s.passengers - aboard;
        s.passengers = aboard;
        s.passengerChange = t;
    }
    // Passengers that stayed aboard at a drop are not carried anywhere again.
    if (s.stayers > aboard)
        s.stayers = aboard;
    const int passengers = aboard - s.stayers;

    // Repair and rearm at home.
    const float share = healthShare(heli);
    if (hasHome && s.mission != MissionRepair && s.mission != MissionUnload && t > s.repairAgain
        && (share < retreatShare(heli) || (s.role == RoleAttack && outOfAmmo(heli))))
        setMission(bot, heli, s, MissionRepair, share < retreatShare(heli) ? "damaged" : "out of ammunition");
    if (s.mission == MissionRepair)
    {
        c = landAt(home, cruise);
        if (s.landed && flatDistance(position, home) < 30.0f
            && ((share > 0.95f && !outOfAmmo(heli)) || t - s.landedSince > 90.0))
        {
            s.repairAgain = t + 120.0;   // no repair or no ammunition here: back to the fight a while
            setMission(bot, heli, s, MissionNone, share > 0.95f ? "repaired" : "repair given up after 90 s");
        }
        return true;
    }

    // Outside the combat area: back in, towards home or the goal.
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (terrain && !terrain->isInsideCombatAreaAt(bot->getPlayer(), position)
        && !terrain->isInsideCombatAreaAt(bot->getPlayer(), asked) && hasHome)
    {
        c = Command();
        c.point = home;
        c.cruise = cruise;
        if (autoControllerLogDue(0x48450000u + static_cast<unsigned int>(bot->getBotId()), 5.0))
            event(bot, heli, "outside the combat area, sent further out: heading home");
        return true;
    }

    // A player aboard says "get out": down at the nearest safe zone, only he gets out (lot H6).
    if (s.role == RoleTransport && s.mission != MissionUnload && !s.landed && playerSaysOut(bot, heli))
    {
        int unsafe = 0;
        Vec3 zone;
        if (findLandingZone(bot, heli, position, position, zone, unsafe, true, -1, 0, 5))
        {
            s.lz = zone;
            s.lzValid = true;
            s.lzFor = zone;
            s.lzRetry = t + 10.0;
            event(bot, heli, "a player aboard wants out: landing at %.0f %.0f", zone.x, zone.z);
            setMission(bot, heli, s, MissionUnload, "a player wants out");
            s.dropHere = true;
            s.lzSide = 2;
            s.lzStage = 2;
            s.stageSince = t;
        }
    }

    // Drop passengers near the goal.
    // The last point of the bot's waypoints: a strategic route has several, and only its end is a goal.
    Vec3 goal = asked;
    if (WaypointList* const waypoints = bot->getWaypoints())
    {
        if (waypoints->getId() == 6)
        {
            std::list<Vec3> points;
            static_cast<WPAltitudeMoveTo*>(waypoints)->getCoords(points);
            if (!points.empty())
                goal = points.back();
        }
        else
            waypoints->getGoalPoint(goal);
    }
    // Carrying bots: their squad's objective, not the pilot's orders (the same with an AI or a human
    // commander: the squad's mission).
    Vec3 theirs;
    const bool deliver = passengers > 0 && s.role != RoleAttack && passengerGoal(bot, heli, theirs);
    if (deliver)
        goal = theirs;
    // What a soldier sees of this transport when rating its seats (BBChange, lot H4).
    if (s.role == RoleTransport)
    {
        HeliPlan& plan = heliPlans()[heli];
        plan.at = t;
        plan.hasGoal = deliver;
        plan.goal = goal;
        const bool coming = s.mission == MissionPickup;
        plan.pickupId = coming ? s.pickupId : -1;
        plan.squad = coming ? (s.pickupSquad ? s.pickupSquad : squadOfPlayer(s.pickupId, side)) : 0;
    }
    if (s.mission == MissionNone && passengers > 0 && s.role != RoleAttack
        && (deliver || flatDistance(asked, goal) < 80.0f) && flatDistance(position, goal) < 700.0f
        && !(t - s.droppedAt < 60.0 && flatDistance(goal, s.dropGoal) < 100.0f))
    {
        if ((!s.lzValid || flatDistance(s.lzFor, goal) > 30.0f) && t > s.lzRetry)
        {
            int unsafe = 0;
            const bool sameGoal = flatDistance(s.lzFor, goal) < 30.0f;
            const Vec3 toward = hasHome ? home : position;
            s.lzValid = findLandingZone(bot, heli, goal, toward, s.lz, unsafe, false)
                || findLandingZone(bot, heli, goal, toward, s.lz, unsafe, true);
            s.lzFor = goal;
            s.lzRetry = t + 10.0;
            if (s.lzValid)
                event(bot, heli, "landing zone %.0f %.0f %.0f, %.0f m from the goal", s.lz.x, s.lz.y, s.lz.z,
                      flatDistance(s.lz, goal));
            else if (!sameGoal)
                event(bot, heli, "no safe landing zone within 340 m of the goal %.0f %.0f (%d flat ones near enemies): "
                      "holding back 500 m, retry every 10 s", goal.x, goal.z, unsafe);
        }
        if (!s.lzValid)
        {
            // Wait over a friendly base within 2 km of the goal, else out of reach on the side of home.
            const std::vector<Base>& bases = basesOf(bot);
            const Base* wait = 0;
            for (std::size_t i = 0; i < bases.size(); ++i)
                if (flatDistance(bases[i].position, goal) < 2000.0f && (!wait || flatDistance(bases[i].position, goal) < flatDistance(wait->position, goal)))
                    wait = &bases[i];
            if (wait && flatDistance(wait->position, goal) > 300.0f && flatDistance(wait->position, goal) < 800.0f)
            {
                c = Command();
                c.point = wait->position;
                c.arrive = 60.0f;
                c.cruise = transitCruise(s, cruise);
                c.hold = c.cruise;
                return true;
            }
            // Close to the goal (400 m), on the side away from the nearest threat, else where it comes
            // from: going back 500 m towards home (the sea at Wake) made the passengers jump.
            const Threats near = threatsAround(bot, goal, 600.0f);
            Vec3 from = near.nearest < 600.0f ? make(2.0f * goal.x - near.nearestPosition.x, 0.0f, 2.0f * goal.z - near.nearestPosition.z) : position;
            float ux = from.x - goal.x, uz = from.z - goal.z;
            const float l = std::sqrt(ux * ux + uz * uz);
            if (l > 1.0f) { ux /= l; uz /= l; } else { ux = 1.0f; uz = 0.0f; }
            c = Command();
            c.point = make(goal.x + ux * 400.0f, 0.0f, goal.z + uz * 400.0f);
            c.arrive = 30.0f;
            c.cruise = transitCruise(s, cruise);
            c.hold = c.cruise;
            return true;
        }
        if (s.lzValid)
            setMission(bot, heli, s, MissionUnload, "passengers aboard near the goal");
    }
    if (s.mission == MissionNone && deliver && flatDistance(position, goal) >= 700.0f
        && !(t - s.droppedAt < 60.0 && flatDistance(goal, s.dropGoal) < 100.0f))
    {
        if (autoControllerLogDue(0x48470000u + static_cast<unsigned int>(bot->getBotId()), 20.0))
            event(bot, heli, "carrying %d to their objective %.0f %.0f, %.0f m", passengers, goal.x, goal.z, flatDistance(position, goal));
        c = Command();
        c.point = goal;
        c.arrive = 0.0f;
        c.cruise = transitCruise(s, cruise);
        c.clearance = 0.6f * c.cruise;
        c.hold = transitHold(s, cruise);
        return true;
    }

    // Pick-ups: asked for on the radio, swimmers, soldiers far from their objective.
    if (s.role == RoleTransport)
        transportTick(bot, heli, s, passengers, vehicle);
    if (s.mission == MissionPickup)
        return pickupCommand(bot, heli, s, c, cruise);
    if (s.mission == MissionUnload)
    {
        // A pilot's pattern: fast at cruise to the zone, a survey pass over it, a fast descending turn
        // to 12 m, a fast final braking onto it. Already low near a zone known safe: straight in.
        const float lzDistance = flatDistance(position, s.lz);
        const float high = transitCruise(s, cruise);
        // Everybody jumped before the touchdown: nothing to land for.
        if (passengers == 0 && !s.dropHere && !(s.landed && lzDistance < 25.0f))
        {
            s.droppedAt = t;
            s.dropGoal = s.lzFor;
            setMission(bot, heli, s, s.role == RoleTransport && hasHome ? MissionReturn : MissionNone,
                       "passengers jumped: no landing");
            return false;
        }
        // Enemies within 500 m of the zone: the survey from 150 m on the far side from the nearest,
        // then the final from there; never over them.
        if (s.lzSide == 0 && lzDistance < 900.0f)
        {
            const Threats near = threatsAround(bot, s.lz, 500.0f);
            s.lzSide = 2;
            if (near.nearest < 500.0f)
            {
                float ax = s.lz.x - near.nearestPosition.x, az = s.lz.z - near.nearestPosition.z;
                const float al = std::sqrt(ax * ax + az * az);
                if (al > 1.0f)
                {
                    ax /= al; az /= al;
                    const float ex = s.lz.x + ax * 150.0f, ez = s.lz.z + az * 150.0f;
                    if (aixrun::inside(bot, make(ex, 0.0f, ez), s.lz))
                    {
                        s.lzEntry = make(ex, groundAt(ex, ez), ez);
                        s.lzSide = 1;
                        event(bot, heli, "enemy %.0f m from the zone: survey from the far side, %.0f %.0f", near.nearest, ex, ez);
                    }
                }
            }
        }
        if (s.lzSide == 1 && s.lzStage == 0 && flatDistance(position, s.lzEntry) < 60.0f)
        {
            s.lzStage = 2;
            s.stageSince = t;
            event(bot, heli, "survey from the far side at %.0f m: final over %.0f m", agl(position), lzDistance);
        }
        if (s.lzStage == 0 && agl(position) < 45.0f && lzDistance > 120.0f && lzDistance < 400.0f && landingSafe(bot, s.lz))
        {
            s.lzStage = 2;
            s.stageSince = t;
            event(bot, heli, "low near a safe zone: straight-in final from %.0f m", lzDistance);
        }
        if (s.lzStage == 0 && s.lzSide != 1 && lzDistance < 60.0f)
        {
            // Over the zone: the survey. Clear: the turn starts, to a point 130 m out on the side away
            // from the nearest anti-air (else to the right), the final coming back over 130 m.
            const Vec3& v = heli->getMobile()->getSpeed();
            float dx = v.x, dz = v.z;
            const float l = std::sqrt(dx * dx + dz * dz);
            if (l > 1.0f) { dx /= l; dz /= l; } else { dx = 1.0f; dz = 0.0f; }
            const float aa = aixrun::antiAirSide(bot, position, dx, dz);
            const float sideSign = aa != 0.0f ? -aa : 1.0f;
            const float ex = s.lz.x + (dx * 0.5f + dz * sideSign * 0.87f) * 130.0f;
            const float ez = s.lz.z + (dz * 0.5f - dx * sideSign * 0.87f) * 130.0f;
            s.lzEntry = make(ex, groundAt(ex, ez), ez);
            s.lzStage = 1;
            s.stageSince = t;
            event(bot, heli, "survey pass over the zone at %.0f m: clear, descending turn to %.0f %.0f", agl(position), ex, ez);
        }
        if (s.lzStage == 1 && (flatDistance(position, s.lzEntry) < 35.0f || t - s.stageSince > 15.0))
        {
            s.lzStage = 2;
            s.stageSince = t;
            event(bot, heli, "final: %.0f m out, %.0f m above the ground", lzDistance, agl(position));
        }
        if (s.lzStage == 0)
        {
            c = Command();
            c.point = s.lzSide == 1 ? s.lzEntry : s.lz;
            c.arrive = 0.0f;
            c.clearance = 0.6f * high;
            c.cruise = high;
            c.hold = high;
        }
        else if (s.lzStage == 1)
        {
            c = Command();
            c.point = s.lzEntry;
            c.arrive = 20.0f;
            c.clearance = 10.0f;
            c.cruise = 12.0f;
            c.hold = 12.0f;
            c.heightSet = true;
            c.height = s.lzEntry.y + 12.0f;
            c.fastDescent = true;
        }
        else
        {
            c = landAt(s.lz, 12.0f);
            c.clearance = 8.0f;
            c.fastDescent = true;
        }
        const bool onZone = s.landed && flatDistance(position, s.lz) < 25.0f;
        if (!onZone && t > s.lzCheck)
        {
            s.lzCheck = t + 2.0;
            if (!landingSafe(bot, s.lz, true))
            {
                const Threats why = threatsAround(bot, s.lz, 150.0f);
                event(bot, heli, "zone %.0f %.0f hot: %d vehicles (nearest %s at %.0f m), nearest soldier at %.0f m",
                      s.lz.x, s.lz.z, why.vehicles, why.vehicleName.c_str(), why.nearestVehicle, why.nearestSoldier);
                hotSpots().push_back(std::make_pair(s.lz, t + 60.0));
                s.lzValid = false;
                s.lzRetry = 0.0;
                s.lzFor = make(1.0e6f, 0.0f, 1.0e6f);
                setMission(bot, heli, s, MissionNone, "landing zone hot: looking for another");
                c = Command();
                c.point = make(position.x, position.y, position.z);
                c.cruise = cruise;
                c.hold = cruise;
                return true;
            }
        }
        if (onZone && healthShare(heli) < s.hpAtLand - 0.1f)
        {
            unloading().erase(vehicle);
            s.droppedAt = t;
            s.dropGoal = s.lzFor;
            setMission(bot, heli, s, MissionNone, "hit on the ground: taking off");
            return false;
        }
        if (onZone)
        {
            unloading()[vehicle] = t + 1.5;
            if (s.landedSince > 0.0 && t - s.landedSince > 0.5 && !s.dropHere)
                putPassengersOut(bot, heli);
            const double landedFor = t - s.landedSince;
            const bool done = s.dropHere ? (humansAboard(heli, side) == 0 && landedFor > 2.0) || landedFor > 20.0
                : passengers == 0 || (landedFor > 6.0 && t - s.passengerChange > 8.0) || landedFor > 30.0 || goGoGo(bot, heli);
            if (done)
            {
                unloading().erase(vehicle);
                s.droppedAt = t;
                s.dropGoal = s.lzFor;
                if (!s.dropHere)
                    s.stayers += passengers;
                setMission(bot, heli, s, s.role == RoleTransport && hasHome ? MissionReturn : MissionNone,
                           passengers == 0 ? "everybody out" : "the rest stays aboard");
            }
        }
        else if (t - s.missionSince > 120.0)
            setMission(bot, heli, s, MissionNone, "could not land in 2 min");
        return true;
    }

    // An empty transport goes home and waits for passengers there.
    if (s.role == RoleTransport && hasHome && s.mission == MissionNone && passengers == 0 && t > s.waitAgain)
    {
        s.parkChosen = false;
        setMission(bot, heli, s, MissionReturn, "empty: waits at home");
    }
    if (s.mission == MissionReturn)
    {
        // Damaged: its pad (repairs). Else any free spot of the base on the soldiers' navmesh (the
        // whole carrier deck), within 80 m of the pad.
        if (!s.parkChosen)
        {
            s.parkChosen = true;
            s.park = home;
            int map = -1, equipment = 0;
            IAIObject* const body = bot->getPlayer()->getSoldier();
            Information* const soldier = body ? informationManager->getInformation(body->getInformation(side)) : 0;
            if (soldier && soldier->getMobile() && soldier->getUnit())
            {
                map = soldier->getMobile()->getVehicleNumber();
                equipment = soldier->getUnit()->getEquipmentType();
            }
            // Nobody on foot within 200 m of home (a pad on a small island): the friendly base with the
            // most soldiers on foot, if any.
            Vec3 pad = home;
            if (friendsOnFootWithin(bot, home, 200.0f) == 0)
            {
                const std::vector<Base>& bases = basesOf(bot);
                int most = 0;
                for (std::size_t i = 0; i < bases.size(); ++i)
                {
                    // Spread out: 5 soldiers less per other transport waiting there (lot H5).
                    const int there = friendsOnFootWithin(bot, bases[i].position, 150.0f)
                        - 5 * transportsNear(side, bases[i].position, 150.0f, static_cast<int>(vehicle));
                    if (there > most) { most = there; pad = bases[i].position; }
                }
                if (most > 0)
                    event(bot, heli, "nobody at home: waits at the base %.0f %.0f (%d on foot)", pad.x, pad.z, most);
            }
            Vec3 spot;
            int unsafe = 0;
            if (map >= 0 && parkingSpot(bot, heli, pad, map, equipment, spot))
                s.park = spot;
            else if (flatDistance(pad, home) > 5.0f && findLandingZone(bot, heli, pad, position, spot, unsafe, true, map, equipment, 4))
                s.park = spot;
            if (flatDistance(s.park, home) > 5.0f)
                event(bot, heli, "parking at %.0f %.0f %.0f, %.0f m from its pad", s.park.x, s.park.y, s.park.z, flatDistance(s.park, home));
        }
        c = landAt(s.park, cruise);
        if (s.landed && flatDistance(position, s.park) < 30.0f)
        {
            const double landedFor = t - s.landedSince;
            callGetIn(bot, heli, s);
            // Leaves full; or 8 s after the last one got in with nobody on foot within 40 m; 45 s at most.
            const bool coming = friendsOnFootWithin(bot, position, 40.0f) > 0;
            if (passengers > 0 && goGoGo(bot, heli))
                setMission(bot, heli, s, MissionNone, "go go go");
            else if (passengers > 0 && (freeSeatsOf(heli, side) == 0 || (t - s.passengerChange > 8.0 && !coming) || t - s.passengerChange > 45.0))
                setMission(bot, heli, s, MissionNone, "passengers aboard");
            (void)landedFor;
        }
        else if (passengers > 0 && flatDistance(position, s.park) > 150.0f)
            setMission(bot, heli, s, MissionNone, "picked up on the way");
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// Entry points

// Enemies on the ground close by, looked for twice a second; logged when it changes.
inline void updateThreat(Bot* bot, Information* heli, State& s)
{
    const double t = now();
    if (t < s.threatCheck)
        return;
    s.threatCheck = t + 0.5;
    const Vec3 position = heli->getPosition();
    const Threats around = threatsAround(bot, position, 400.0f);
    const bool threatened = around.vehicles > 0 || around.nearestSoldier < 200.0f;
    const int aaSeen = antiAirSeeing(bot, position, 1200.0f);
    if ((aaSeen > 0) != (s.aaSeen > 0))
        event(bot, heli, aaSeen > 0 ? "%d enemy anti-air in sight within 1200 m: low and fast, behind the terrain"
                                    : "no anti-air in sight any more%s", aaSeen, "");
    s.aaSeen = aaSeen;
    const Base* base = baseAt(bot, position);
    s.atSafeBase = base && !threatened && aaSeen == 0;
    if (threatened != s.threatened)
        event(bot, heli, threatened ? "enemies below (%d vehicles, %d anti-air, %d soldiers; nearest vehicle %s at %.0f m): staying high"
                                    : "no enemy below any more", around.vehicles, around.antiAir, around.soldiers,
              around.vehicleName.c_str(), around.nearestVehicle);
    s.threatened = threatened;
}

// HeliControl::moveToPoint: every helicopter movement statement.
inline int moveToPoint(Bot* bot, Information* heli, const Vec3& point, float height)
{
    State& s = stateOf(bot, heli);
    s.target = 0xFFFFFFFFu;
    s.phase = PhaseNone;
    updateThreat(bot, heli, s);
    Command c;
    if (!missionCommand(bot, heli, s, point, c))
    {
        c.point = point;
        c.arrive = 8.0f;
        c.clearance = height > 8.0f ? height : 8.0f;
        // The plan's goals sit 20 m above the ground: hold well above, at cruise with enemies below,
        // low where anti-air sees it.
        c.cruise = transitCruise(s, cruiseHeight(heli, s.role));
        c.hold = transitHold(s, cruiseHeight(heli, s.role));
        if (point.y > -9000.0f)
        {
            c.heightSet = true;
            c.height = point.y;
        }
    }
    fly(bot, heli, s, c);
    return 1;
}

inline float standoffDistance(WeaponInfo* weapon, bool air)
{
    float distance = weapon->getStandoffRange() > 0.0f ? weapon->getStandoffRange() : 0.7f * weapon->getMaxRange();
    return air ? clampf(distance, 80.0f, 600.0f) : clampf(distance, 80.0f, 1500.0f);
}

inline void setPhase(Bot* bot, Information* heli, State& s, Phase phase, const char* why)
{
    event(bot, heli, "attack %u: %s -> %s (%s)", s.target, phaseName(s.phase), phaseName(phase), why);
    s.phase = phase;
    s.phaseSince = now();
    s.choose = phase == PhaseApproach || phase == PhaseBreak;
}

// Lowest height above the ground here (from `low` to 150 m) from which the target is in sight; < 0 when none.
inline float sightHeight(const Vec3& from, const Vec3& target, float low)
{
    const float g = groundAt(from.x, from.z);
    const Vec3 aim = make(target.x, target.y + 2.0f, target.z);
    for (float h = low; h <= 150.0f; h += 10.0f)
        if (sightClear(make(from.x, g + h, from.z), aim))
            return h;
    return -1.0f;
}

// EntryHeliAimAt: the pilot attacks `target` with `weapon`; `steering` is the world direction the
// nose must point for the weapon to hit (the retail ballistic solution), `pitchRate` its change.
inline int attack(Bot* bot, Information* heli, Information* target, WeaponInfo* weapon, const Vec3& steering,
                  float pitchRate)
{
    State& s = stateOf(bot, heli);
    updateThreat(bot, heli, s);
    Command c;
    if (missionCommand(bot, heli, s, target->getPosition(), c))
    {
        fly(bot, heli, s, c);
        return 1;
    }
    const double t = now();
    const Vec3 position = heli->getPosition();
    const Vec3 goal = target->getPosition();
    const unsigned int id = target->getHandle();
    const bool air = target->isOfType(ITAir);
    const float wanted = standoffDistance(weapon, air);
    const float range = flatDistance(position, goal);
    const float cruise = cruiseHeight(heli, s.role);
    IPIUnit* const unit = heli->getUnit();
    const bool missile = unit && unit->getMissileLockStatus() == 2;

    if (s.target != id || s.phase == PhaseNone)
    {
        s.target = id;
        s.attempt = 0;
        s.bearing = std::atan2(position.z - goal.z, position.x - goal.x);
        s.phase = PhaseNone;
        setPhase(bot, heli, s, range < 1.15f * wanted && sightHeight(position, goal, 35.0f) >= 0.0f ? PhaseEngage : PhaseApproach,
                 "new target");
    }
    if (missile && s.phase == PhaseEngage)
        setPhase(bot, heli, s, PhaseBreak, "missile in flight");

    switch (s.phase)
    {
    case PhaseApproach:
    {
        if (s.choose)
        {
            s.choose = false;
            // A standoff point on a bearing near the current one, inside the combat area.
            static const float offsets[5] = { 0.0f, 0.6f, -0.6f, 1.2f, -1.2f };
            bool placed = false;
            for (int i = 0; i < 5 && !placed; ++i)
            {
                float x, z;
                aixheli::standoff(goal.x, goal.z, s.bearing + offsets[i], wanted, x, z);
                const Vec3 point = make(x, groundAt(x, z), z);
                if (aixrun::inside(bot, point, goal))
                {
                    s.phasePoint = point;
                    s.bearing += offsets[i];
                    placed = true;
                }
            }
            if (!placed)
                s.phasePoint = make(position.x, position.y, position.z);
            event(bot, heli, "attack %u: standoff point %.0f %.0f, %.0f m from the target (weapon range %.0f)", id,
                  s.phasePoint.x, s.phasePoint.z, wanted, weapon->getMaxRange());
        }
        c.point = s.phasePoint;
        c.arrive = 40.0f;
        c.cruise = transitCruise(s, cruise);   // high against guns and launchers, low against anti-air
        c.clearance = 0.6f * c.cruise;
        c.hold = c.cruise;
        if (flatDistance(position, s.phasePoint) < 120.0f || (range < 1.15f * wanted && sightHeight(position, goal, 35.0f) >= 0.0f))
            setPhase(bot, heli, s, PhaseEngage, "in position");
        else if (t - s.phaseSince > 45.0)
            setPhase(bot, heli, s, PhaseEngage, "approach too long");
        break;
    }
    case PhaseEngage:
    {
        float sight = air ? 35.0f : sightHeight(position, goal, 35.0f);
        if (sight < 0.0f)
        {
            // No clear line on the height map (statics, trees): fire from 80 m all the same, the weapon's
            // own gates decide; logged once per target with where the line is cut.
            if (s.sightLogged != id)
            {
                s.sightLogged = id;
                const float g = groundAt(position.x, position.z);
                const Vec3 from = make(position.x, g + 80.0f, position.z);
                const float dx = goal.x - from.x, dy = goal.y + 2.0f - from.y, dz = goal.z - from.z;
                float cut = -1.0f, cutY = 0.0f, cutG = 0.0f;
                for (int i = 1; i <= 60 && cut < 0.0f; ++i)
                {
                    const float f = static_cast<float>(i) / 60.0f;
                    const float y = from.y + dy * f, gr = groundAt(from.x + dx * f, from.z + dz * f);
                    if (y - gr < 1.0f) { cut = f * range; cutY = y; cutG = gr; }
                }
                event(bot, heli, "attack %u: no clear line; target %.0f %.0f %.0f (%.1f m above the map), %.0f m away, "
                      "from 80 m cut at %.0f m (line %.0f, map %.0f): firing from 80 m", id, goal.x, goal.y, goal.z,
                      goal.y - groundAt(goal.x, goal.z), range, cut, cutY, cutG);
            }
            sight = 80.0f;
        }
        // Rise until the target is in sight, nose on it. Fixed weapons: the nose-down aim carries the
        // helicopter towards the target (the BF2142 diving attack); a ground target is let come to 40 %
        // of the standoff, then the helicopter breaks away.
        c.point = position;
        c.arrive = 30.0f;
        c.speedCap = 12.0f;
        c.clearance = sight > 35.0f ? sight : 35.0f;
        c.cruise = c.clearance;
        c.heightSet = true;
        c.height = groundAt(position.x, position.z) + c.clearance;
        if (air)
            c.height = goal.y > c.height ? goal.y : c.height;
        c.hasFace = true;
        c.face = steering;
        c.aimPitch = true;
        c.aimY = steering.y;
        c.aimFeed = pitchRate;
        // Why the trigger fires or not: the nose against the firing line, the range, the tolerance.
        if (autoControllerLogDue(0x48460000u + static_cast<unsigned int>(bot->getBotId()), 1.0))
        {
            const Mat4& m = heli->getTransformation();
            const float sl = std::sqrt(steering.x * steering.x + steering.y * steering.y + steering.z * steering.z);
            const float dot = sl > 0.001f ? (m.m[8] * steering.x + m.m[9] * steering.y + m.m[10] * steering.z) / sl : 1.0f;
            event(bot, heli, "attack %u: engage, nose %.1f deg off the firing line (yaw err %.0f), range %.0f of %.0f, "
                  "allowed deviation %.3f, %.0f m above the ground", id, std::acos(clampf(dot, -1.0f, 1.0f)) * 57.29578f,
                  s.turn, range, weapon->getMaxRange(), weapon->getAllowedDeviation(), agl(position));
        }
        // The pilot presses the trigger itself (the plan's trigger never fired a pilot's rockets): the nose
        // within 3 deg of the firing line (or 8 m at the target), in range, ammunition left.
        {
            const Mat4& m = heli->getTransformation();
            const float sl = std::sqrt(steering.x * steering.x + steering.y * steering.y + steering.z * steering.z);
            const float dot = sl > 0.001f ? (m.m[8] * steering.x + m.m[9] * steering.y + m.m[10] * steering.z) / sl : 1.0f;
            const float error = std::acos(clampf(dot, -1.0f, 1.0f));
            const float allowed = std::atan2(8.0f, range > 1.0f ? range : 1.0f) > 0.0524f ? std::atan2(8.0f, range > 1.0f ? range : 1.0f) : 0.0524f;
            if (error < allowed && range < weapon->getMaxRange() && weapon->getAmmo() > 0)
            {
                FireRequest& f = fireRequests()[bot->getBotId()];
                if (now() > f.until + 1.0)
                    event(bot, heli, "attack %u: firing, nose %.1f deg off, range %.0f", id, error * 57.29578f, range);
                f.input = weapon->getWeaponFire();
                f.until = now() + 0.3;
            }
        }
        const float closest = air ? 80.0f : (0.4f * wanted > 80.0f ? 0.4f * wanted : 80.0f);
        if (range < closest)
            setPhase(bot, heli, s, PhaseBreak, "close in");
        else if (t - s.phaseSince > (air ? 12.0 : 15.0))
            setPhase(bot, heli, s, PhaseBreak, "time to move");
        else if (agl(position) < 15.0f)
            setPhase(bot, heli, s, PhaseBreak, "too low");
        break;
    }
    case PhaseBreak:
    {
        if (s.choose)
        {
            s.choose = false;
            // Sideways and back, away from the nearest enemy anti-air; low.
            float ux = position.x - goal.x, uz = position.z - goal.z;
            const float l = std::sqrt(ux * ux + uz * uz);
            if (l > 1.0f) { ux /= l; uz /= l; } else { ux = 1.0f; uz = 0.0f; }
            const float aa = aixrun::antiAirSide(bot, position, -ux, -uz);
            float sideSign = aa != 0.0f ? -aa : (s.attempt % 2 == 0 ? 1.0f : -1.0f);
            for (int k = 0; k < 2; ++k, sideSign = -sideSign)
            {
                const float x = position.x + uz * sideSign * 250.0f + ux * 150.0f;
                const float z = position.z - ux * sideSign * 250.0f + uz * 150.0f;
                s.phasePoint = make(x, groundAt(x, z), z);
                if (aixrun::inside(bot, s.phasePoint, goal))
                    break;
            }
        }
        c.point = s.phasePoint;
        c.arrive = 40.0f;
        c.cruise = transitCruise(s, cruise);
        c.clearance = 0.6f * c.cruise;
        c.hold = c.cruise;
        if (flatDistance(position, s.phasePoint) < 60.0f || t - s.phaseSince > 14.0)
        {
            ++s.attempt;
            s.bearing += (s.attempt % 2 == 0 ? 0.8f : -0.8f);
            setPhase(bot, heli, s, PhaseApproach, "broken away");
        }
        break;
    }
    default:
        c.point = position;
        break;
    }
    fly(bot, heli, s, c);
    return 1;
}

// ---------------------------------------------------------------------------------------------
// Recorder: a human pilot's flight, to compare the bots' with (twice a second, events between).

struct Recorded
{
    Recorded() : landed(true), since(0.0), peak(0.0f), peakAt(0.0), sawFrom(0.0f), vehicle(0xFFFFFFFFu) {}
    bool landed;
    double since;      // landed / took off at
    float peak;        // highest height above the ground in this flight
    double peakAt;
    float sawFrom;     // lowest height above the ground over the landing spot in the last minute (survey)
    unsigned int vehicle;
};

inline void recordPlayers()
{
    static double next = 0.0;
    const double t = now();
    if (t < next)
        return;
    next = t + 0.5;
    IAIPlayerFactory* const factory = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory);
    if (!factory)
        return;
    static std::map<int, Recorded> records;
    static std::map<int, std::vector<Vec3> > tracks;   // the last two minutes, for the survey
    for (int id = 0; id < 256; ++id)
    {
        IAIPlayer* const player = factory->getPlayerFromId(id);
        if (!player || player->getIsAIPlayer() || !player->getIsAlive())
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        if (!object)
            continue;
        const unsigned int handle = object->getInformation(player->getSide());
        Information* const heli = informationManager->getInformation(handle);
        if (!heli || !heli->isOfType(ITHelicopter) || !heli->isPrimary() || !heli->getMobile())
            continue;
        Recorded& r = records[id];
        std::vector<Vec3>& track = tracks[id];
        const Vec3 position = heli->getPosition();
        const Vec3& v = heli->getMobile()->getSpeed();
        const Mat4& m = heli->getTransformation();
        const float height = agl(position);
        const float hspeed = std::sqrt(v.x * v.x + v.z * v.z);
        float heading = std::atan2(m.m[8], m.m[10]) * 57.29578f;
        if (heading < 0.0f) heading += 360.0f;
        if (r.vehicle != handle)
        {
            r = Recorded();
            r.vehicle = handle;
            r.landed = height < 3.0f;
            r.since = t;
            track.clear();
            logLine("%.1f PLAYER %s takes %s at %.0f %.0f %.0f", t, player->getName().c_str(), heli->getName().c_str(),
                    position.x, position.y, position.z);
        }
        track.push_back(position);
        if (track.size() > 240)
            track.erase(track.begin());
        if (!r.landed && height > r.peak) { r.peak = height; r.peakAt = t; }

        const bool onGround = height < 3.0f && hspeed < 2.0f && std::fabs(v.y) < 1.0f;
        if (onGround && !r.landed)
        {
            // The spot: flatness over 10 m, roof or not, water, enemies near; the survey: lowest pass over it.
            float heights[9];
            heights[0] = groundAt(position.x, position.z);
            float lo = heights[0], hi = heights[0];
            for (int k = 0; k < 8; ++k)
            {
                const float a = 0.7853982f * static_cast<float>(k);
                heights[k + 1] = groundAt(position.x + std::cos(a) * 10.0f, position.z + std::sin(a) * 10.0f);
                lo = heights[k + 1] < lo ? heights[k + 1] : lo;
                hi = heights[k + 1] > hi ? heights[k + 1] : hi;
            }
            IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
            const float bare = terrain ? terrain->getTerrainAltitude(position.x, position.z) : heights[0];
            float passHeight = 1.0e9f;
            double passAt = 0.0;
            for (std::size_t i = 0; i + 30 < track.size(); ++i)   // passes more than 15 s before touchdown
                if (flatDistance(track[i], position) < 120.0f)
                {
                    const float h = track[i].y - groundAt(track[i].x, track[i].z);
                    if (h > 15.0f && h < passHeight) { passHeight = h; passAt = t - 0.5 * static_cast<double>(track.size() - i); }
                }
            logLine("%.1f PLAYER LANDED at %.0f %.0f %.0f: flight %.0f s, peak %.0f m above the ground %.0f s before; "
                    "spot flat within %.1f m over 10 m, %.1f m above the bare terrain, water %s; survey pass within 120 m: %s%.0f m, %.0f s before",
                    t, position.x, position.y, position.z, t - r.since, r.peak, t - r.peakAt, hi - lo, heights[0] - bare,
                    terrain && terrain->getWaterLevel(position.x, position.z) > heights[0] - 0.5f ? "yes" : "no",
                    passHeight < 1.0e8f ? "" : "none ", passHeight < 1.0e8f ? passHeight : 0.0f, passHeight < 1.0e8f ? t - passAt : 0.0);
            r.landed = true;
            r.since = t;
        }
        else if (!onGround && r.landed && height > 5.0f)
        {
            logLine("%.1f PLAYER TAKES OFF from %.0f %.0f %.0f after %.0f s on the ground", t, position.x, position.y,
                    position.z, t - r.since);
            r.landed = false;
            r.since = t;
            r.peak = height;
            r.peakAt = t;
        }
        logLine("%.1f PLAYER %s pos %.0f %.0f %.0f agl %.1f hs %.1f vy %.1f head %.0f pitch %.2f roll %.2f%s", t,
                heli->getName().c_str(), position.x, position.y, position.z, height, hspeed, v.y, heading, m.m[9], m.m[1],
                r.landed ? " landed" : "");
    }
}

// VehicleUrgencyCalculator: the value of a seat of a bot's transport for `bot`, as a factor of its
// speed (retail: 4 when its pilot's commander order is the bot's, else 2.5). Its squad being picked
// up: 8; going within 300 m of the bot's objective: 5, elsewhere 0.5; waiting: 4 for a bot whose
// objective is more than 700 m away, else 0.5 (no ride for a walk). False: retail.
inline bool seatFactor(Information* primary, Bot* bot, float& factor)
{
    if (!aixsettings::advancedFlight() || !primary || !bot)
        return false;
    const std::map<const Information*, HeliPlan>::const_iterator it = heliPlans().find(primary);
    if (it == heliPlans().end() || now() - it->second.at > 3.0 || now() < it->second.at)
        return false;
    const HeliPlan& plan = it->second;
    SquadCoordinator* const mine = squadOfPlayer(bot->getPlayerId(), bot->getSide());
    if ((plan.squad && mine == plan.squad) || plan.pickupId == bot->getPlayerId())
    {
        factor = 8.0f;
        return true;
    }
    Vec3 objective;
    if (!mine || !mine->getSquadMissionTargetPos(objective))
        return false;
    if (plan.hasGoal)
        factor = flatDistance(objective, plan.goal) < 300.0f ? 5.0f : 0.5f;
    else
        factor = flatDistance(objective, primary->getPosition()) > 700.0f ? 4.0f : 0.5f;
    return true;
}

// BBChange: a passenger (a seat without weapon) of a helicopter landed to drop it gets out.
inline bool dropsOff(Information* seat, int side)
{
    if (!seat || seat->isPrimary() || armed(seat))
        return false;
    const std::map<unsigned int, double>::const_iterator it = unloading().find(seat->getPrimaryObject(side));
    return it != unloading().end() && now() <= it->second;
}

}}}} // namespace dice::hfe::ai::aixheli
