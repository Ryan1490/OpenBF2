// [CHOSEN, not recovered] docs/bot-brain.md

#include "BrainObserver.h"

#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <typeinfo>
#include <vector>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CoverMap.h"
#include "EarBrain.h"
#include "BrainBody.h"
#include "SniperBrain.h"
#include "HuntBrain.h"
#include "Detour.h"
#include "DriverBody.h"
#include "SoldierBrain.h"
#include "SquadBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotMemory.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBotBehaviour/BotBehaviour.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Watched
{
    double time = -1000.0;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    unsigned int soldier = kNobody;
    int side = 0;
    float openRun = 0.0f;                   // metres walked in an enemy's sight without a break
    double housedAt = 0.0;
    bool housed = false;
    std::map<std::string, float> runDoing;  // what he was at, in metres
    Vec3 runFrom = {0.0f, 0.0f, 0.0f};
    unsigned int bot = kNobody;
    bool blastDue = false;                  // a blast was close: does he go flat?
    double blastTime = 0.0;
    bool hasGoal = false;
    Vec3 goal = {0.0f, 0.0f, 0.0f};         // of his squad
    float toGoal = 0.0f;
    float armourRun = 0.0f;                 // seconds in the line of an enemy tank without a break
    double barehanded = -1000.0;            // when that was last written
    std::map<int, double> fired;            // by weapon: when it last did
    float stillRun = 0.0f;                  // seconds without a step, unseen and without a shot
    std::map<std::string, float> stillDoing;
};

struct Totals
{
    double seconds = 0.0, contact = 0.0, seen = 0.0, seenStanding = 0.0, prone = 0.0, crouched = 0.0;
    double metres = 0.0, metresSeen = 0.0, metresContact = 0.0, runMetres = 0.0;
    int runs = 0, longRuns = 0;             // stretches in sight: all of them, those longer than 25 m
    int blasts = 0, flat = 0, deaths = 0;
    int hits = 0, misses = 0;               // bullets that came at them
    double seenShooting = 0.0;              // of the time in an enemy's sight
    double seenKnown = 0.0, movedKnown = 0.0, movedUnknown = 0.0;   // the nearest who sees him: did he know of him?
    int fired[4] = {0, 0, 0, 0};            // looks at him with a shot since the last: gun, launcher, thrown, charge
    int launchers = 0, looks = 0;           // looks at one who carries a launcher; all looks
    int turns = 0;                          // how often he turned back
    int crawls = 0;                         // how often he crawled, and how far
    double crawled = 0.0;
    int spins = 0, shakes = 0, falls = 0;   // turned right round himself; his gun to and fro; more than 4 m down
    std::map<std::string, double> seenDoing;
    // The pace: seconds by speed, walking sideways or backwards, metres won towards the squad's objective.
    double still = 0.0, slow = 0.0, jog = 0.0, sprint = 0.0, sideways = 0.0, gain = 0.0, gainTime = 0.0;
    double lost = 0.0;                      // still, nobody sees him and he does not shoot
    double target = 0.0;                    // still and not shooting in an enemy's sight
    double aboard = 0.0;                    // seconds in a vehicle
    double armour = 0.0, armourProne = 0.0, armourStill = 0.0;      // in the line of an enemy tank within 100 m
    int armourRuns = 0;
    double armourLongest = 0.0;
    double noGun = 0.0, noAmmo = 0.0;       // something else in his hands; nothing left in it
    double rests[2] = {0.0, 0.0}, stares[2] = {0.0, 0.0};      // still and upright, and with a wall before his eyes: nobody about, somebody
    int stops[2] = {0, 0}, longStops[2] = {0, 0};       // he pushes on, or waits, and does not get on: 2 s, 5 s
    double stopped[2] = {0.0, 0.0}, longestStop = 0.0;
    std::map<std::string, double> doing, lostDoing, armourDoing, hands, orders, staring, behind, insideDoing;
    double inside = 0.0, insideStill = 0.0; // seconds in a house, and still there
};

const int kSteps = 11;

// His last 2 s. To see him turn back: 0.6 s one way, then, within 1.3 s, the other. To see him held: he wants to walk,
// and stays within a metre.
struct Steps
{
    double time = -1000.0;
    Vec3 at[kSteps];
    int known = 0;
    double wentAt = -1000.0;
    float wentX = 0.0f, wentZ = 0.0f;
    int wanted = 0;                         // looks in a row at which he wanted to walk
    bool held = false;
    int heldLooks = 0, heldPushes = 0, heldWell = 0;        // looks while he was held: at a key, with a good reason
    Vec3 heldAt = {0.0f, 0.0f, 0.0f};
    double heldSince = 0.0, wantedAt = 0.0;
    std::string heldDoing, heldBy;
    Swings swings;
    double spoke = -1000.0;                 // when his gun last shook
    bool crawls = false;
    double onFoot = 0.0;                    // since when
    bool falls = false;
    Vec3 fellFrom = {0.0f, 0.0f, 0.0f};
    std::string fellDoing;
};
std::map<unsigned int, Steps> steps;

struct Foe
{
    float away;
    IAIObject* object;
    Vec3 eyes;
    bool operator<(const Foe& other) const { return away < other.away; }
};

std::map<unsigned int, Watched> watched;
Totals totals[3];                           // by team
double reported = 0.0, lastTime = 0.0;

Totals& of(int side) { return totals[side == 1 || side == 2 ? side : 0]; }

void endRun(Watched& one, Totals& s)
{
    if (one.openRun > 3.0f)
    {
        ++s.runs;
        s.runMetres += one.openRun;
        s.longRuns += one.openRun > 25.0f ? 1 : 0;
        if (one.openRun > 25.0f && !one.runDoing.empty())
        {
            std::ostringstream text;
            for (std::map<std::string, float>::const_iterator it = one.runDoing.begin(); it != one.runDoing.end(); ++it)
                text << ", " << it->first << " " << static_cast<int>(it->second + 0.5f);
            say(LogStats, "team %d bot %u: %.0f m in sight from %.0f/%.0f to %.0f/%.0f%s", one.side, one.bot, one.openRun,
                one.runFrom.x, one.runFrom.z, one.at.x, one.at.z, text.str().c_str());
        }
    }
    one.runDoing.clear();
    one.openRun = 0.0f;
}

double share(double part, double all) { return all > 0.0 ? 100.0 * part / all : 0.0; }

void write(int side)
{
    const Totals& s = totals[side];
    if (!(s.seconds > 0.0))
        return;
    say(LogStats, "team %d: on foot %.0f s, %.0f%% with an enemy within 120 m, %.0f%% in his sight (standing %.0f%% of that); "
                  "crouched %.0f%%, prone %.0f%%; %.0f m walked, %.0f%% in sight, %.2f m/s in contact",
        side, s.seconds, share(s.contact, s.seconds), share(s.seen, s.seconds), share(s.seenStanding, s.seen),
        share(s.crouched, s.seconds), share(s.prone, s.seconds), s.metres, share(s.metresSeen, s.metres),
        s.contact > 0.0 ? s.metresContact / s.contact : 0.0);
    say(LogStats, "team %d: stretches in sight: %d, %.1f m on average, %d longer than 25 m; blasts within 30 m: %d, flat within 2.5 s: "
                  "%.0f%%; deaths on foot %d, one per %.0f s; searches for cover %d, found %d, %d lines, %.0f microseconds each",
        side, s.runs, s.runs ? s.runMetres / s.runs : 0.0, s.longRuns, s.blasts, share(s.flat, s.blasts), s.deaths,
        s.deaths ? s.seconds / s.deaths : 0.0, coverStats().searches, coverStats().found, coverStats().rays,
        coverStats().searches ? coverStats().microseconds / coverStats().searches : 0.0);
}

std::string shares(const std::map<std::string, double>& parts, double all, std::size_t most)
{
    std::vector<std::pair<double, std::string> > sorted;
    for (std::map<std::string, double>::const_iterator it = parts.begin(); it != parts.end(); ++it)
        sorted.push_back(std::make_pair(-it->second, it->first));
    std::sort(sorted.begin(), sorted.end());
    std::ostringstream text;
    for (std::size_t i = 0; i < sorted.size() && i < most; ++i)
        text << (i ? ", " : "") << sorted[i].second << " " << static_cast<int>(share(-sorted[i].first, all) + 0.5) << "%";
    return text.str();
}

// One line of `name=value`, so that a script can read it whatever is added.
void writePace(int side)
{
    const Totals& s = totals[side];
    if (!(s.seconds > 0.0))
        return;
    const double moving = s.slow + s.jog + s.sprint;
    say(LogStats, "pace %d: foot=%.0f aboard=%.0f still=%.1f slow=%.1f jog=%.1f sprint=%.1f sideways=%.1f speed=%.2f gain=%.3f "
                  "lost=%.1f prone=%.1f crouched=%.1f nogun=%.1f noammo=%.1f seen=%.1f target=%.1f deaths=%d longruns=%d runs=%d "
                  "turns=%.2f pushes=%d longpushes=%d pushing=%.0f waits=%d longwaits=%d waiting=%.0f longeststop=%.1f",
        side, s.seconds, s.aboard, share(s.still, s.seconds), share(s.slow, s.seconds), share(s.jog, s.seconds),
        share(s.sprint, s.seconds), share(s.sideways, moving), s.metres / s.seconds,
        s.gainTime > 0.0 ? s.gain / s.gainTime : 0.0, share(s.lost, s.seconds), share(s.prone, s.seconds),
        share(s.crouched, s.seconds), share(s.noGun, s.seconds), share(s.noAmmo, s.seconds), share(s.seen, s.seconds),
        share(s.target, s.seconds), s.deaths, s.longRuns, s.runs, s.turns * 60.0 / s.seconds, s.stops[0], s.longStops[0],
        s.stopped[0], s.stops[1], s.longStops[1], s.stopped[1], s.longestStop);
    say(LogStats, "armour %d: seconds=%.0f share=%.1f prone=%.1f still=%.1f runs=%d average=%.1f longest=%.0f | %s", side,
        s.armour, share(s.armour, s.seconds), share(s.armourProne, s.armour), share(s.armourStill, s.armour), s.armourRuns,
        s.armourRuns ? s.armour / s.armourRuns : 0.0, s.armourLongest, shares(s.armourDoing, s.armour, 8).c_str());
    say(LogStats, "fired %d: gun=%d launcher=%d thrown=%d charge=%d carriers=%d looks=%d", side, s.fired[0], s.fired[1],
        s.fired[2], s.fired[3], s.launchers, s.looks);
    const HuntStats& hunts = huntStats(side);
    if (hunts.sent + hunts.looked > 0)
        say(LogStats, "hunts %d: %d went after one who hid: %d had him in sight or down, %d found nobody there, %d broken off; %d looked for one nobody had "
                      "seen, %d found him", side, hunts.sent, hunts.met, hunts.empty, hunts.broken, hunts.looked, hunts.found);
    const EarStats& ears = earStats(side);
    if (ears.heard + ears.quiet > 0)
        say(LogStats, "ears %d: %d noises, %d times one turned round for somebody close by, %d of them saw him within 5 s; %d rounds came in without a shot "
                      "to be heard", side, ears.heard, ears.startled, ears.found, ears.quiet);
    const HeldStats& held = heldStats(side);
    if (held.all > 0)
        say(LogStats, "held %d: %d decisions with an enemy soldier in sight: shoots %.0f%%, no target %.0f%%, reaction %.0f%%, "
                      "target out of sight %.0f%%, out of reach %.0f%%, pause %.0f%%, something else %.0f%% (dive %d, evade %d, "
                      "refuge %d, duck %d, go %d, help %d, board %d, watch %d)",
            side, held.all, share(held.why[HeldNot], held.all), share(held.why[HeldNoTarget], held.all),
            share(held.why[HeldReaction], held.all), share(held.why[HeldSight], held.all), share(held.why[HeldRange], held.all),
            share(held.why[HeldPause], held.all), share(held.why[HeldOther], held.all), held.instead[1], held.instead[2],
            held.instead[3], held.instead[4], held.instead[7], held.instead[8], held.instead[9], held.instead[10]);
    const TankStats& tanks = tankStats(side);
    if (tanks.all > 0)
        say(LogStats, "tanks %d: %d decisions of one with a launcher and a tank about: shoots %.1f%%, does not see it %.0f%%, a man first %.0f%%, reloads %.0f%%, out of reach "
                      "%.0f%%, runs %.0f%%, ducks %.0f%%, goes on %.0f%%, something else %.0f%%", side, tanks.all, share(tanks.why[TankShot], tanks.all),
            share(tanks.why[TankHidden], tanks.all), share(tanks.why[TankMan], tanks.all), share(tanks.why[TankReload], tanks.all), share(tanks.why[TankFar], tanks.all),
            share(tanks.why[TankRuns], tanks.all), share(tanks.why[TankDucks], tanks.all), share(tanks.why[TankGoes], tanks.all), share(tanks.why[TankElse], tanks.all));
    say(LogStats, "eyes %d: still %.0f s with somebody about, a wall before them %.1f%%; %.0f s with nobody about, a wall %.1f%%", side, s.rests[1],
        share(s.stares[1], s.rests[1]), s.rests[0], share(s.stares[0], s.rests[0]));
    const WallStats& walls = wallStats(side);
    say(LogStats, "body %d: %d turned right round, %d times a gun shook, %d falls; %d times at a wall, %.1f s until his back was to it, %.1f s there, %d times away for a moment; crawled %d times, %.0f m", side,
        s.spins, s.shakes, s.falls, walls.times, walls.times ? walls.waited / walls.times : 0.0, walls.times ? walls.seconds / walls.times : 0.0, walls.again, s.crawls, s.crawled);
    say(LogStats, "staring %d: %s", side, shares(s.staring, s.stares[0] + s.stares[1], 14).c_str());
    say(LogStats, "behind %d: %s", side, shares(s.behind, s.rests[1], 12).c_str());
    say(LogStats, "inside %d: %.1f%% of the time in a house, %.0f%% of it still: %s", side, share(s.inside, s.seconds), share(s.insideStill, s.inside), shares(s.insideDoing, s.inside, 12).c_str());
    say(LogStats, "doing %d: %s", side, shares(s.doing, s.seconds, 14).c_str());
    say(LogStats, "lost %d: %s", side, shares(s.lostDoing, s.lost, 10).c_str());
    say(LogStats, "hands %d: %s", side, shares(s.hands, s.seconds, 12).c_str());
    say(LogStats, "orders %d: %s", side, shares(s.orders, s.seconds, 6).c_str());
}

// What he does: the brain's word, or the original behaviour that runs.
std::string actionOf(BotMain* bot, BotBehaviour* const* behaviours, int count)
{
    const char* const ours = doing(bot);
    if (ours && std::string(ours) != "original" && std::string(ours) != "help")
        return doingWhat(bot);
    const int index = bot->getMemory()->m_int0;
    if (index < 0 || index >= count || !behaviours[index])
        return ours ? ours : "nothing";
    const std::string name = typeid(*behaviours[index]).name();
    const std::size_t at = name.rfind(':');
    return (ours ? std::string(ours) + " " : std::string()) + (at == std::string::npos ? name : name.substr(at + 1));
}

// Once a second, what a driver does: the only trace of how the vehicles get on.
// Whom he means to shoot at, whether he sees him, and when a weapon of this seat last went off: the key that he holds in one
// frame of a second says nothing about that.
std::string shootsOf(BotMain* bot, Information* own, double time)
{
    std::ostringstream text;
    Information* const target = informationManager->getInformation(bot->getFiringTarget());
    if (target)
        text << ", at " << target->getName() << " " << static_cast<int>(flat(own->getPosition(), target->getPosition()))
             << (seesNow(bot, bot->getFiringTarget()) ? " m in sight" : " m hidden");
    for (int i = 0; own->getArmament() && i < static_cast<int>(own->getArmament()->getWeapons().size()); ++i)
    {
        WeaponInfo* const one = WeaponInfoManager::m_instance->getInformation(own->getArmament()->getWeapon(i));
        const double shot = one ? one->getWeapon()->getTimeOfFiring() : 0.0;
        if (shot > 0.0 && time - shot < 60.0)
            text << ", " << one->getName() << " " << static_cast<int>((time - shot) * 10.0) / 10.0 << " s ago";
    }
    return text.str();
}

void writeDriver(BotMain* bot, Information* own, BotBehaviour* const* behaviours, int count, double time)
{
    static std::map<unsigned int, double> written;
    double& last = written[bot->getBotId()];
    if (time >= last && time - last < 0.95)
        return;
    last = time;
    const io::PlayerInput* const keys = bot->getInput();
    const BotNavigation* const navigation = bot->getBotNavigation();
    const Vec3& speed = own->getMobile()->getSpeed();
    const Vec3& at = own->getPosition();
    float left;
    int bumps;
    const char* const state = navigation->roadState(left, bumps);
    say(LogStats, "VEH %u %s throttle %.2f yaw %.2f speed %.1f path %d stuck %d goal %.0f fire %d at %.1f/%.1f/%.1f order %s doing %s%s by %s left %.0f bumps %d%s",
        bot->getBotId(), own->getName().c_str(), keys->inputs[io::PIThrottle], keys->inputs[io::PIYaw],
        std::sqrt(speed.x * speed.x + speed.z * speed.z), navigation->hasPath() ? 1 : 0, navigation->getIsStuck() ? 1 : 0,
        flat(at, navigation->getGoal()), keys->inputs[io::PIFire] > 0.0f ? 1 : 0, at.x, at.y, at.z, orderOf(bot),
        actionOf(bot, behaviours, count).c_str(), drivesHow(bot), state, left, bumps, shootsOf(bot, own, time).c_str());
}

WeaponInfo* inHands(Information* own)
{
    IPIArmament* const armament = own->getArmament();
    const int active = armament ? armament->getActiveWeapon() : -1;
    return active < 0 || active >= static_cast<int>(armament->getWeapons().size())
               ? 0 : WeaponInfoManager::m_instance->getInformation(armament->getWeapon(active));
}

// Someone planted there: what for?
void endStill(Watched& one)
{
    if (one.stillRun > 5.0f)
    {
        std::ostringstream text;
        for (std::map<std::string, float>::const_iterator it = one.stillDoing.begin(); it != one.stillDoing.end(); ++it)
            text << ", " << it->first << " " << static_cast<int>(it->second * 10.0f + 0.5f) / 10.0f;
        say(LogStats, "planted: team %d bot %u, %.0f s at %.0f/%.0f%s", one.side, one.bot, one.stillRun, one.at.x, one.at.z,
            text.str().c_str());
    }
    one.stillRun = 0.0f;
    one.stillDoing.clear();
}

void endArmour(Watched& one, Totals& s)
{
    if (one.armourRun > 0.0f)
    {
        ++s.armourRuns;
        s.armourLongest = std::max(s.armourLongest, static_cast<double>(one.armourRun));
    }
    one.armourRun = 0.0f;
}

void writeDoing(int side)
{
    const Totals& s = totals[side];
    std::ostringstream text;
    for (std::map<std::string, double>::const_iterator it = s.seenDoing.begin(); it != s.seenDoing.end(); ++it)
        text << ", " << it->first << " " << static_cast<int>(share(it->second, s.seen) + 0.5) << "%";
    if (s.seen > 0.0)
        say(LogStats, "seers %d: known %.0f%% of the time, %.0f m walked before one he knows, %.0f m before one he does not", side,
            share(s.seenKnown, s.seen), s.movedKnown, s.movedUnknown);
    if (s.seen > 0.0)
        say(LogStats, "team %d, in sight: shooting %.0f%%%s; bullets at them: %d, %.0f%% hit", side,
            share(s.seenShooting, s.seen), text.str().c_str(), s.hits + s.misses, share(s.hits, s.hits + s.misses));
}

// He gets on again, or wants something else.
void endHeld(BotMain* bot, Steps& one, double until)
{
    if (!one.held)
        return;
    one.held = false;
    const std::string by = one.heldBy.empty() ? std::string() : ", against " + one.heldBy;
    const double seconds = until - one.heldSince;
    if (one.heldWell * 2 > one.heldLooks)
        return;                             // before a barrage, or standing there to shoot
    const int kind = one.heldPushes * 2 > one.heldLooks ? 0 : 1;
    Totals& s = of(bot->getSide());
    ++s.stops[kind];
    s.longStops[kind] += seconds > 5.0 ? 1 : 0;
    s.stopped[kind] += seconds;
    s.longestStop = std::max(s.longestStop, seconds);
    say(LogStats, "%s: team %d bot %u, %.1f s at %.1f/%.1f/%.1f, %s%s", kind ? "waits on his way" : "pushes and does not move",
        bot->getSide(), bot->getBotId(), seconds, one.heldAt.x, one.heldAt.y, one.heldAt.z, one.heldDoing.c_str(), by.c_str());
}

void seeHeld(BotMain* bot, Steps& one, double time)
{
    const io::PlayerInput* const keys = bot->getInput();
    const bool pushes = keys && (std::fabs(keys->inputs[io::PIThrottle]) > 0.1f || std::fabs(keys->inputs[io::PIYaw]) > 0.1f);
    Vec3 to;
    const bool wants = pushes || walksTo(bot, to);
    one.wanted = wants ? one.wanted + 1 : 0;
    if (wants)
        one.wantedAt = time;
    const bool well = awaitsShells(bot) || (!pushes && bot->isFiring());
    if (one.held)
    {
        const std::string by = whatHolds(bot->getBotId());
        one.heldBy = by.empty() ? one.heldBy : by;
        ++one.heldLooks;
        one.heldPushes += pushes ? 1 : 0;
        one.heldWell += well ? 1 : 0;
        if (flat(one.at[0], one.heldAt) > 2.0f || time - one.wantedAt > 1.0)
            endHeld(bot, one, wants ? time : one.wantedAt);
        return;
    }
    if (one.known < kSteps || one.wanted < kSteps)
        return;
    for (int i = 1; i < kSteps; ++i)
        if (flat(one.at[i], one.at[0]) > 1.0f)
            return;
    one.held = true;
    one.heldBy = whatHolds(bot->getBotId());
    one.heldLooks = 1;
    one.heldPushes = pushes ? 1 : 0;
    one.heldWell = well ? 1 : 0;
    one.heldAt = one.at[0];
    one.heldSince = time - 2.0;
    const char* const what = doing(bot);
    one.heldDoing = what ? what : "the original";
}

} // namespace

void observeShot(Bot* bot, bool hit)
{
    if (!(tuning().Observer_active > 0.0f))
        return;
    Totals& s = of(bot->getSide());
    ++(hit ? s.hits : s.misses);
}

void observeBlast(const Vec3& at, float radius)
{
    if (!(tuning().Observer_active > 0.0f) || radius < 4.0f)
        return;
    const double time = now();
    for (std::map<unsigned int, Watched>::iterator it = watched.begin(); it != watched.end(); ++it)
    {
        Watched& one = it->second;
        if (time - one.time > 1.5 || one.blastDue || flat(one.at, at) > 30.0f)
            continue;
        one.blastDue = true;
        one.blastTime = time;
        ++of(one.side).blasts;
    }
}

WallStats& wallStats(int side)
{
    static WallStats stats[3];
    return stats[side == 1 || side == 2 ? side : 0];
}

// How he turns, each frame.
void seeSwings(BotMain* bot, Steps& one, double time)
{
    Information* const own = selfOf(bot);
    if (!isOnFoot(own) || !bot->getPlayer() || !bot->getPlayer()->getCameraTransformation())
        return;
    const Mat4& camera = *static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    const Swings::What what = one.swings.add(time, std::atan2(camera.m[10], camera.m[8]));
    if (what == Swings::None)
        return;
    Totals& s = of(bot->getSide());
    ++(what == Swings::Spun ? s.spins : s.shakes);
    if (what == Swings::Shook && time - one.spoke < 5.0)
        return;
    one.spoke = time;
    say(LogStats, "%s: team %d bot %u, %s%s%s", what == Swings::Spun ? "turned right round" : "his gun shakes", bot->getSide(), bot->getBotId(), doingWhat(bot).c_str(),
        looksSay(bot).c_str(), aimSays(bot).c_str());
}

// Down from a wall or a roof: from where, and what he was about.
void seeFall(BotMain* bot, Steps& one, double time)
{
    if (one.known < 2)
        one.onFoot = time;
    if (time - one.onFoot < 6.0)            // out of a helicopter, or into the game under a parachute
    {
        one.falls = false;
        return;
    }
    const float down = one.at[1].y - one.at[0].y;       // between two looks; down some stairs he goes forward as fast as down
    const bool falls = down > 0.85f && down > 1.2f * flat(one.at[0], one.at[1]);
    if (falls && !one.falls)
    {
        one.fellFrom = one.at[1];
        for (int i = 2; i < std::min(one.known, 5); ++i)
            if (one.at[i].y > one.fellFrom.y)
                one.fellFrom = one.at[i];
        one.fellDoing = doingWhat(bot);
        if (*feetSay(bot))
            one.fellDoing += std::string(", by ") + feetSay(bot);
    }
    if (one.falls && !falls && one.fellFrom.y - one.at[0].y > 4.0f)
    {
        ++of(bot->getSide()).falls;
        Information* const own = selfOf(bot);
        say(LogStats, "fell: team %d bot %u, %.1f m down from %.0f/%.0f/%.0f to %.0f/%.0f/%.0f, health %.0f%%, %s", bot->getSide(), bot->getBotId(), one.fellFrom.y - one.at[0].y,
            one.fellFrom.x, one.fellFrom.y, one.fellFrom.z, one.at[0].x, one.at[0].y, one.at[0].z, own->getPhysical() ? own->getPhysical()->getHealth() * 100.0f : 0.0f,
            one.fellDoing.c_str());
    }
    one.falls = falls;
}

void observeWay(BotMain* bot)
{
    if (!(tuning().Observer_active > 0.0f))
        return;
    const double time = now();
    Steps& one = steps[bot->getBotId()];
    seeSwings(bot, one, time);
    if (time - one.time < 0.199 && time >= one.time)
        return;
    Information* const own = selfOf(bot);
    IAIPlayer* const player = bot->getPlayer();
    const bool goes = (isOnFoot(own) || swims(own)) && player && !player->isClimbingLadder() && !bot->isAutoController();
    if (!goes || time - one.time > 0.5 || time < one.time)
    {
        endHeld(bot, one, one.time);
        one.known = one.wanted = 0;         // a new life, or a pause in the measure
    }
    one.time = time;
    if (!goes)
        return;
    for (int i = kSteps - 1; i > 0; --i)
        one.at[i] = one.at[i - 1];
    one.at[0] = standsAt(own);
    one.known = std::min(one.known + 1, kSteps);
    seeFall(bot, one, time);
    const float went = one.known > 1 ? flat(one.at[0], one.at[1]) : 0.0f;
    const bool crawls = own->getSoldierPose() == SPLying && went > 0.08f;
    Totals& all = of(bot->getSide());
    all.crawled += crawls ? went : 0.0f;
    all.crawls += crawls && !one.crawls ? 1 : 0;
    one.crawls = crawls;
    seeHeld(bot, one, time);
    const float x = one.at[0].x - one.at[3].x, z = one.at[0].z - one.at[3].z, metres = std::sqrt(x * x + z * z);
    if (one.known < 4)
        one.wentAt = -1000.0;
    if (one.known < 4 || metres < 1.2f)
        return;
    if (time - one.wentAt < 1.3 && (x * one.wentX + z * one.wentZ) / metres < -0.5f)
    {
        ++of(bot->getSide()).turns;
        const char* const what = doing(bot);
        say(LogStats, "turned back: team %d bot %u at %.0f/%.0f/%.0f, %s", bot->getSide(), bot->getBotId(), one.at[0].x,
            one.at[0].y, one.at[0].z, what ? what : "the original");
    }
    else if (time - one.wentAt < 0.6)
        return;                             // the way he went 0.6 s ago is what counts
    one.wentAt = time;
    one.wentX = x / metres;
    one.wentZ = z / metres;
}

void observe(BotMain* bot, BotBehaviour* const* behaviours, int count)
{
    if (!(tuning().Observer_active > 0.0f))
        return;
    const double time = now();
    if (time < lastTime - 1.0)
    {
        watched.clear();                    // the next map
        steps.clear();
        totals[0] = totals[1] = totals[2] = Totals();
        reported = time;
    }
    lastTime = time;
    if (time - reported > 30.0)
    {
        if (advanced(LayerBot) && thinkStats().microseconds > 0.0)
            say(LogStats, "brain: %.1f ms for the last %.0f s of the round, %.2f ms in the worst frame",
                thinkStats().microseconds / 1000.0, time - reported, thinkStats().worst / 1000.0);
        thinkStats() = ThinkStats();
        const DetourStats& round = detourStats();
        if (round.looks > 0)
            say(LogStats, "legs: %.1f ms for the last %.0f s, %.2f ms at worst; %d looks ahead, %d searches, %d ways found, %d times "
                          "none, %d jumps (%d in vain), %d hung, %d turned back, %d questions", round.microseconds / 1000.0,
                time - reported, round.worst / 1000.0, round.looks, round.searches, round.found, round.shut, round.hops,
                round.missed, round.hung, round.turned, round.questions);
        detourStats() = DetourStats();
        reported = time;
        for (int side = 1; side <= 2; ++side)
        {
            write(side);
            writeDoing(side);
            writePace(side);
        }
    }
    Watched& one = watched[bot->getBotId()];
    Information* const own = selfOf(bot);
    if (!isOnFoot(own) || bot->isAutoController())
    {
        if (own && !own->isOfType(ITSoldier) && own->isPrimary() && own->getMobile() && !bot->isAutoController())
            writeDriver(bot, own, behaviours, count, time);
        const bool down = bot->isDead() || bot->getManDown()
                          || (own && own->getPhysical() && own->getPhysical()->getManDown());
        of(bot->getSide()).deaths += one.soldier != kNobody && down ? 1 : 0;
        of(bot->getSide()).aboard += !down && own && !own->isOfType(ITSoldier) && time - one.time < 5.0 ? time - one.time : 0.0;
        endRun(one, of(bot->getSide()));
        endArmour(one, of(bot->getSide()));
        one = Watched();
        one.time = time;
        return;
    }
    if (time - one.time < 0.5)
        return;
    const Vec3 at = standsAt(own);
    if (one.soldier != bot->getCurrentEquipment() || time - one.time > 5.0)
    {
        endRun(one, of(bot->getSide()));
        endArmour(one, of(bot->getSide()));
        one = Watched();
        one.side = bot->getSide();
        one.bot = bot->getBotId();
        one.soldier = bot->getCurrentEquipment();
        one.time = time;
        one.at = at;
        return;
    }
    const double passed = time - one.time;
    const float moved = flat(at, one.at);
    one.time = time;
    one.at = at;

    // The three nearest enemies on foot: does one of them have him in a clear line? And a tank?
    const int pose = own->getSoldierPose();
    const float body = pose == SPLying ? 0.3f : pose == SPCrouching ? 0.7f : 1.1f;       // the middle of what he shows
    std::vector<Foe> foes, tanks;
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIPlayer* const player = players[i];
        if (!player || player->getSide() == bot->getSide() || player->getSide() == 0 || !player->getIsAlive())
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        if (!object)
            continue;
        Information* const info = informationManager->getInformation(object->getInformation(bot->getSide()));
        const int his = info ? info->getSoldierPose() : SPStanding;
        const Vec3 eyes = !info || !info->isOfType(ITSoldier) ? above(object->getPosition(), kTurret)
                          : above(object->getPosition(), (his == SPLying ? kFlatEyes : his == SPCrouching ? kKneeEyes : kEyes) - kOrigin);
        const Foe foe = {flat(object->getPosition(), at), object, eyes};
        if (info && info->isOfType(ITGround) && !info->isOfType(ITFixed) && foe.away < 100.0f && info->getPhysical()
            && info->getPhysical()->getStrengthType() == 2 && info->getUnit() && info->getUnit()->getBattleStrengths()
            && info->getUnit()->getBattleStrengths()[0] >= 8.0f)
            tanks.push_back(foe);
        if (!info || !info->isOfType(ITSoldier) || !info->getPhysical() || info->getPhysical()->getManDown())
            continue;
        if (foe.away < 120.0f)
            foes.push_back(foe);
    }
    std::sort(foes.begin(), foes.end());
    bool seen = false;
    unsigned int by = kNobody;
    for (std::size_t i = 0; i < foes.size() && i < 3 && !seen; ++i)
    {
        seen = clearLine(foes[i].eyes, above(at, body), foes[i].object, own->getAIObject());
        by = seen ? foes[i].object->getInformation(bot->getSide()) : kNobody;
    }
    Totals& s = of(bot->getSide());
    if (moved < 0.25f && pose != SPLying && !bot->isFiring())
    {
        // docs/bot-soldiers.md: does he look at a wall?
        const Mat4& camera = *static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
        const Vec3 eyes = {camera.m[12], camera.m[13], camera.m[14]};
        const Vec3 ahead = {eyes.x + camera.m[8] * 2.5f, eyes.y + camera.m[9] * 2.5f, eyes.z + camera.m[10] * 2.5f};
        const int about = knowsThreat(bot) ? 1 : 0;
        s.rests[about] += passed;
        if (about)
            s.behind[howBehind(bot).substr(2)] += passed;
        if (!clearLine(eyes, ahead, own->getAIObject()))
        {
            s.stares[about] += passed;
            s.staring[doingWhat(bot) + howBehind(bot)] += passed;
        }
    }
    s.seenKnown += seen && knows(bot, by) ? passed : 0.0;
    if (seen && moved > 0.4f)
        (knows(bot, by) ? s.movedKnown : s.movedUnknown) += moved;
    s.seconds += passed;
    s.metres += moved;
    s.contact += foes.empty() ? 0.0 : passed;
    s.metresContact += foes.empty() ? 0.0 : moved;
    s.crouched += pose == SPCrouching ? passed : 0.0;
    s.prone += pose == SPLying ? passed : 0.0;
    s.seen += seen ? passed : 0.0;
    if (seen)
    {
        const io::PlayerInput* const input = bot->getInput();
        s.seenShooting += input && input->inputs[io::PIFire] > 0.0f ? passed : 0.0;
        const char* const what = doing(bot);
        s.seenDoing[what ? what : "the original"] += passed;
    }
    s.seenStanding += seen && pose == SPStanding ? passed : 0.0;
    s.metresSeen += seen ? moved : 0.0;
    if (seen && moved > 0.4f)
    {
        if (one.openRun == 0.0f)
            one.runFrom = at;
        one.openRun += moved;
        if (doing(bot))
            one.runDoing[doingWhat(bot) + (knowsThreat(bot) ? "" : " (knows of nobody)")] += moved;
    }
    else
        endRun(one, s);
    const IPIMobile* const mobile = own->getMobile();
    const Vec3 velocity = mobile ? own->getMobile()->getSpeed() : Vec3();
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    const io::PlayerInput* const keys = bot->getInput();
    const bool shoots = keys && keys->inputs[io::PIFire] > 0.0f;
    const std::string what = actionOf(bot, behaviours, count);
    s.doing[what] += passed;
    s.orders[orderOf(bot)] += passed;
    if (now() >= one.housedAt)
    {
        one.housedAt = now() + 1.0;
        one.housed = isShelter(at);
    }
    if (one.housed)
    {
        s.inside += passed;
        s.insideStill += speed < 0.4f ? passed : 0.0;
        s.insideDoing[what + ", " + orderOf(bot)] += passed;
    }
    (speed < 0.4f ? s.still : speed < 2.6f ? s.slow : speed < 5.0f ? s.jog : s.sprint) += passed;
    if (speed >= 0.4f)
    {
        const Mat4& stands = own->getTransformation();
        const float ahead = std::sqrt(stands.m[8] * stands.m[8] + stands.m[10] * stands.m[10]);
        const float cosine = ahead > 0.01f ? (stands.m[8] * velocity.x + stands.m[10] * velocity.z) / (ahead * speed) : 1.0f;
        s.sideways += cosine < 0.64f ? passed : 0.0;        // more than 50 degrees off the way he faces
    }
    else if (seen && !shoots)
        s.target += passed;
    else if (!seen && !shoots)
    {
        s.lost += passed;
        s.lostDoing[what] += passed;
    }
    if (speed < 0.4f && !shoots)
    {
        one.stillRun += static_cast<float>(passed);
        one.stillDoing[what] += static_cast<float>(passed);
    }
    else
        endStill(one);
    Vec3 goal = {0.0f, 0.0f, 0.0f};
    const bool sent = missionPlace(bot, own, goal);
    const float toGoal = flat(at, goal);
    if (sent && one.hasGoal && flat(goal, one.goal) < 0.5f && one.toGoal > 25.0f)
    {
        s.gain += one.toGoal - toGoal;
        s.gainTime += passed;
    }
    one.hasGoal = sent;
    one.goal = goal;
    one.toGoal = toGoal;
    std::sort(tanks.begin(), tanks.end());
    bool aimedAt = false;
    for (std::size_t i = 0; i < tanks.size() && i < 2 && !aimedAt; ++i)
        aimedAt = clearLine(tanks[i].eyes, above(at, body), tanks[i].object, own->getAIObject());
    if (aimedAt)
    {
        s.armour += passed;
        s.armourProne += pose == SPLying ? passed : 0.0;
        s.armourStill += speed < 0.4f ? passed : 0.0;
        s.armourDoing[what] += passed;
        one.armourRun += static_cast<float>(passed);
    }
    else
        endArmour(one, s);
    bool launcher = false;
    for (int i = 0; own->getArmament() && i < static_cast<int>(own->getArmament()->getWeapons().size()); ++i)
    {
        WeaponInfo* const one_ = WeaponInfoManager::m_instance->getInformation(own->getArmament()->getWeapon(i));
        if (!one_ || (one_->getWeaponType() != 0 && one_->getWeaponType() != 4))
            continue;
        const bool heavy = one_->getWeaponType() == 0 && !one_->getIsThrown() && one_->getStrength(2) > one_->getStrength(0);
        launcher = launcher || heavy;
        const double shot = one_->getWeapon()->getTimeOfFiring();
        double& last = one.fired[i];
        if (shot > last && last != 0.0)
            ++s.fired[one_->getWeaponType() == 4 ? 3 : one_->getIsThrown() ? 2 : heavy ? 1 : 0];
        last = shot == 0.0 ? -1.0 : shot;
    }
    s.launchers += launcher ? 1 : 0;
    ++s.looks;
    WeaponInfo* const weapon = inHands(own);
    const bool gun = weapon && weapon->getWeaponType() == 0 && !weapon->getIsThrown() && weapon->getMaxRange() > 15.0f;
    s.noGun += gun ? 0.0 : passed;
    s.noAmmo += weapon && weapon->getAmmo() == 0 ? passed : 0.0;
    if (!gun)
        s.hands[weapon ? weapon->getName() : "nothing"] += passed;
    if (!gun && aimedAt && time - one.barehanded > 2.0)
    {
        one.barehanded = time;
        say(LogStats, "barehanded: team %d bot %u, %s (type %d, %d left), %s, tank %.0f m away, %.1f m/s, posture %d", one.side,
            one.bot, weapon ? weapon->getName().c_str() : "nothing", weapon ? weapon->getWeaponType() : -1,
            weapon ? weapon->getAmmo() : 0, what.c_str(), tanks[0].away, speed, pose);
    }
    if (one.blastDue && pose == SPLying)
    {
        ++s.flat;
        one.blastDue = false;
    }
    else if (one.blastDue && time - one.blastTime > 2.5)
        one.blastDue = false;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
