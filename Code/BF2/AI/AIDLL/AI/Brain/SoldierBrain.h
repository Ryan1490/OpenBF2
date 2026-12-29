#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: the soldier on foot under aiSettings.botSystem Advanced.
//
// One arbiter decides: survive > task > opportunity > rest, the best score within a level. What it picks is done by
// a plan of its own (go there, stay there) or by one of the original behaviours, which then runs alone: they no
// longer compete by urgency. In a vehicle, swimming, parachuting or on a ladder the original decides as before.

#include <string>
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotBehaviour;
class BotMain;
class Information;
class BotScript;
class WeaponInfo;
class SensedObject;
class IAIObject;

namespace brain {

enum Verdict {
    VerdictLegacy,                          // the original decides
    VerdictKeep,                            // our plan goes on
    VerdictNew,                             // delete the plan and ask `build`
    VerdictBehaviour                        // the original behaviour `behaviour`, alone
};

// Whether the brain leads this one whenever he is on foot: botSystem Advanced, Arbiter.active and Arbiter.side.
bool leads(Bot* bot);
// Whether it has him now: his urgencies are then taken as they are, without the modifiers of the mod.
bool controls(BotMain* bot);
// `plan`: his running plan, null without one.
Verdict decide(BotMain* bot, BotScript* plan, BotBehaviour* const* behaviours, int count, int& behaviour);
BotScript* build(BotMain* bot);

// ---- asked by the body

int poseFor(BotMain* bot, int pose);        // a SoldierPose instead of the one a plan asks for
// Whether the brain says where he walks, also while a fire plan of the original runs; and where to, false = he stands.
bool leadsLegs(Bot* bot);
bool walksTo(Bot* bot, Vec3& to);
void shelledAhead(Bot* bot);                // a barrage lies on his way: he waits for its end
bool awaitsShells(Bot* bot);
bool drives(Bot* bot, bool& sprint);        // true: full speed, and whether to run
void turnsInto(Bot* bot, Vec3& direction);  // running: the way he goes, as his body comes round to it
bool gaze(Bot* bot, Vec3& direction);       // where he looks while no plan of his aims; false = the original decides
int gunToHold(Bot* bot);                    // the weapon to take in his hands, -1 = leave them alone
bool plants(Bot* bot, Information* target); // whether he may run at this one with a charge
// What the original's choice of target is multiplied with: whom he sees comes first. Negative: not the brain's bot.
float targetFactor(Bot* bot, const SensedObject* target);
// Metres from which he shoots with it now: weaponTemplate.maxRange, more from a rest (aiSettings.setBrain Fight.beyond).
float suitsNow(Bot* bot, WeaponInfo* weapon, float distance, bool inHand);      // times what the mod says it does to a man; 1 for the others
float reachOf(Bot* bot, WeaponInfo* weapon);
// How many rounds of a burst go to somebody so far away.
int roundsFor(Bot* bot, const WeaponInfo* weapon, float away, int rounds);
// Whether another plan of ours may run instead (he travels or watches), and that one does.
bool isIdle(BotMain* bot);
bool mayThrow(BotMain* bot);                 // busy, but a grenade would be of use: on his way, behind his cover, at a group he sees
bool isWorking(Bot* bot);                   // at an installation: the hands are the tool's (WorkBrain.h)
// Charges of his own side are about to go off there, as he has just been told: he keeps out of their reach for the next four seconds. False: the
// brain does not lead him.
bool clearOut(Bot* bot, const Vec3& of, float metres);
// Whether another of his side is about to run past there: what he throws goes off in more than three seconds.
bool oursComeBy(Bot* bot, const Vec3& point, float radius);
void lend(BotMain* bot, bool lent);
bool isLent(BotMain* bot);
unsigned int aimedAt(BotMain* bot);         // whom he shoots at: another one needs another plan
void refused(BotMain* bot, int behaviour);  // it made no plan: something else for a second

// Whether he notices an enemy that stands in a clear line (BotSenses). Never adds anything to what he can see.
bool notices(Bot* bot, unsigned int handle, Information* target, float metres);

// What all this deciding costs.
struct ThinkStats { double microseconds = 0.0, worst = 0.0, frame = -1.0, ofFrame = 0.0; };
ThinkStats& thinkStats();

// For each team: decisions with an enemy in sight, and what kept him from shooting.
enum Held { HeldNot, HeldNoTarget, HeldReaction, HeldSight, HeldRange, HeldPause, HeldOther, kHeld };
struct HeldStats { int all = 0; int why[kHeld] = {0, 0, 0, 0, 0, 0, 0}; int instead[16] = {0}; };
HeldStats& heldStats(int side);
// Decisions of one who has a launcher, with a tank about: what came of it.
enum TankChance { TankShot, TankHidden, TankMan, TankReload, TankFar, TankRuns, TankDucks, TankGoes, TankElse, kTankChances };
struct TankStats { int all = 0; int why[kTankChances] = {0}; };
TankStats& tankStats(int side);

// What he is at, for the observer, also with the details; 0 or empty without the brain.
const char* doing(Bot* bot);
std::string doingWhat(Bot* bot);
std::string looksSay(Bot* bot);             // for the statistics: where he looks as he goes
std::string howBehind(Bot* bot);            // and how he uses what hides him
bool knowsThreat(Bot* bot);
bool knows(Bot* bot, unsigned int enemy);
float aimSkill(Bot* bot, float skill);
float turnSkill(Bot* bot, float skill);     // 0..1, for the speed at which he turns

// ---- asked by his squad

float pressureOn(Bot* bot);                 // 0 calm .. 1 pinned down
// Why he may not leave what he is at for a vehicle so far off; 0 = he may. `called`: back to the one that has brought him.
const char* busyFor(BotMain* bot, float away, bool called = false);
bool goesThrough(Bot* bot, Information* target);     // he runs to it with a charge, and lets nothing else tempt him
float enemyInSight(Bot* bot);               // metres to the nearest enemy soldier he sees; < 0 without one
float gunReach(Information* own);           // metres from which the gun in his hands is at its best, 0 = any

// ---- what happens to him

// `weight`: of the round, weightOf whoever fires it, or what the mod says about it (docs/suppression.md). `most`: a round alone never brings him beyond that part of his fear.
void shotNear(Bot* bot, float miss, const Vec3& from, bool hit, float weight, float most = 1.0f, float carries = 0.0f);
float weightOf(IAIObject* shooter);
float noiseOf(IAIObject* shooter);         // metres from which the gun in his hands can be heard, as the mod says
void explosion(const Vec3& at, float radius);
// Blinds whoever is that close and has it in a clear line, for so many seconds: `shortest` at the edge, `longest` in the middle.
void flash(const Vec3& at, float radius, float shortest, float longest);
// A bomb has stunned him for so many seconds (docs/stun.md): the server has asked what stands in between, as for a player. Then a hit, which spoils his aim for a moment.
void stun(Bot* bot, float seconds);
void jolt(Bot* bot);
bool isBlind(Bot* bot);

// ---- how he uses what he hides behind (docs/bot-soldiers.md)

// Each frame, after his plan: what he throws leaves his hand a moment after he has pressed; until then he stands still and looks where he aimed.
void finishesThrow(Bot* bot);
void hasThrown(Bot* bot);
void pullsTrigger(Bot* bot);                // each frame: fire at where he saw one, a new magazine behind his cover
void showsPose(Bot* bot);                   // to those who see him: how he leans, stands and holds his gun

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
