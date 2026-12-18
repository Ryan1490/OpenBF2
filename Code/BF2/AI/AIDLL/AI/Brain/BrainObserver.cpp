// [CHOSEN, not recovered] docs/bot-brain.md

#include "BrainObserver.h"

#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CoverMap.h"
#include "SoldierBrain.h"
#include "../AIBot/BotMain.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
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
    std::map<std::string, float> runDoing;  // what he was at, in metres
    Vec3 runFrom = {0.0f, 0.0f, 0.0f};
    unsigned int bot = kNobody;
    bool blastDue = false;                  // a blast was close: does he go flat?
    double blastTime = 0.0;
};

struct Totals
{
    double seconds = 0.0, contact = 0.0, seen = 0.0, seenStanding = 0.0, prone = 0.0, crouched = 0.0;
    double metres = 0.0, metresSeen = 0.0, metresContact = 0.0, runMetres = 0.0;
    int runs = 0, longRuns = 0;             // stretches in sight: all of them, those longer than 25 m
    int blasts = 0, flat = 0, deaths = 0;
    int hits = 0, misses = 0;               // bullets that came at them
    double seenShooting = 0.0;              // of the time in an enemy's sight
    std::map<std::string, double> seenDoing;
};

struct Foe
{
    float away;
    IAIObject* object;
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
                  "%.0f%%; deaths on foot %d, one per %.0f s; searches for cover %d, found %d, %d lines",
        side, s.runs, s.runs ? s.runMetres / s.runs : 0.0, s.longRuns, s.blasts, share(s.flat, s.blasts), s.deaths,
        s.deaths ? s.seconds / s.deaths : 0.0, coverStats().searches, coverStats().found, coverStats().rays);
}

void writeDoing(int side)
{
    const Totals& s = totals[side];
    std::ostringstream text;
    for (std::map<std::string, double>::const_iterator it = s.seenDoing.begin(); it != s.seenDoing.end(); ++it)
        text << ", " << it->first << " " << static_cast<int>(share(it->second, s.seen) + 0.5) << "%";
    if (s.seen > 0.0)
        say(LogStats, "team %d, in sight: shooting %.0f%%%s; bullets at them: %d, %.0f%% hit", side,
            share(s.seenShooting, s.seen), text.str().c_str(), s.hits + s.misses, share(s.hits, s.hits + s.misses));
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

void observe(BotMain* bot)
{
    if (!(tuning().Observer_active > 0.0f))
        return;
    const double time = now();
    if (time < lastTime - 1.0)
    {
        watched.clear();                    // the next map
        totals[0] = totals[1] = totals[2] = Totals();
        reported = time;
    }
    lastTime = time;
    if (time - reported > 60.0)
    {
        reported = time;
        for (int side = 1; side <= 2; ++side)
        {
            write(side);
            writeDoing(side);
        }
    }
    Watched& one = watched[bot->getBotId()];
    Information* const own = selfOf(bot);
    if (!isOnFoot(own) || bot->isAutoController())
    {
        const bool down = bot->isDead() || bot->getManDown()
                          || (own && own->getPhysical() && own->getPhysical()->getManDown());
        of(bot->getSide()).deaths += one.soldier != kNobody && down ? 1 : 0;
        endRun(one, of(bot->getSide()));
        one = Watched();
        return;
    }
    if (time - one.time < 0.5)
        return;
    const Vec3 at = own->getPosition();
    if (one.soldier != bot->getCurrentEquipment() || time - one.time > 5.0)
    {
        endRun(one, of(bot->getSide()));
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

    // The three nearest enemies on foot: does one of them have him in a clear line?
    std::vector<Foe> foes;
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIPlayer* const player = players[i];
        if (!player || player->getSide() == bot->getSide() || player->getSide() == 0 || !player->getIsAlive())
            continue;
        IAIObject* const object = player->getCurrentVehicle();
        Information* const info = object ? informationManager->getInformation(object->getInformation(bot->getSide())) : 0;
        if (!info || !info->isOfType(ITSoldier) || !info->getPhysical() || info->getPhysical()->getManDown())
            continue;
        const Foe foe = {flat(object->getPosition(), at), object};
        if (foe.away < 120.0f)
            foes.push_back(foe);
    }
    std::sort(foes.begin(), foes.end());
    bool seen = false;
    for (std::size_t i = 0; i < foes.size() && i < 3 && !seen; ++i)
        seen = clearLine(above(foes[i].object->getPosition(), kEyes), above(at, kChest), foes[i].object, own->getAIObject());
    const int pose = own->getSoldierPose();
    Totals& s = of(bot->getSide());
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
        if (const char* const what = doing(bot))
            one.runDoing[what] += moved;
    }
    else
        endRun(one, s);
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
