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
#include "EarBrain.h"
#include "HuntRules.h"
#include "Objectives.h"
#include "SoldierBrain.h"
#include "TacticRules.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Chase { int side, squad; Vec3 place; double until; Contact man; bool looks, there; };
std::map<unsigned int, Chase> chases;       // by bot
struct Looked { int side; Vec3 at; double time; };
std::vector<Looked> looked;                 // where one of them has been to look for whom nobody sees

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

// Whether somebody stands on something that has been built: a roof, a floor above the ground.
bool isRaised(const Vec3& at)
{
    return at.y - static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(at.x, at.z) > 2.2f;
}

// As the game counts who is at a flag: in space.
bool within(const Vec3& at, const Vec3& pole, float radius)
{
    const float away = flat(at, pole), up = at.y + kOrigin - pole.y;
    return away * away + up * up < radius * radius;
}

// Where to on the same floor, by the stairs or the ladder: a few metres from him, on the side one comes from. As high is not enough: a street
// on a slope is as high as the roof beside it, and a gap lies between them. From there one walks straight up to him. False: no way up.
bool upTo(FootNavigator& feet, const Vec3& at, const Contact& man, Vec3& place)
{
    static const float rings[] = {8.0f, 5.0f, 2.5f};
    float least = 1e9f;
    for (std::size_t r = 0; r < sizeof(rings) / sizeof(rings[0]) && least > 1e8f; ++r)
        for (int i = 0; i < 8; ++i)
        {
            const float angle = i * 0.78539816f;
            Vec3 on = {man.place.x + std::cos(angle) * rings[r], man.place.y, man.place.z + std::sin(angle) * rings[r]};
            if (!feet.settle(at, on) || std::fabs(on.y - man.place.y) > 1.2f || flat(on, man.place) < 1.5f || flat(on, at) >= least)
                continue;
            Vec3 end = on;
            feet.straight(on, man.place, end);
            if (flat(end, man.place) > 2.0f)
                continue;
            least = flat(on, at);
            place = on;
        }
    return least < 1e8f;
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
    looked.clear();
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
    // On a roof, or another floor: from beside him down here nobody sees him. Up to him; or, without a way up, to where one sees the roof.
    const bool raised = isRaised(man->place) && std::fabs(man->place.y - at.y) > 2.2f;
    const bool climbs = raised && upTo(feet, at, *man, place.at);
    const float away = raised ? 27.0f : 14.0f;
    for (std::size_t i = 0; !climbs && i < sizeof(turns) / sizeof(turns[0]) && ask.anchors.size() < 4; ++i)
    {
        const float angle = from + turns[i] * first;
        Vec3 spot = {man->place.x + std::cos(angle) * away, raised ? at.y : man->place.y, man->place.z + std::sin(angle) * away};
        if (feet.settle(at, spot))
            ask.anchors.push_back(spot);
    }
    hunt.rests = time + 5.0;                // whatever comes of this
    if (climbs)
    {
        place.spot = Spot();
        place.spot.view = true;
        place.spot.threat = flat(place.at, man->place);
        place.spot.way = metresTo(at, place.at);
        place.score = 1.0f;
    }
    else if (ask.anchors.empty() || !findCover(ask, t.Cover_worst, place))
        return false;
    hunt.longest = climbs ? 60.0 : 30.0;
    hunt.on = true;
    hunt.man = *man;
    hunt.since = time;
    hunt.there = -1.0;
    const Chase mine = {side, squadKey(bot), man->place, time + hunt.longest + 10.0, *man, false, false};
    hunt.looks = false;
    chases[id] = mine;
    ++huntStats(side).sent;
    const float beside = apartBy(std::atan2(place.at.z - man->place.z, place.at.x - man->place.x), from) * 57.2958f;
    say(LogBot, "bot %u: goes after one who hides at %.0f/%.0f, %.0f m away, unseen for %.0f s: to %.0f/%.0f, %.0f degrees to his side, %.0f m from him, "
                "%.0f m to go, %.0f%% of it in sight%s%s", id, man->place.x, man->place.z, flat(man->place, at), time - man->time, place.at.x,
        place.at.z, beside, place.spot.threat, place.spot.way, place.spot.exposedWay * 100.0f,
        within > 0.0f && flat(man->place, flag) < within ? "; he keeps the flag from them" : "",
        climbs ? "; up to him, he is on a roof or another floor" : raised ? "; to where one sees the roof, there is no way up" : "");
    return true;
}

bool goesAfterTank(BotMain* bot, const CoverQuery& query, const Contact& tank, float reach, float pressure, Hunt& hunt, Place& place)
{
    const double time = now();
    const unsigned int id = bot->getBotId();
    if (time < hunt.asked || time < hunt.rests || pressure > 0.5f || reach < 20.0f || coverBusy())
        return false;
    hunt.asked = time + 0.8 + 0.6 * chance(id, static_cast<unsigned int>(time), 75);
    const int side = bot->getSide();
    const Vec3 at = standsAt(query.own);
    int others = 0;
    for (std::map<unsigned int, Chase>::const_iterator it = chases.begin(); it != chases.end(); ++it)
        others += it->first != id && it->second.side == side && time < it->second.until && it->second.man.handle == tank.handle ? 1 : 0;
    CoverQuery ask = query;
    if (others > 2 || flat(tank.place, at) > reach + 55.0f || !gunPoints(informationManager->getInformation(tank.handle), ask.gun))
        return false;
    std::vector<Contact> threats(1, tank);
    for (std::size_t i = 0; query.threats && i < query.threats->size() && threats.size() < 3; ++i)
        if ((*query.threats)[i].handle != tank.handle)
            threats.push_back((*query.threats)[i]);
    ask.threats = &threats;
    ask.purpose = PurposeAmbush;
    ask.reach = reach;
    ask.radius = 12.0f;
    ask.anchors.clear();
    ask.anchors.push_back(at);
    FootNavigator feet(query.own);
    const float gun = std::atan2(ask.gun.y, ask.gun.x), away = std::min(0.55f * reach, 45.0f);
    static const float turns[] = {1.6f, -1.6f, 2.3f, -2.3f, 3.1f};
    for (std::size_t i = 0; i < sizeof(turns) / sizeof(turns[0]) && ask.anchors.size() < 4; ++i)
    {
        Vec3 spot = {tank.place.x + std::cos(gun + turns[i]) * away, tank.place.y, tank.place.z + std::sin(gun + turns[i]) * away};
        if (flat(spot, at) < 70.0f && feet.settle(at, spot))
            ask.anchors.push_back(spot);
    }
    hunt.rests = time + 1.5;                // it drives on: to another place, if it is not in sight from this one
    if (!findCover(ask, tuning().Cover_worst, place))
        return false;
    hunt.on = hunt.tank = true;
    hunt.looks = false;
    hunt.man = tank;
    hunt.since = time;
    hunt.there = -1.0;
    hunt.longest = 12.0 + place.spot.way / 3.0;
    const Chase mine = {side, squadKey(bot), tank.place, time + hunt.longest, tank, true, false};
    chases[id] = mine;
    ++huntStats(side).tanks;
    say(LogBot, "bot %u: goes for a tank at %.0f/%.0f, %.0f m away: to %.0f/%.0f, %.0f m to go, %.0f m from it, %.0f%% round its gun, %s, %.0f%% of the way in sight (score %.2f)", id,
        tank.place.x, tank.place.z, flat(tank.place, at), place.at.x, place.at.z, place.spot.way, place.spot.gun, place.spot.aside * 100.0f,
        place.spot.hidesCrouched ? "hides crouched" : place.spot.hidesProne ? "hides prone" : "open", place.spot.exposedWay * 100.0f, place.score);
    return true;
}

bool goesLooking(BotMain* bot, Information* own, const Vec3& pole, float radius, float pressure, Hunt& hunt, Place& place)
{
    const Tuning& t = tuning();
    const double time = now();
    const unsigned int id = bot->getBotId(), turn = static_cast<unsigned int>(time);
    const Vec3 at = standsAt(own);
    if (!within(at, pole, radius))
        hunt.atFlag = -1.0;
    else if (hunt.atFlag < 0.0)
        hunt.atFlag = time;
    if (!(t.Hunt_active > 0.0f) || hunt.atFlag < 0.0 || time < hunt.lookNot || pressure > 0.45f || coverBusy())
        return false;
    hunt.lookNot = time + 0.7 + 0.6 * chance(id, turn, 74);
    const int side = bot->getSide(), squad = squadKey(bot);
    // Somebody walks about there: one goes to where he hears him, whether the flag turns or not.
    const Clue* const steps = time - hunt.idle > 2.0 ? clueFor(bot, true) : 0;
    const bool byEar = steps && steps->heard.what == NoiseSteps && flat(steps->place, pole) < radius * 1.3f;
    if (!byEar && (time - hunt.idle < t.Hunt_search || !looksNow(std::min(static_cast<float>(time - hunt.atFlag), stalledFor(pole, side)), t.Hunt_search)))
        return false;
    int others = 0;
    for (std::map<unsigned int, Chase>::const_iterator it = chases.begin(); it != chases.end(); ++it)
        others += it->first != id && it->second.squad == squad && time < it->second.until ? 1 : 0;
    if (others >= std::max(1, std::min(static_cast<int>(t.Hunt_most), (matesOf(bot, at, 45.0f) + 1) / 2)))
        return false;
    while (!looked.empty() && time - looked.front().time > 40.0)
        looked.erase(looked.begin());
    FootNavigator feet(own);
    float least = 1e9f;
    if (byEar)
    {
        Vec3 spot = steps->place;
        if (!feet.settle(at, spot) || flat(spot, at) + std::fabs(spot.y - at.y) < 3.0f)
            return false;
        place.at = spot;
        least = 0.0f;
    }
    for (int i = 0; i < 10 && !byEar; ++i)
    {
        const float angle = 6.2831853f * chance(id, turn, 200 + i), out = radius * (0.2f + 0.7f * chance(id, turn, 220 + i));
        Vec3 spot = {pole.x + std::cos(angle) * out, pole.y + radius * 0.35f * (i % 3), pole.z + std::sin(angle) * out};
        if (!feet.settle(at, spot) || !within(spot, pole, radius) || flat(spot, at) + std::fabs(spot.y - at.y) < 4.0f)
            continue;
        bool known = clearLine(above(at, kEyes), above(spot, 0.6f), own->getAIObject());
        for (std::size_t j = 0; j < looked.size() && !known; ++j)
            known = looked[j].side == side && flat(looked[j].at, spot) < 5.0f && std::fabs(looked[j].at.y - spot.y) < 1.5f;
        const float cost = metresTo(at, spot) - (isRaised(spot) && spot.y - at.y > 2.2f ? 14.0f : 0.0f);
        if (known || cost >= least)
            continue;
        least = cost;
        place.at = spot;
    }
    if (least > 1e8f)
        return false;
    const bool up = isRaised(place.at) && std::fabs(place.at.y - at.y) > 2.2f;
    place.spot = Spot();
    place.spot.view = true;
    place.spot.way = metresTo(at, place.at);
    place.score = 1.0f;
    hunt.man = Contact();
    hunt.man.place = place.at;
    hunt.man.time = time;
    hunt.man.sure = false;
    hunt.on = hunt.looks = true;
    hunt.since = time;
    hunt.there = -1.0;
    hunt.longest = up ? 45.0 : 25.0;
    const Chase mine = {side, squad, place.at, time + hunt.longest + 5.0, hunt.man, true, false};
    chases[id] = mine;
    ++huntStats(side).looked;
    if (byEar)
        say(LogBot, "bot %u: hears somebody walk near the flag: looks for him at %.0f/%.0f, %.0f m away%s", id, place.at.x, place.at.z, place.spot.way,
            up ? ", on a roof or another floor" : "");
    else
        say(LogBot, "bot %u: the flag has not turned for %.0f s and nobody is in sight: looks for him at %.0f/%.0f, %.0f m away%s", id, stalledFor(pole, side),
            place.at.x, place.at.z, place.spot.way, up ? ", on a roof or another floor" : "");
    return true;
}

bool mateGoesTo(BotMain* bot, Contact& man)
{
    const int squad = squadKey(bot);
    const double time = now();
    for (std::map<unsigned int, Chase>::const_iterator it = chases.begin(); it != chases.end(); ++it)
        if (it->first != bot->getBotId() && it->second.squad == squad && time < it->second.until && !it->second.looks && !it->second.there)
        {
            man = it->second.man;
            return true;
        }
    return false;
}

void dropHunt(unsigned int bot) { chases.erase(bot); }

bool grenadeAt(BotMain* bot, float least, float most, float blast, Vec3& at)
{
    const float after = tuning().Hunt_grenade;
    Information* const own = controls(bot) && after > 0.0f ? selfOf(bot) : 0;
    if (!own || seesAnEnemy(bot))
        return false;                       // whom he sees he shoots at
    const double time = now();
    const Vec3 from = standsAt(own);
    std::vector<Contact> known;
    contactsOf(bot, from, known, after + 10.0, most, 8);
    float nearest = 1e9f;
    for (std::size_t i = 0; i < known.size(); ++i)
    {
        const Contact& one = known[i];
        const float away = flat(one.place, from);
        if (!one.soldier || one.fell || (one.handle != kNobody && isGone(informationManager->getInformation(one.handle))) || away >= nearest
            || !lobs(away, static_cast<float>(time - one.time), least, most, blast, after)
            || othersAfter(kNobody, bot->getSide(), one.place, time))       // one of ours is on his way there
            continue;
        Vec3 stands = one.place;
        if (!one.sure && !FootNavigator(own).settle(from, stands))
            continue;
        nearest = away;
        at = one.place;
    }
    return nearest < 1e8f;
}

bool groupAt(BotMain* bot, float least, float most, float blast, int few, Vec3& at)
{
    Information* const own = controls(bot) ? selfOf(bot) : 0;
    if (!own)
        return false;
    const double time = now();
    const Vec3 from = standsAt(own);
    std::vector<std::pair<Vec3, bool> > men;    // where one stands, and whether a shell gets there before he is gone
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        if (!it->second || !(it->second->m_flags & SensedObject::SENSE_SEEN) || time - it->second->m_lastSeenTime > 2.0)
            continue;
        Information* const him = informationManager->getInformation(it->second->m_handle);
        if (!him || him->getSide() == 0 || him->getSide() == bot->getSide() || isGone(him))
            continue;
        const float away = flat(him->getPosition(), from);
        if (away < 20.0f)
            return false;                   // that one he shoots at
        if (him->isOfType(ITSoldier))
            men.push_back(std::make_pair(him->getPosition(), him->getMobile() && him->getMobile()->getSpeedMagnitude() < 2.5f && away >= std::max(least, blast + 1.5f) && away <= most));
    }
    int best = std::max(few, 1) - 1;
    for (std::size_t i = 0; i < men.size(); ++i)
    {
        int there = 0;
        for (std::size_t j = 0; men[i].second && j < men.size(); ++j)
            there += flat(men[i].first, men[j].first) < blast * 0.8f && std::fabs(men[i].first.y - men[j].first.y) < 3.0f;
        if (there > best)
        {
            best = there;
            at = above(men[i].first, -0.9f);
        }
    }
    return best >= std::max(few, 1);
}

void stopHunt(BotMain* bot, Hunt& hunt, const char* why)
{
    hunt.tank = false;
    if (!hunt.on)
        return;
    const double time = now();
    HuntStats& stats = huntStats(bot->getSide());
    hunt.on = false;
    if (hunt.looks)
    {
        const Looked been = {bot->getSide(), hunt.man.place, time};
        looked.push_back(been);
        stats.found += why[0] == 'h' ? 1 : 0;
        hunt.looks = false;
        hunt.lookNot = time + 1.0;
        chases.erase(bot->getBotId());
        if (tuning().Log_every > 0.0f)
            say(LogBot, "bot %u: has looked there, %.0f s: %s", bot->getBotId(), time - hunt.since, why);
        return;
    }
    ++(why[0] == 'h' ? stats.met : why[0] == 'n' ? stats.empty : stats.broken);         // the words of huntEnds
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
    else if (hunt.looks && sees)
        why = "he has him in sight";
    else if (time - hunt.since > hunt.longest)
        why = "it takes too long";
    else if (arrived)
    {
        if (hunt.there < 0.0)
        {
            hunt.there = time;
            const std::map<unsigned int, Chase>::iterator mine = chases.find(bot->getBotId());
            if (mine != chases.end())
                mine->second.there = true;  // now the others hold their fire: he sees the place himself
        }
        if (hunt.tank)
            why = time - hunt.there > (sees ? 14.0 : 2.5) ? sees ? "he has had his shots at it" : "it is not in sight from there" : 0;
        else if (sees && time - hunt.there > 6.0)
            why = "he has him in sight";
        else if (!sees && time - hunt.there > 2.5)
        {
            why = "nobody there any more";
            if (!hunt.looks)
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
