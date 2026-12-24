#pragma once
// [CHOSEN, not recovered] AIX: ground-attack runs for planes (BBPFire3d modes 1 and 2).
// Retail flew straight at the target, could not get its nose down in time, passed over it and
// extended 500 m. A run now has phases: Extend (out past the entry point when too close),
// Position (to an entry point on a terrain-clear axis), Dive (the attack block flies and fires),
// Egress (climb away from the nearest enemy anti-air, then a new run). One run per bot.
#include <cmath>
#include <map>
#include "AixSense.h"
#include "AixSettings.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"   // [CHOSEN] AIX
#include "../../../../IO/Input/PlayerInput.h"   // [CHOSEN] AIX
#include "../AIBot/BotMain.h"
#include "../Main/InformationManager.h"
#include "../AIBot/AutoControllerLog.h"
#include "../AIPathFinding/AerialHeightMap/AerialHeightMap.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

#include "AixAttackRunMath.h"

namespace dice { namespace hfe { namespace ai { namespace aixrun {

enum Phase { PhaseNone = 0, PhaseExtend, PhasePosition, PhaseDive, PhaseEgress };

struct Run
{
    unsigned int target;
    int mode;
    Phase phase;
    float dirX, dirZ;      // horizontal unit vector from the target towards the entry point
    float distance;        // entry distance from the target
    Vec3 entry;
    Vec3 waypoint;
    float clearance;
    double phaseTime;
};

inline std::map<int, Run>& runs() { static std::map<int, Run> m; return m; }
inline std::map<long long, double>& blacklist() { static std::map<long long, double> m; return m; }
inline double now() { return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime(); }
inline long long key(int bot, unsigned int target) { return (static_cast<long long>(bot) << 32) | target; }

inline bool blacklisted(int bot, unsigned int target)
{
    std::map<long long, double>::iterator it = blacklist().find(key(bot, target));
    return it != blacklist().end() && now() < it->second;
}

// Highest point of terrain and statics (the aerial height map); very low without a map.
inline float ground(float x, float z)
{
    AerialHeightMap* const map = AerialHeightMap::m_instance;
    const float height = map ? map->getGroundHeight(x, z) : 9999.0f;
    return height > 9000.0f ? -10000.0f : height;
}

inline bool lineClear(const Vec3& from, const Vec3& to, float margin)
{
    for (int i = 0; i <= 30; ++i)
    {
        const float f = static_cast<float>(i) / 30.0f;
        const float x = from.x + (to.x - from.x) * f, y = from.y + (to.y - from.y) * f, z = from.z + (to.z - from.z) * f;
        if (y - ground(x, z) < margin)
            return false;
    }
    return true;
}

inline float flatDistance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

inline Vec3 make(float x, float y, float z) { Vec3 v; v.x = x; v.y = y; v.z = z; return v; }

// Inside the combat area of this bot's player, with 150 m to spare towards the target (a plane
// overshoots its waypoint); a point outside it makes the plan fly the plane back, endlessly.
inline bool inside(Bot* bot, const Vec3& point, const Vec3& target)
{
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (!terrain->isInsideCombatAreaAt(bot->getPlayer(), point))
        return false;
    const float dx = point.x - target.x, dz = point.z - target.z;
    const float length = std::sqrt(dx * dx + dz * dz);
    if (length < 1.0f)
        return true;
    const Vec3 beyond = make(point.x + dx / length * 150.0f, point.y, point.z + dz / length * 150.0f);
    return terrain->isInsideCombatAreaAt(bot->getPlayer(), beyond);
}

// Side (+1 / -1) of the nearest enemy anti-air within 1.5 km relative to a heading; 0 when none.
inline float antiAirSide(Bot* bot, const Vec3& self, float headX, float headZ)
{
    std::vector<unsigned int> found;
    aixsense::EnemyArmedPred antiAir(bot->getSide(), true);
    aixsense::environment()->getObjectsWithinRadius(found, self, 1500.0f, bot->getSide(), true, &antiAir);
    float bestSq = 1.0e12f, sign = 0.0f;
    for (std::size_t i = 0; i < found.size(); ++i)
        if (Information* const site = informationManager->getInformation(found[i]))
        {
            const float dx = site->getPosition().x - self.x, dz = site->getPosition().z - self.z;
            if (dx * dx + dz * dz < bestSq)
            {
                bestSq = dx * dx + dz * dz;
                sign = headZ * dx - headX * dz > 0.0f ? 1.0f : -1.0f;
            }
        }
    return sign;
}

// Picks an attack axis: 8 directions around the target, nearest to the plane's side first, each
// checked against the height map from the entry point to the pull-out point with 40 m margin; a
// gun run may steepen to 30 deg. False when every axis is blocked.
static int s_blockedByTerrain = 0, s_blockedByArea = 0;   // [CHOSEN] AIX diagnostics (temporary)

inline bool chooseAxis(Bot* bot, Run& run, const Vec3& self, const Vec3& target, int mode, float range, float bombAltitude)
{
    const bool bomb = mode == 2;
    const float release = bombAltitude > 0.0f ? bombAltitude : 120.0f;
    float distance = bomb ? 1500.0f : 1.3f * range;
    if (!bomb) distance = distance < 600.0f ? 600.0f : (distance > 1100.0f ? 1100.0f : distance);
    const float base = std::atan2(self.z - target.z, self.x - target.x);
    static const float offsets[8] = { 0.0f, 0.785f, -0.785f, 1.571f, -1.571f, 2.356f, -2.356f, 3.142f };
    const int heights = bomb ? 1 : 2;
    for (int shrink = 0; shrink < 4; ++shrink, distance *= 0.75f)   // nearer entries if the area is small
    for (int h = 0; h < heights; ++h)
    {
        float height = bomb ? release + 100.0f : (h == 0 ? 200.0f : 350.0f);
        if (!bomb && height > 0.577f * distance) height = 0.577f * distance;
        for (int i = 0; i < 8; ++i)
        {
            const float angle = base + offsets[i];
            const float dx = std::cos(angle), dz = std::sin(angle);
            const Vec3 entry = make(target.x + dx * distance, target.y + height, target.z + dz * distance);
            const Vec3 pull = bomb ? make(target.x - dx * 300.0f, target.y + release, target.z - dz * 300.0f)
                                   : make(target.x + dx * 200.0f, target.y + 80.0f, target.z + dz * 200.0f);
            const bool clear = lineClear(entry, pull, 25.0f);
            const bool in = clear && inside(bot, entry, target);
            if (!clear) ++s_blockedByTerrain; else if (!in) ++s_blockedByArea;
            if (clear && in)
            {
                run.dirX = dx; run.dirZ = dz; run.distance = distance; run.entry = entry;
                return true;
            }
        }
    }
    return false;
}

inline void setPhase(int botId, Run& run, Phase phase)
{
    run.phase = phase;
    run.phaseTime = now();
    autoControllerAiLog("attack run bot %d: phase %d target %u entry (%.0f %.0f %.0f)", botId, phase, run.target,
        run.entry.x, run.entry.y, run.entry.z);   // [CHOSEN] AIX diagnostics (temporary)
}

// Advances the run of this bot against this target; the caller fires while it returns PhaseDive.
inline Phase update(Bot* bot, Information* self, unsigned int targetId, Information* target, int mode,
                    float range, float bombAltitude)
{
    const int botId = bot->getBotId();
    Run& run = runs()[botId];
    const Vec3& position = self->getPosition();
    const Vec3& goal = target->getPosition();
    const Mat4& transform = self->getTransformation();
    float headX = transform.m[8], headZ = transform.m[10];
    const float headLength = std::sqrt(headX * headX + headZ * headZ);
    if (headLength > 0.001f) { headX /= headLength; headZ /= headLength; }
    const float along = flatDistance(position, goal);
    float toX = goal.x - position.x, toZ = goal.z - position.z;
    if (along > 0.001f) { toX /= along; toZ /= along; }
    const float facing = headX * toX + headZ * toZ;
    const double time = now();

    if (blacklisted(botId, targetId))
        return PhaseNone;   // dropped: retail approach until the target changes
    if (run.target == targetId && run.mode != mode && (run.phase == PhaseDive || run.phase == PhaseEgress))
        run.mode = mode;   // a weapon change mid-run keeps the run
    if (run.target != targetId || run.mode != mode || run.phase == PhaseNone)
    {
        run.target = targetId;
        run.mode = mode;
        if (!chooseAxis(bot, run, position, goal, mode, range, bombAltitude))
        {
            blacklist()[key(botId, targetId)] = time + 30.0;
            run.phase = PhaseNone;
            autoControllerAiLog("attack run bot %d: no clear axis on target %u (%.0f m), dropped 30 s; axes blocked by terrain %d, by area %d",
                botId, targetId, along, s_blockedByTerrain, s_blockedByArea);
            s_blockedByTerrain = s_blockedByArea = 0;
            return PhaseNone;
        }
        setPhase(botId, run, along > run.distance + 200.0f ? PhasePosition : PhaseExtend);
        run.waypoint = run.entry;
    }

    switch (run.phase)
    {
    case PhaseExtend:
        run.waypoint = make(run.entry.x + run.dirX * 600.0f, run.entry.y, run.entry.z + run.dirZ * 600.0f);
        if (!inside(bot, run.waypoint, goal))
            run.waypoint = run.entry;
        run.clearance = 150.0f;
        if (flatDistance(position, run.waypoint) < 350.0f || time - run.phaseTime > 30.0)
            setPhase(botId, run, PhasePosition);
        break;
    case PhasePosition:
        // Near the entry point but not yet facing the target (it came from the extend point, outwards):
        // turn towards the target at entry height; the dive starts only nose-on (35 deg).
        run.waypoint = flatDistance(position, run.entry) < 450.0f ? make(goal.x, run.entry.y, goal.z) : run.entry;
        run.clearance = 150.0f;
        if (along <= 1.15f * run.distance && facing > 0.82f)
            setPhase(botId, run, PhaseDive);
        else if (along < 0.5f * run.distance && facing < 0.5f)
            setPhase(botId, run, PhaseExtend);
        else if (time - run.phaseTime > 45.0)
            run.phase = PhaseNone;   // a new axis next frame
        break;
    case PhaseDive:
    {
        const float altitude = position.y - ground(position.x, position.z);
        const bool pullOut = mode != 2 ? (altitude < 80.0f || along < 200.0f) : along < 150.0f;
        if (pullOut || (facing < 0.0f && time - run.phaseTime > 3.0) || time - run.phaseTime > 15.0)
        {
            const float side = antiAirSide(bot, position, headX, headZ);
            const float turn = side != 0.0f ? -side : 1.0f;   // away from the AA, else either way
            static const float angles[6] = { 0.698f, 1.396f, 2.094f, -0.698f, -1.396f, -2.094f };
            bool placed = false;
            for (int k = 0; k < 12 && !placed; ++k)
            {
                const float angle = angles[k % 6] * turn;
                const float reach = k < 6 ? 1300.0f : 800.0f;
                const float outX = headX * std::cos(angle) - headZ * std::sin(angle);
                const float outZ = headX * std::sin(angle) + headZ * std::cos(angle);
                const float x = position.x + outX * reach, z = position.z + outZ * reach;
                const float floor = ground(x, z) > goal.y ? ground(x, z) : goal.y;
                const Vec3 point = make(x, floor + 200.0f, z);
                if (inside(bot, point, goal))
                {
                    run.waypoint = point;
                    placed = true;
                }
            }
            if (!placed)   // no room anywhere: climb back over the target
                run.waypoint = make(goal.x, goal.y + 300.0f, goal.z);
            setPhase(botId, run, PhaseEgress);
        }
        break;
    }
    case PhaseEgress:
        run.clearance = 200.0f;
        if (along > 1000.0f || time - run.phaseTime > 20.0)
            run.phase = PhaseNone;   // the next frame chooses a new axis from where the plane now is
        break;
    default:
        break;
    }
    return run.phase;
}

// A target under attack (position or dive) keeps twice its urgency, so the fire behaviour does not
// switch target or weapon mid-run (retail re-chose every few seconds; a run never finished).
inline float commitBonus(int botId, unsigned int target, float score)
{
    std::map<int, Run>::const_iterator it = runs().find(botId);
    if (it == runs().end() || it->second.target != target)
        return score;
    const Phase phase = it->second.phase;
    return phase == PhaseExtend || phase == PhasePosition || phase == PhaseDive ? score * 2.0f : score;
}

// The run steering the plane's movement statement, if one is active against this object.
inline const Run* active(int botId, unsigned int object)
{
    std::map<int, Run>::const_iterator it = runs().find(botId);
    if (it == runs().end() || it->second.target != object)
        return 0;
    const Phase phase = it->second.phase;
    return phase == PhaseExtend || phase == PhasePosition || phase == PhaseEgress ? &it->second : 0;
}

// [CHOSEN, not recovered] AIX: after the plan, every frame, for a jet pilot.
//  - afterburner (PISprint; the game ignores it on a vehicle without sprintFactor) while
//    extending or egressing, outside the combat area, or with a missile in flight on it;
//  - in a bomb dive, the gun as well, on its own fire button, when its line passes near the
//    target (gunOnTarget) and it is in range. Skipped when the gun shares the bombs' button or needs a
//    weapon-select (switching would undo the bombs' selection).
inline void planeExtras(Bot* bot, Information* jet, io::PlayerInput* input)
{
    static std::map<int, int> s_gunHeld;   // bot -> fire input held by us, or absent
    const int botId = bot->getBotId();
    std::map<int, Run>::const_iterator it = runs().find(botId);
    const Run* const run = it != runs().end() && it->second.phase != PhaseNone ? &it->second : 0;

    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    const Vec3 position = jet->getPosition();
    const bool missile = jet->getUnit() && jet->getUnit()->getMissileLockStatus() == 2;
    const bool outside = !terrain->isInsideCombatAreaAt(bot->getPlayer(), position);
    if (missile || outside || (run && (run->phase == PhaseExtend || run->phase == PhaseEgress)))
        input->setInput(io::PISprint, 1.0f);

    int gun = -1;
    IPIArmament* const armament = jet->getArmament();
    Information* const target = run ? informationManager->getInformation(run->target) : 0;
    if (run && run->mode == 2 && run->phase == PhaseDive && armament && target && armament->getActiveWeapon() >= 0)
    {
        WeaponInfo* const bombs = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
        const Vec3 aim = target->getPosition();
        const Mat4& m = jet->getTransformation();
        const float dx = aim.x - position.x, dy = aim.y - position.y, dz = aim.z - position.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        // The gun's line must pass near the target (AixAttackRunMath.h), not just within 15 deg of
        // the nose: on a level bomb run that fired it 100 m over the target.
        if (bombs && distance > 1.0f && gunOnTarget(m.m[8], m.m[9], m.m[10], dx, dy, dz))
        {
            // The gun must be the only weapon on its fire button: a vehicle keeps one active weapon
            // per button, so it is then always the active one there (its item slot does not matter).
            const std::vector<unsigned int>& weapons = armament->getWeapons();
            for (std::size_t i = 0; i < weapons.size() && gun < 0; ++i)
            {
                WeaponInfo* const w = WeaponInfoManager::m_instance->getInformation(weapons[i]);
                if (!w || w == bombs || w->getIndirect() || w->getAmmo() <= 0 || w->getMaxRange() < distance
                    || w->getWeaponFire() == bombs->getWeaponFire()
                    || (w->getWeaponFire() != io::PIFire && w->getWeaponFire() != io::PIAltFire))
                    continue;
                int sharing = 0;
                for (std::size_t j = 0; j < weapons.size(); ++j)
                    if (WeaponInfo* const o = WeaponInfoManager::m_instance->getInformation(weapons[j]))
                        if (o->getWeaponFire() == w->getWeaponFire())
                            ++sharing;
                if (sharing == 1)
                    gun = w->getWeaponFire();
            }
        }
    }
    std::map<int, int>::iterator held = s_gunHeld.find(botId);
    if (held != s_gunHeld.end() && held->second != gun)
    {
        input->setInput(static_cast<io::PlayerInputMap>(held->second), 0.0f);
        s_gunHeld.erase(held);
    }
    if (gun >= 0)
    {
        if (s_gunHeld.find(botId) == s_gunHeld.end())
            autoControllerAiLog("attack run bot %d: gun with the bombs (input %d)", botId, gun);
        input->setInput(static_cast<io::PlayerInputMap>(gun), 1.0f);
        s_gunHeld[botId] = gun;
    }
}

// [CHOSEN, not recovered] AIX: after the plan, every frame, for a bot in a vehicle or an
// autoController seat: a guided launcher other than the plan's weapon, alone on its fire button
// (so always active there), fires as soon as it holds a complete lock on an enemy, while the plan
// keeps the gun firing. A shared button would mean switching weapons: skipped.
inline void vehicleMissiles(Bot* bot, Information* equipment, io::PlayerInput* input)
{
    static std::map<int, int> s_held;   // bot -> fire input held by us
    IPIArmament* const armament = equipment->getArmament();
    int fire = -1;
    if (armament)
    {
        const int active = armament->getActiveWeapon();
        const std::vector<unsigned int>& weapons = armament->getWeapons();
        WeaponInfo* const current = active >= 0 ? WeaponInfoManager::m_instance->getInformation(armament->getWeapon(active)) : 0;
        for (std::size_t i = 0; i < weapons.size() && fire < 0; ++i)
        {
            WeaponInfo* const w = WeaponInfoManager::m_instance->getInformation(weapons[i]);
            if (!w || w == current || w->getAmmo() <= 0 || !w->hasTargetLocked()
                || (w->getWeaponFire() != io::PIFire && w->getWeaponFire() != io::PIAltFire)
                || (current && current->getWeaponFire() == w->getWeaponFire()))
                continue;
            int sharing = 0;
            for (std::size_t j = 0; j < weapons.size(); ++j)
                if (WeaponInfo* const o = WeaponInfoManager::m_instance->getInformation(weapons[j]))
                    if (o->getWeaponFire() == w->getWeaponFire())
                        ++sharing;
            if (sharing != 1)
                continue;
            IAIObject* const target = w->getLockedTarget();
            Information* const locked = target ? informationManager->getInformation(target->getInformation(bot->getSide())) : 0;
            if (locked && locked->getSide() != bot->getSide() && locked->getSide() != 0)
                fire = w->getWeaponFire();
        }
    }
    const int botId = bot->getBotId();
    std::map<int, int>::iterator held = s_held.find(botId);
    if (held != s_held.end() && held->second != fire)
    {
        input->setInput(static_cast<io::PlayerInputMap>(held->second), 0.0f);
        s_held.erase(held);
    }
    if (fire >= 0)
    {
        if (s_held.find(botId) == s_held.end())
            autoControllerAiLog("bot %d: missile on lock with the gun (input %d)", botId, fire);
        input->setInput(static_cast<io::PlayerInputMap>(fire), 1.0f);
        s_held[botId] = fire;
    }
}

}}}} // namespace dice::hfe::ai::aixrun
