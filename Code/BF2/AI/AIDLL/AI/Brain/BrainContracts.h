#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what the layers of the bots' brain say to each other.
//
//   commander --Mission--> squad --Task--> soldier (or crew)
//   commander <--Report--  squad <--Report-- soldier
//
// A layer knows only these types, so one of them can be replaced (or run as in retail) without the others.
// Tested by Code/Tests/bot_brain_rules.cpp.

#include <string>
#include <vector>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

const unsigned int kNobody = 0xFFFFFFFFu;

// ---- orders and reports

enum MissionKind
{
    MissionNone, MissionTake, MissionHold, MissionDestroy, MissionRepair, MissionTransport, MissionFollow,
    // Only by the word of a player (docs/squads.md, "Orders").
    MissionRush,                            // there as fast as they can, without a stop to fight
    MissionWatch,                           // not there: where they have it in sight, and shoot at whoever shows himself
    MissionBoard,                           // into that vehicle, which nobody has
    MissionHunt                             // that vehicle of theirs, wherever it drives
};

struct Mission
{
    int id = 0;
    MissionKind kind = MissionNone;
    Vec3 place = {0.0f, 0.0f, 0.0f};
    float radius = 10.0f;                   // of the place to take or to hold
    unsigned int object = kNobody;          // what to destroy, repair or carry; by handle, checked at each use
    bool fromPlayer = false;                // a human gave it
    double since = 0.0;
};

enum TaskKind
{
    TaskNone,                               // on his own
    TaskTravel,                             // go there as usual
    TaskBound,                              // run to this cover, then report
    TaskCover,                              // stay, watch this way, shoot at what shows up
    TaskHold,                               // keep this place until told otherwise
    TaskCapture,                            // stay within the flag's radius
    TaskBoard, TaskDismount, TaskRide,      // transport
    TaskWork,                               // at an installation, with a charge or a wrench
    kTasks
};

inline const char* taskName(int kind)
{
    static const char* const names[kTasks] = {"none", "travel", "bound", "cover", "hold", "capture",
                                              "board", "dismount", "ride", "work"};
    return kind >= 0 && kind < kTasks ? names[kind] : "?";
}

struct Task
{
    int id = 0;                             // a new one each time; 0 = none
    TaskKind kind = TaskNone;
    Vec3 place = {0.0f, 0.0f, 0.0f};
    float radius = 2.0f;                    // how close is there
    Vec3 look = {0.0f, 0.0f, 0.0f};         // the point to watch
    bool high = false;                      // up there, and not somewhere about what they hold
    bool nest = false;                      // a sniper's: just there (docs/bot-snipers.md)
    bool hurry = false;                     // he does not stop to fight on the way
    unsigned int object = kNobody;
    double since = 0.0, until = 0.0;        // `until` bounds every task
};

// ---- what the round is about
//
// The mode says what there is to do, and no layer of the brain asks which mode it is. Conquest: every flag, for both sides.

enum ObjectiveAction
{
    ObjectiveReach,                         // a place with nothing to take: to be there
    ObjectiveTake,                          // a zone, taken and kept by those who stand in it
    ObjectiveDestroy                        // `object`: armed or shot at
};
enum ObjectiveState
{
    ObjectiveLocked,                        // nobody can change it: a base, or not yet its turn
    ObjectiveOpen,
    ObjectiveArmed,                         // it goes off in `left` seconds unless somebody disarms it
    ObjectiveOver
};
enum Role { RoleNone = 0, RoleAttack = 1, RoleDefend = 2, RoleBoth = 3 };

struct Objective
{
    int id = -1;
    std::string name;
    ObjectiveAction action = ObjectiveReach;
    ObjectiveState state = ObjectiveLocked;
    Vec3 place = {0.0f, 0.0f, 0.0f};        // the middle of the zone: `radius` counts in space
    float radius = 10.0f;
    unsigned int object = kNobody;
    int sector = 0;                         // only the running one is open
    int role[2] = {RoleBoth, RoleBoth};     // of side 1 and side 2
    bool ours[2] = {false, false};          // as each side knows it now
    float left = 0.0f;
    double well[2] = {0.0, 0.0};            // when it went the way of each side last, a flag (HuntRules.h: goesWell)
    int home = 0;                           // the side that comes in there from the beginning of the round on (findHomes), 0: neither
};

// What each side can still lose.
struct Stake
{
    int lives[2] = {0, 0};                  // tickets
    float left = 0.0f;                      // seconds of the round, 0 = no limit
    int attempts[2] = {1, 1};               // rounds the attackers have for it, this one included
};

inline bool isOurs(const Objective& objective, int side) { return (side == 1 || side == 2) && objective.ours[side - 1]; }
inline bool isOpen(const Objective& objective) { return objective.state == ObjectiveOpen || objective.state == ObjectiveArmed; }
// `owners`: who has each of them when the round begins. A side comes in at a base that nobody can take, or, where the level has none, at the only flag that it begins with.
inline void findHomes(std::vector<Objective>& all, const std::vector<int>& owners)
{
    int had[3] = {0, 0, 0};
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const int owner = i < owners.size() && all[i].action == ObjectiveTake && (owners[i] == 1 || owners[i] == 2) ? owners[i] : 0;
        all[i].home = owner;
        ++had[owner];
    }
    for (std::size_t i = 0; i < all.size(); ++i)
        if (isOpen(all[i]) && had[all[i].home] != 1)
            all[i].home = 0;
}
// There is something to do for that side: get what is not ours, or keep what is.
inline bool isFor(const Objective& objective, int side)
{
    return (side == 1 || side == 2) && isOpen(objective)
           && (objective.role[side - 1] & (isOurs(objective, side) ? RoleDefend : RoleAttack)) != 0;
}

// The nearest one to get; the nearest of ours when there is none. `dearer`: metres on top, for each. -1 without any.
inline int nearestFor(const std::vector<Objective>& all, int side, const Vec3& at, const std::vector<float>& dearer)
{
    int best = -1;
    float least = 1e9f;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (!isFor(all[i], side))
            continue;
        const float cost = flat(all[i].place, at) + (isOurs(all[i], side) ? 10000.0f : 0.0f) + dearer[i];
        if (cost < least)
        {
            least = cost;
            best = static_cast<int>(i);
        }
    }
    return best;
}

enum ReportState { ReportUnderway, ReportDone, ReportFailed, ReportRefused };

struct Report
{
    int task = 0;                           // Task::id
    ReportState state = ReportUnderway;
    const char* why = "";
    double time = 0.0;
};

// ---- difficulty: one level sets everything together, and none of it is knowledge the team does not have

struct Difficulty
{
    const char* name;
    float reaction;                         // seconds before acting on something new
    float accuracy;                         // 0..1: the share of the weapon's bot deviation (ai deviation) that is gone
    float perception;                       // share of the normal range at which a stationary enemy is noticed
    float judgement;                        // 0..1: 1 takes the best option, 0 often a worse one
    float coordination;                     // 0..1: bounds, shared contacts, focus
};

const int kDifficulties = 5;

inline const Difficulty* standardDifficulties()
{
    static const Difficulty levels[kDifficulties] = {
        {"Debutant", 1.10f, 0.20f, 0.55f, 0.35f, 0.25f},
        {"Normal", 0.65f, 0.60f, 0.75f, 0.65f, 0.55f},
        {"Veteran", 0.40f, 0.80f, 0.90f, 0.82f, 0.80f},
        {"Elite", 0.26f, 0.93f, 1.00f, 0.94f, 0.93f},
        {"Impitoyable", 0.18f, 1.00f, 1.00f, 1.00f, 1.00f}};
    return levels;
}

// Between two levels: 0 is the first, kDifficulties - 1 the last.
inline Difficulty difficultyAt(const Difficulty* levels, float place)
{
    place = place < 0.0f ? 0.0f : place > kDifficulties - 1.0f ? kDifficulties - 1.0f : place;
    const int low = static_cast<int>(place) < kDifficulties - 1 ? static_cast<int>(place) : kDifficulties - 2;
    const float share = place - low;
    const Difficulty& a = levels[low];
    const Difficulty& b = levels[low + 1];
    Difficulty mix = share < 0.5f ? a : b;
    mix.reaction = a.reaction + (b.reaction - a.reaction) * share;
    mix.accuracy = a.accuracy + (b.accuracy - a.accuracy) * share;
    mix.perception = a.perception + (b.perception - a.perception) * share;
    mix.judgement = a.judgement + (b.judgement - a.judgement) * share;
    mix.coordination = a.coordination + (b.coordination - a.coordination) * share;
    return mix;
}

// The original halves what aiSettings.setBotSkill leaves to be desired: 0.5 gives an accuracy of 0.75.
inline float accuracyOfSkill(float skill) { return 1.0f - (1.0f - skill) * 0.5f; }
inline float skillOfAccuracy(float accuracy) { return 1.0f - (1.0f - accuracy) * 2.0f; }

// The level that goes with an accuracy.
inline float placeOfAccuracy(const Difficulty* levels, float accuracy)
{
    if (accuracy <= levels[0].accuracy)
        return 0.0f;
    for (int i = 1; i < kDifficulties; ++i)
        if (accuracy <= levels[i].accuracy)
        {
            const float step = levels[i].accuracy - levels[i - 1].accuracy;
            return i - 1.0f + (step > 0.0f ? (accuracy - levels[i - 1].accuracy) / step : 1.0f);
        }
    return kDifficulties - 1.0f;
}

// ---- personality: each bot keeps its own for the round, and its curves move with it

struct Personality
{
    const char* name;
    float courage;                          // stands more fire before it hides
    float patience;                         // watches longer before it moves on
    float drive;                            // likes to close in
    float discipline;                       // keeps to its task
};

const int kPersonalities = 5;

inline const Personality* standardPersonalities()
{
    static const Personality all[kPersonalities] = {{"Equilibre", 0.50f, 0.50f, 0.50f, 0.70f},
                                                    {"Prudent", 0.30f, 0.70f, 0.30f, 0.75f},
                                                    {"Fonceur", 0.80f, 0.25f, 0.85f, 0.45f},
                                                    {"Patient", 0.50f, 0.90f, 0.35f, 0.80f},
                                                    {"Discipline", 0.60f, 0.50f, 0.50f, 0.95f}};
    return all;
}

// ---- weapons: what one is good for follows from what it says about itself, never from its name

struct WeaponProfile
{
    int type = 0;                           // weaponTemplate.weaponType
    float minRange = 0.0f, maxRange = 0.0f, bestRange = 0.0f;   // metres
    float soldier = 0.0f;                   // strength against soldiers
    float light = 0.0f, heavy = 0.0f, air = 0.0f;               // against vehicles
    float blast = 0.0f;                     // metres
    int guidance = 0;                       // 0 = none
    bool thrown = false, placed = false, indirect = false, smoke = false;
    bool heals = false, repairs = false, revives = false, supplies = false;
    bool scope = false;                     // it zooms
    int magazine = 0;
    float fireRate = 0.0f;                  // rounds per second while the trigger is held
};

enum WeaponUsage
{
    UseClose = 1, UseRifle = 2, UseSuppress = 4, UsePrecise = 8, UseArmour = 16, UseAir = 32, UseIndirect = 64,
    UseBlast = 128, UseSmoke = 256, UsePlaced = 512, UseHeal = 1024, UseRepair = 2048, UseRevive = 4096, UseSupply = 8192
};

inline unsigned int usagesOf(const WeaponProfile& weapon)
{
    unsigned int use = 0;
    use |= weapon.heals ? UseHeal : 0;
    use |= weapon.repairs ? UseRepair : 0;
    use |= weapon.revives ? UseRevive : 0;
    use |= weapon.supplies ? UseSupply : 0;
    if (weapon.smoke)
        return use | UseSmoke;
    if (weapon.placed)
        return use | UsePlaced;
    const bool shoots = !weapon.thrown && weapon.maxRange > 3.0f && weapon.blast <= 0.5f && weapon.soldier > 0.0f;
    if (shoots && weapon.maxRange <= 60.0f)
        use |= UseClose;
    if (shoots && weapon.maxRange > 60.0f)
        use |= weapon.scope && weapon.fireRate < 3.0f && weapon.maxRange >= 150.0f ? UsePrecise : UseRifle;
    if (shoots && weapon.magazine >= 60 && weapon.fireRate >= 6.0f)
        use |= UseSuppress;
    if (weapon.heavy > 0.0f && weapon.heavy > weapon.soldier * 0.5f && !weapon.thrown)
        use |= UseArmour;
    if (weapon.guidance != 0 && weapon.air > 0.0f && weapon.air >= weapon.heavy)
        use |= UseAir;
    if (weapon.blast > 0.5f)
        use |= UseBlast;
    if (weapon.indirect)
        use |= UseIndirect;
    return use;
}

enum TargetKind { TargetSoldier, TargetLight, TargetHeavy, TargetAir };

// 0..1: how well a weapon fits a target at a distance.
inline float weaponFits(const WeaponProfile& weapon, TargetKind target, float distance)
{
    const float strength = target == TargetSoldier ? weapon.soldier
                         : target == TargetLight   ? weapon.light
                         : target == TargetHeavy   ? weapon.heavy : weapon.air;
    if (!(strength > 0.0f) || distance < weapon.minRange || distance > weapon.maxRange)
        return 0.0f;
    if (weapon.blast > 0.5f && distance < weapon.blast * 1.2f)
        return 0.0f;                        // it would hurt the shooter
    const float best = weapon.bestRange > 1.0f ? weapon.bestRange : weapon.maxRange * 0.5f;
    const float range = distance <= best ? 0.55f + 0.45f * curve(distance, 0.0f, best)
                                         : 1.0f - 0.7f * curve(distance, best, weapon.maxRange);
    return clamp01(strength) * range;
}

// ---- vehicles: skills are declared in ai\Brain\Vehicules.ai; to add an idea is to add one

enum Medium { MediumWheels = 1, MediumTracks = 2, MediumWater = 4, MediumHelicopter = 8, MediumPlane = 16 };

struct VehicleSkill
{
    std::string name;                       // "HullDown", "Retreat", "Bound", "Column", "Land", "Flares"...
    unsigned int media = 0;                 // which vehicles have it (Medium)
    Level level = LevelOpportunity;
    float score = 0.5f;                     // its weight among the skills that can run
    float minCrew = 1.0f, minHealth = 0.0f, maxHealth = 1.0f;       // conditions
    float minThreat = 0.0f, maxThreat = 1e9f;                       // metres to the nearest one
    float longest = 30.0f;                  // seconds; a skill always ends, and reports
    bool enabled = true;
};

struct VehicleState
{
    unsigned int medium = 0;
    float crew = 1.0f, health = 1.0f, threat = 1e9f;
};

inline bool skillApplies(const VehicleSkill& skill, const VehicleState& state)
{
    return skill.enabled && (skill.media & state.medium) && state.crew >= skill.minCrew
           && state.health >= skill.minHealth && state.health <= skill.maxHealth && state.threat >= skill.minThreat
           && state.threat <= skill.maxThreat;
}

// Fuel (carburant) is reserved: the objects that will have it fill this in; without it a vehicle never runs dry.
struct Fuel
{
    bool used = false;
    float left = 1.0f;                      // share of a full tank
    float metres = 1e9f;                    // how far that goes
};

// ---- what the brain asks of the body: navigation and driving can be replaced behind these two

class INavigator
{
public:
    virtual ~INavigator() {}
    // The way from one place to another for a walker, coarse. False while the search runs (ask again with the
    // same `who`) or when there is none; `failed` tells which.
    virtual bool route(int who, const Vec3& from, const Vec3& to, std::vector<Vec3>& way, bool& failed) = 0;
    // Walks straight from `from` towards `to`: where that ends, and whether it is `to`.
    virtual bool straight(const Vec3& from, const Vec3& to, Vec3& end) = 0;
    virtual bool stands(const Vec3& at) = 0;        // a soldier can stand there
    virtual bool reaches(const Vec3& from, const Vec3& to) = 0;     // both on the same piece of the mesh
    // Moves `at` to the closest place one can walk to from `from`; false when there is none within 6 m.
    virtual bool settle(const Vec3& from, Vec3& at) = 0;
    virtual float ground(float x, float z, float near) = 0;
};

struct DriveOrder
{
    Vec3 place = {0.0f, 0.0f, 0.0f};
    Vec3 face = {0.0f, 0.0f, 0.0f};         // the side to show on arrival; zero = any
    float speed = 0.0f;                     // m/s, 0 = the vehicle's own
    float radius = 5.0f;
    bool reverse = false;                   // back up, the front towards the threat
    bool roads = true;
};

class IDriver                               // one per medium
{
public:
    virtual ~IDriver() {}
    virtual unsigned int media() const = 0;
    virtual ReportState drive(unsigned int bot, const DriveOrder& order) = 0;
};

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
