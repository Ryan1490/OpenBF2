// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever does not show himself any more".
//
// An enemy they have seen near the place they hold or take, and who has gone into hiding, stays there as long as nobody comes for him: he
// waits for them, they wait for him. One or two of them go round to where they see that place from its side. The others stay, and fire at it.

#include "HuntBrain.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "HuntRules.h"
#include "TacticRules.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Chase { int side; Vec3 place; double until; };
std::map<unsigned int, Chase> chases;       // by bot

int matesOf(BotMain* bot, const Vec3& at, float within)
{
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    int count = 0;
    for (int i = 0; squad && i < squad->getNumberOfSquadMembers(); ++i)
    {
        SquadMember* const one = squad->getSquadMember(i);
        BotMain* const mate = one && one->isBot() ? static_cast<BotMain*>(one->getBot()) : 0;
        Information* const his = mate && mate != bot ? selfOf(mate) : 0;
        count += his && his->isOfType(ITSoldier) && !isGone(his) && flat(standsAt(his), at) < within ? 1 : 0;
    }
    return count;
}

int othersAfter(unsigned int bot, int side, const Vec3& place, double time)
{
    int count = 0;
    for (std::map<unsigned int, Chase>::const_iterator it = chases.begin(); it != chases.end(); ++it)
        count += it->first != bot && it->second.side == side && time < it->second.until && flat(it->second.place, place) < 12.0f ? 1 : 0;
    return count;
}

} // namespace

HuntStats& huntStats(int side)
{
    static HuntStats stats[3];
    return stats[side == 1 || side == 2 ? side : 0];
}

void forgetHunts()
{
    chases.clear();
    for (int side = 0; side < 3; ++side)
        huntStats(side) = HuntStats();
}

bool goesHunting(BotMain* bot, const CoverQuery& query, const Vec3& flag, float within, bool rests, float pressure, Hunt& hunt, Place& place)
{
    const Tuning& t = tuning();
    const double time = now();
    const unsigned int id = bot->getBotId();
    if (!(t.Hunt_active > 0.0f) || time < hunt.asked || time < hunt.rests)
        return false;
    hunt.asked = time + 0.7 + 0.6 * chance(id, static_cast<unsigned int>(time), 71);
    const int side = bot->getSide();
    const Vec3 at = standsAt(query.own);
    std::vector<Contact> known;
    contactsOf(bot, at, known, t.Hunt_longest, t.Hunt_within, 8);       // what his squad has seen, or somebody within earshot
    HuntRules rules;
    rules.within = t.Hunt_within;
    rules.after = t.Hunt_after;
    rules.longest = t.Hunt_longest;
    rules.most = static_cast<int>(t.Hunt_most);
    HuntFacts facts;
    facts.idle = static_cast<float>(time - hunt.idle);
    facts.pressure = pressure;
    facts.mates = matesOf(bot, at, 45.0f);
    const float drive = personalityOf(id).drive;
    FootNavigator feet(query.own);
    const Contact* man = 0;
    float least = 1e9f;
    for (std::size_t i = 0; i < known.size(); ++i)
    {
        const Contact& one = known[i];
        if (!one.soldier || one.fell || (one.handle != kNobody && isGone(informationManager->getInformation(one.handle))))
            continue;                       // of whoever fired unseen they know the place, more or less
        facts.away = flat(one.place, at);
        facts.unseen = static_cast<float>(time - one.time);
        facts.contested = within > 0.0f && flat(one.place, flag) < within;
        facts.after = othersAfter(id, side, one.place, time);
        const float cost = facts.away + facts.unseen - (facts.contested ? 30.0f : 0.0f);
        Vec3 stands = one.place;            // fire from an aircraft: there is nobody to go round
        if (cost < least && (rests || facts.contested) && goesAfter(facts, rules, drive) && (one.sure || feet.settle(at, stands)))
        {
            least = cost;
            man = &one;
        }
    }
    if (!man)
        return false;
    if (coverBusy())
    {
        hunt.asked = time;                  // the next frame
        return false;
    }
    // From his side: he looks to where the others are.
    std::vector<Contact> threats(1, *man);
    for (std::size_t i = 0; query.threats && i < query.threats->size() && threats.size() < 3; ++i)
        if (flat((*query.threats)[i].place, man->place) > 4.0f)
            threats.push_back((*query.threats)[i]);
    CoverQuery ask = query;
    ask.threats = &threats;
    ask.purpose = PurposeFlank;
    ask.anchors.clear();
    const float from = std::atan2(at.z - man->place.z, at.x - man->place.x), first = chance(id, static_cast<unsigned int>(time), 72) < 0.5f ? 1.0f : -1.0f;
    static const float turns[] = {1.5f, -1.5f, 1.0f, -1.0f, 2.1f, -2.1f};
    for (std::size_t i = 0; i < sizeof(turns) / sizeof(turns[0]) && ask.anchors.size() < 4; ++i)
    {
        const float angle = from + turns[i] * first;
        Vec3 spot = {man->place.x + std::cos(angle) * 14.0f, man->place.y, man->place.z + std::sin(angle) * 14.0f};
        if (feet.settle(at, spot))
            ask.anchors.push_back(spot);
    }
    hunt.rests = time + 5.0;                // whatever comes of this
    if (ask.anchors.empty() || !findCover(ask, t.Cover_worst, place))
        return false;
    hunt.on = true;
    hunt.man = *man;
    hunt.since = time;
    hunt.there = -1.0;
    const Chase mine = {side, man->place, time + 40.0};
    chases[id] = mine;
    ++huntStats(side).sent;
    const float beside = apartBy(std::atan2(place.at.z - man->place.z, place.at.x - man->place.x), from) * 57.2958f;
    say(LogBot, "bot %u: goes after one who hides at %.0f/%.0f, %.0f m away, unseen for %.0f s: to %.0f/%.0f, %.0f degrees to his side, %.0f m from him, "
                "%.0f m to go, %.0f%% of it in sight%s", id, man->place.x, man->place.z, flat(man->place, at), time - man->time, place.at.x,
        place.at.z, beside, place.spot.threat, place.spot.way, place.spot.exposedWay * 100.0f,
        within > 0.0f && flat(man->place, flag) < within ? "; he keeps the flag from them" : "");
    return true;
}

void stopHunt(BotMain* bot, Hunt& hunt, const char* why)
{
    if (!hunt.on)
        return;
    const double time = now();
    HuntStats& stats = huntStats(bot->getSide());
    ++(why[0] == 'h' ? stats.met : why[0] == 'n' ? stats.empty : stats.broken);         // the words of huntEnds
    hunt.on = false;
    hunt.idle = time;
    hunt.rests = time + 6.0 + 6.0 * chance(bot->getBotId(), static_cast<unsigned int>(time), 73);
    chases.erase(bot->getBotId());
    if (tuning().Log_every > 0.0f)
        say(LogBot, "bot %u: no longer after him, %.0f s: %s", bot->getBotId(), time - hunt.since, why);
}

const char* huntEnds(BotMain* bot, Hunt& hunt, bool arrived, bool sees, bool called)
{
    const double time = now();
    const char* why = 0;
    if (called)
        why = "something else to do";
    else if (hunt.man.handle != kNobody && isGone(informationManager->getInformation(hunt.man.handle)))
        why = "he is down";
    else if (time - hunt.since > 30.0)
        why = "it takes too long";
    else if (arrived)
    {
        if (hunt.there < 0.0)
            hunt.there = time;
        if (sees && time - hunt.there > 6.0)
            why = "he has him in sight";
        else if (!sees && time - hunt.there > 2.5)
        {
            why = "nobody there any more";
            nobodyThere(bot, hunt.man.place, 7.0f, hunt.there);
        }
    }
    if (why)
        stopHunt(bot, hunt, why);
    return why;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
