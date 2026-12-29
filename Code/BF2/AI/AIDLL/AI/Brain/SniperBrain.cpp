// [CHOSEN, not recovered] docs/bot-snipers.md

#include "SniperBrain.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CommandRules.h"
#include "CommanderBrain.h"
#include "GearBrain.h"
#include "GearRules.h"
#include "Lookouts.h"
#include "Nests.h"
#include "Objectives.h"
#include "RopeBrain.h"
#include "SoldierBrain.h"
#include "SquadBrain.h"
#include "ToolUse.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/BFPhysics.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const int kLeastSquad = 3;                  // two go on without him: with four, a side of twelve in squads of three had none
const int kNestTask = -700000;              // the numbers of his tasks, none of a squad
const int kNestWay = 0x00500000;            // and of his ways

// One that he would take, until he knows what the way there is like.
struct Pick
{
    Nest nest;
    Vec3 middle = {0.0f, 0.0f, 0.0f};
    float his = 0.0f, open = -1.0f;         // `open` < 0: not known yet
};

struct Mind
{
    unsigned int soldier = kNobody;
    std::vector<Pick> picks;
    double picksAt = 0.0;
    Vec3 picksFrom = {0.0f, 0.0f, 0.0f};

    // ---- his nest
    bool post = false;                      // a lookout above a flag of ours, not a nest that looks at one
    bool has = false, there = false, near = false;          // `near`: his leader wants him about there, not 60 metres off
    Vec3 nest = {0.0f, 0.0f, 0.0f}, middle = {0.0f, 0.0f, 0.0f};
    bool walks = true;
    float high = 0.0f;
    Vec3 views[kNestViews];
    int count = 0;
    double since = 0.0, thereAt = 0.0, next = 0.0, slot = -1000.0;
    float way = 0.0f;                       // metres to it as he set out
    int shots = 0;                          // from this one
    bool elsewhere = false;                 // his squad is after something else
    double lookSince = -1.0;                // since when he looks for one
    double hot = 0.0, hotAt = -1000.0, hotAsked = 0.0;      // under fire there: seconds, and when last
    float sound = 1.0f;                     // his health as he came there
    bool left = false;                      // and the last one he had
    Vec3 last = {0.0f, 0.0f, 0.0f};
    int roped = 0;                          // hooks of his that had missed before it
    bool trapped = false, reported = false;
    double askedAt = -1.0;
    bool answer = false;
    const char* no = 0;                     // why he has none
    Task task;

    // ---- the man in his scope
    unsigned int mark = kNobody;
    double markAt = 0.0, seenAt = -1000.0, chosenAt = -1000.0, aimsAt = 0.0, clearAt = 0.0, spotted = -1000.0;
    Vec3 place = {0.0f, 0.0f, 0.0f}, speed = {0.0f, 0.0f, 0.0f};        // his, as he was seen last
    Vec3 point = {0.0f, 0.0f, 0.0f};        // what he aims at of him
    float away = 0.0f;
    bool head = false, clear = false, soldierly = true;
    float wrongX = 0.0f, wrongY = 0.0f, wrongLead = 0.0f;
    int shotsAt = 0, vain = 0;              // `vain`: running, without a scratch on him
    float health = 1.0f;
    unsigned int draws = 0;
    unsigned int shun = kNobody;            // no shot at this one for a while
    double shunUntil = -1.0;
    Turning yaw, pitch;
    double turnedAt = -1.0;
    bool turnedUp = false;
    Vec3 looks = {0.0f, 0.0f, 1.0f};
    float narrowest = 1000.0f;              // how wide the rifle shot at best since he aims
    int rounds = -1;
    float missed = 0.0f;                    // metres beside it as he pressed
    double pressedAt = 0.0;

    // ---- his fingers
    KeyPress zoom, fire;
    bool scoped = false;
    double scanAt = -1000.0;
    int scan = 0;
    bool eyes = false, known = false;
    Vec3 knownAt = {0.0f, 0.0f, 0.0f};
};

std::map<unsigned int, Mind> minds;         // by bot
int lastTask = 0;

Mind* mindOf(Bot* bot)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    return it == minds.end() || it->second.soldier != bot->getCurrentEquipment() ? 0 : &it->second;
}

// Nobody of his side goes there for a while.
void spoils(const Mind& mind, Bot* bot, double seconds)
{
    if (mind.near || mind.post)
        spoilLookout(mind.nest, seconds);
    else
        spoilNest(mind.nest, bot->getSide(), seconds);
}

Mind& freshMind(Bot* bot)
{
    Mind& mind = minds[bot->getBotId()];
    if (mind.soldier != bot->getCurrentEquipment())
    {
        const unsigned int draws = mind.draws;
        const double slot = mind.slot;
        if (mind.has && mind.there && now() - mind.askedAt < 5.0)
            spoils(mind, bot, 90.0);     // he was killed in it: they know the place
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
        mind.draws = draws;
        mind.slot = slot;
    }
    return mind;
}

// The rifle one shoots from afar with, -1 without one that has rounds.
int rifleOf(Information* own)
{
    int best = -1;
    float reach = 0.0f;
    for (int i = 0; i < countOfWeapons(own); ++i)
    {
        WeaponInfo* const one = weaponOf(own, i);
        if (!one || one->getWeaponType() != 0 || one->getIsThrown() || one->getStrength(0) <= 0 || roundsOf(one) == 0 || !isKey(one->getWeaponActivate())
            || !isKey(one->getWeaponFire()) || !isHisRifle(one->getUse().role == WRSniper, isKey(one->getWeaponZoom()), one->getMaxRange(), one->getMaxAmmoInMag())
            || one->getMaxRange() <= reach)
            continue;
        reach = one->getMaxRange();
        best = i;
    }
    return best;
}

WeaponInfo* rifleInHand(Information* own)
{
    const int rifle = rifleOf(own);
    IPIArmament* const arms = armsOf(own);
    return rifle >= 0 && arms && arms->getActiveWeapon() == rifle ? weaponOf(own, rifle) : 0;
}

const float* cameraOf(Bot* bot) { return static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m; }

// ---- how many of them there are

int menOf(int side)
{
    int count = 0;
    const std::vector<IAIPlayer*>& all = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
        count += all[i] && all[i]->getSide() == side ? 1 : 0;
    return count;
}

// Whether he is one of those his side has for it. One of a squad, and only where enough are left for the ground.
bool hasSlot(BotMain* bot, Mind& mind, double time)
{
    if (time - mind.slot < 1.5)
        return true;
    SquadCoordinator* const squad = squadOf(bot);
    const int side = bot->getSide(), men = menOf(side), wanted = snipersWanted(tuning().Sniper_perSide, men);
    if (!squad || squad->getNumberOfSquadMembers() < kLeastSquad)
        return false;
    int taken = 0;
    const int key = squadKey(bot);
    for (std::map<unsigned int, Mind>::const_iterator it = minds.begin(); it != minds.end(); ++it)
    {
        if (it->first == bot->getBotId() || time - it->second.slot > 1.5)
            continue;
        Bot* const other = IBotManager::instance->getBotFromId(it->first);
        if (!other || other->getSide() != side)
            continue;
        if (squadKey(other) == key)
            return false;
        ++taken;
    }
    return taken < wanted;
}

// ---- his nest

void leave(Bot* bot, Mind& mind, const char* why, double time, double pause)
{
    if (!mind.has)
        return;
    say(LogBot, "bot %u: sniper: leaves his nest at %.0f/%.0f after %.0f s and %d shots: %s", bot->getBotId(), mind.nest.x, mind.nest.z,
        mind.there ? time - mind.thereAt : 0.0, mind.shots, why);
    mind.left = true;
    mind.last = mind.nest;
    mind.has = mind.there = false;
    mind.next = time + pause;
}

void takeNest(BotMain* bot, Mind& mind, const Vec3& at, const Vec3& middle, bool near, double time)
{
    mind.has = true;
    mind.there = mind.trapped = mind.reported = false;
    mind.roped = ropeMisses(bot);
    mind.near = near;
    mind.post = false;
    mind.nest = at;
    mind.middle = middle;
    mind.since = time;
    mind.way = metresTo(standsAt(selfOf(bot)), at);
    mind.shots = 0;
    mind.scan = 0;
    mind.lookSince = -1.0;
    mind.hot = 0.0;
    mind.hotAt = -1000.0;
    mind.task = Task();
    mind.task.id = kNestTask - ++lastTask;
    mind.task.kind = TaskHold;
    mind.task.place = at;
    mind.task.radius = 1.5f;
    mind.task.look = mind.count ? mind.views[0] : middle;
    mind.task.high = mind.task.nest = true;
    mind.task.since = time;
    mind.task.until = time + 1e6;
}

// Metres of this way in sight of one of the four nearest that his side has seen lately.
float openMetres(BotMain* bot, const std::vector<Vec3>& way)
{
    std::vector<Contact> known;
    teamContacts(bot->getSide(), 30.0, known);
    const Vec3 from = way.front();
    std::sort(known.begin(), known.end(), [&from](const Contact& a, const Contact& b) { return flat(a.place, from) < flat(b.place, from); });
    float open = 0.0f, since = 0.0f;
    int asked = 0;
    for (std::size_t i = 1; i < way.size() && asked < 24; ++i)
    {
        since += flat(way[i - 1], way[i]);
        if (since < 5.0f && i + 1 < way.size())
            continue;
        ++asked;
        for (std::size_t k = 0, near = 0; k < known.size() && near < 4; ++k)
        {
            if (known[k].fell || flat(known[k].place, way[i]) > 160.0f)
                continue;
            ++near;
            if (clearLine(eyesOf(known[k]), above(way[i], 1.2f)))
            {
                open += since;
                break;
            }
        }
        since = 0.0f;
    }
    return open;
}

bool choosesPick(BotMain* bot, Information* own, Mind& mind, double time);

// Whether a nest serves what a player has told his squad, or him: he shoots from afar at what they take or hold. For anything else he is with them, and what they
// keep in sight he has in sight from a place like theirs.
bool servesFromNest(MissionKind kind) { return kind == MissionTake || kind == MissionHold; }

// A player leads them and has said what he wants: of him alone, or of all of them.
const Told* wordOfPlayer(Bot* bot)
{
    const Told* const told = toldOf(bot);
    return told && told->rank >= RankLeader ? told : 0;
}

bool findNest(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, const Vec3& asked, bool near, double time)
{
    const Vec3 at = standsAt(own);
    if (near)
    {
        const Vec3& middle = asked;
        float score = 0.0f;
        const Lookout* const post = lookoutFor(bot, own, middle, score);
        if (!post || !keepLookout(bot, post->at, 4.0))
            return false;
        mind.walks = true;
        mind.high = post->facts.high;
        mind.count = 0;
        for (unsigned int turn = 0; turn < 5 && mind.count < kNestViews; ++turn)
            mind.count += lookFrom(post->at, 0.0f, turn, mind.views[mind.count]) ? 1 : 0;
        takeNest(bot, mind, post->at, middle, true, time);
        say(LogBot, "bot %u: sniper: his leader wants him at %.0f/%.0f: a nest at %.0f/%.0f, %.0f m up", bot->getBotId(), middle.x, middle.z, mind.nest.x, mind.nest.z, mind.high);
        return true;
    }
    if (!mind.picks.empty())
        return choosesPick(bot, own, mind, time);
    // Where his squad goes, and every flag within reach that is fought for.
    if (mind.lookSince < 0.0)
        mind.lookSince = time;
    std::vector<Contact> known;
    teamContacts(bot->getSide(), 40.0, known);
    const std::vector<Objective>& all = objectives();
    const int us = bot->getSide() == 2 ? 1 : 0;
    const bool ordered = wordOfPlayer(bot) != 0;
    std::vector<Vec3> grounds;
    std::vector<float> worths;
    const Lookout* tower = 0;
    float towers = 0.0f;
    Vec3 under = asked;
    for (std::size_t i = 0; i <= all.size(); ++i)
    {
        GroundFacts facts;
        facts.order = i == 0;
        if (facts.order ? !plan.hasObjective || plan.swim.longest > tuning().Cross_swims : all[i - 1].state != ObjectiveOpen && all[i - 1].state != ObjectiveArmed)
            continue;
        if (!facts.order && ordered)
            break;                          // there, and at no other flag
        const Vec3 place = facts.order ? plan.objective : all[i - 1].place;
        if (flat(at, place) > tuning().Sniper_furthest + 260.0f || (!facts.order && !grounds.empty() && flat(grounds[0], place) < 35.0f))
            continue;
        facts.ours = !facts.order && all[i - 1].ours[us];
        for (std::size_t k = 0; k < known.size(); ++k)
            facts.enemies += !known[k].fell && flat(known[k].place, place) < 60.0f ? 1 : 0;
        grounds.push_back(place);
        worths.push_back(groundWorth(facts));
        float his = 0.0f;
        const Lookout* const roof = facts.ours && flat(at, place) < 160.0f ? lookoutFor(bot, own, place, his) : 0;
        his *= roof ? towerWorth(roof->facts.high) * worths.back() : 0.0f;
        if (his > towers && FootNavigator(own).reaches(at, roof->at))
        {
            towers = his;
            tower = roof;
            under = place;
        }
    }
    NestWish wish;
    wish.leaves = mind.left;
    wish.not_ = mind.last;
    const int hook = tuning().Sniper_rope > 0.0f && tuning().Rope_throws > 0.0f && tuning().Rope_active > 0.0f ? gearOf(own, WRGrapple) : -1;
    wish.highest = hook >= 0 ? weaponOf(own, hook)->getUse().grapple.highest : 0.0f;
    float score = 0.0f;
    const Nest* nest = 0;
    Vec3 middle = asked;
    bool waits = false;
    FootNavigator feet(own);
    for (std::size_t i = 0; i < grounds.size(); ++i)
    {
        const Vec3& place = grounds[i];
        const bool order = plan.hasObjective && flat(place, plan.objective) < 1.0f;
        wish.middle = place;
        wish.squad = at;                    // he looks for one on the side that he comes from
        if (order)
        {
            wish.squad.x = place.x - plan.forward.x * 120.0f;
            wish.squad.z = place.z - plan.forward.z * 120.0f;
        }
        float his = 0.0f;
        bool searched = false;
        std::vector<std::pair<float, const Nest*> > best;
        const Nest* const one = nestOf(bot, own, wish, his, searched, &best);
        waits = waits || !searched;
        his *= worths[i];
        for (std::size_t k = 0; k < best.size() && k < 6; ++k)
            if (!best[k].second->walks || feet.reaches(at, best[k].second->at))
            {
                Pick pick;
                pick.nest = *best[k].second;
                pick.middle = place;
                pick.his = best[k].first * worths[i];
                mind.picks.push_back(pick);
            }
        if (!one || his <= score || (one->walks && !feet.reaches(at, one->at)))
            continue;
        score = his;
        nest = one;
        middle = place;
    }
    if (tower && towers > score && towers >= 0.09f && keepLookout(bot, tower->at, 4.0))
    {
        const Lookout post = *tower;
        mind.picks.clear();
        mind.walks = true;
        mind.high = post.facts.high;
        mind.count = 0;
        for (unsigned int turn = 0; turn < 5 && mind.count < kNestViews; ++turn)
            mind.count += lookFrom(post.at, 0.0f, turn * 2u, mind.views[mind.count]) ? 1 : 0;
        takeNest(bot, mind, post.at, under, false, time);
        mind.post = true;
        say(LogBot, "bot %u: sniper: takes a roof above a flag of ours at %.0f/%.0f/%.0f, %.0f m up, %.0f m from it, %.0f m to go (worth %.2f, the best nest %.2f)", bot->getBotId(),
            mind.nest.x, mind.nest.y, mind.nest.z, mind.high, flat(mind.nest, under), metresTo(at, mind.nest), towers, score);
        return true;
    }
    // The search takes some seconds for each of them. A good one he takes at once.
    if (waits && score < 0.45f && time - mind.lookSince < 15.0)
    {
        mind.picks.clear();
        mind.next = time + 1.0;
        return false;
    }
    if (!nest || score < 0.09f)
    {
        if (sayDue(0x5A1E0000u | bot->getBotId(), 30.0))
            say(LogBot, "bot %u: sniper: no nest for him at any of %d places (best %.2f)", bot->getBotId(), static_cast<int>(grounds.size()), score);
        mind.picks.clear();
        mind.next = time + (waits ? 1.0 : 6.0);
        return false;
    }
    std::sort(mind.picks.begin(), mind.picks.end(), [](const Pick& a, const Pick& b) { return a.his > b.his; });
    // The four best ones, and of the others the three nearest: he may be better off with one round the corner.
    if (mind.picks.size() > 4)
    {
        std::sort(mind.picks.begin() + 4, mind.picks.end(), [&at](const Pick& a, const Pick& b) { return flat(at, a.nest.at) < flat(at, b.nest.at); });
        mind.picks.resize(std::min<std::size_t>(mind.picks.size(), 7));
    }
    mind.picksAt = time;
    mind.picksFrom = at;
    mind.next = time + 0.1;
    return false;
}

bool choosesPick(BotMain* bot, Information* own, Mind& mind, double time)
{
    const Vec3 at = standsAt(own);
    FootNavigator feet(own);
    // The way to each of them, all asked for at once; who sees him on it, one a time.
    const bool late = time - mind.picksAt > 4.0;
    bool waits = false, counted = false;
    for (std::size_t i = 0; i < mind.picks.size(); ++i)
    {
        Pick& pick = mind.picks[i];
        if (pick.open >= 0.0f)
            continue;
        std::vector<Vec3> way;
        bool failed = false;
        if (counted || (!feet.route(kNestWay + static_cast<int>(bot->getBotId() + 512u * (i + 1)), mind.picksFrom, pick.nest.at, way, failed) && !failed && !late))
        {
            waits = true;
            continue;
        }
        pick.open = failed ? 1000.0f : way.empty() ? 30.0f : openMetres(bot, way);
        counted = !way.empty();
    }
    if (waits)
    {
        mind.next = time + 0.1;
        return false;
    }
    std::size_t best = 0;
    for (std::size_t i = 1; i < mind.picks.size(); ++i)
        if (mind.picks[i].his * routeWorth(mind.picks[i].open) > mind.picks[best].his * routeWorth(mind.picks[best].open))
            best = i;
    const Pick pick = mind.picks[best];
    mind.picks.clear();
    const Nest* const nest = &pick.nest;
    const Vec3 middle = pick.middle;
    const float score = pick.his;
    if (!keepNest(bot, nest->at, 4.0))
        return false;
    mind.walks = nest->walks;
    mind.high = nest->facts.high;
    mind.count = nest->count;
    for (int i = 0; i < nest->count; ++i)
        mind.views[i] = nest->views[i];
    takeNest(bot, mind, nest->at, middle, false, time);
    say(LogBot, "bot %u: sniper: takes a nest at %.0f/%.0f/%.0f, %.0f m up%s, %.0f m from %.0f/%.0f, %.0f%% of it in sight, %.0f m to go%s, %.0f of them in their sight (worth %.2f)", bot->getBotId(),
        mind.nest.x, mind.nest.y, mind.nest.z, mind.high, nest->facts.roof ? ", under a roof" : "", nest->facts.away, middle.x, middle.z, nest->facts.seen * 100.0f,
        metresTo(at, mind.nest), mind.walks ? "" : ", by a rope", pick.open, score);
    return true;
}

// Where one who comes up to him has to pass: at the head of the stairs or of the ladder, a few steps from him.
void setsTrap(BotMain* bot, Information* own, Mind& mind, double time)
{
    if (mind.trapped || !(tuning().Sniper_trap > 0.0f) || mind.near || time - mind.thereAt < 2.0 || pressureOn(bot) > 0.05f || enemyInSight(bot) >= 0.0f
        || hasGearJob(bot) || hasRopeJob(bot))
        return;
    if (gearOf(own, WRMineAP) < 0 || !mind.walks)
    {
        mind.trapped = true;
        return;
    }
    std::vector<Vec3> way;
    bool failed = false;
    FootNavigator feet(own);
    if (!feet.route(kNestWay + static_cast<int>(bot->getBotId()), mind.middle, mind.nest, way, failed))
    {
        mind.trapped = failed || time - mind.thereAt > 12.0;
        return;
    }
    mind.trapped = true;
    float gone = 0.0f;
    for (std::size_t i = way.size(); i-- > 1;)
    {
        const Vec3 &on = way[i], &before = way[i - 1];
        const float metres = flat(on, before);
        const int parts = static_cast<int>(metres / 0.8f) + 1;
        for (int part = 1; part <= parts; ++part)
        {
            const float share = static_cast<float>(part) / parts;
            Vec3 aim = {on.x + (before.x - on.x) * share, on.y + (before.y - on.y) * share, on.z + (before.z - on.z) * share};
            gone += metres / parts;
            const bool drops = std::fabs(before.y - on.y) > 0.6f || std::fabs(aim.y - mind.nest.y) > 0.8f;
            if (gone < 3.0f || !(drops || gone > 6.5f))
                continue;
            if (gone > 14.0f)
                return;                     // a big roof: there is no one place
            const float left = std::max(flat(mind.nest, aim), 0.5f);
            Vec3 stand = {aim.x + (mind.nest.x - aim.x) / left * 1.5f, aim.y, aim.z + (mind.nest.z - aim.z) / left * 1.5f};
            if (!feet.settle(standsAt(own), stand) || std::fabs(stand.y - mind.nest.y) > 1.5f)
                stand = standsAt(own);
            aim.y = feet.ground(aim.x, aim.z, aim.y + 0.3f);
            if (minesTheWayUp(bot, stand, aim))
                say(LogBot, "bot %u: sniper: a claymore where one comes up to him, %.0f/%.0f, %.0f m from his nest", bot->getBotId(), aim.x, aim.z, gone);
            return;
        }
    }
}

bool nestGoesOn(BotMain* bot, Information* own, Mind& mind, const SquadPlan& plan, double time)
{
    const Tuning& t = tuning();
    const Vec3 at = standsAt(own);
    if (!(mind.near || mind.post ? keepLookout(bot, mind.nest, 4.0) : keepNest(bot, mind.nest, 4.0)))
    {
        leave(bot, mind, "another has it", time, 1.0);
        return false;
    }
    const float metres = metresTo(at, mind.nest);
    if (!mind.there)
    {
        if (mind.reported || (flat(at, mind.nest) < 1.3f && std::fabs(at.y - mind.nest.y) < 1.3f))
        {
            mind.there = true;
            mind.thereAt = time;
            mind.shots = 0;                 // those on his way have given away nothing
            mind.hot = 0.0;
            mind.hotAt = -1000.0;
            mind.hotAsked = time;
            mind.sound = own->getPhysical() ? own->getPhysical()->getHealth() : 1.0f;
            mind.seenAt = std::max(mind.seenAt, time);
            say(LogBot, "bot %u: sniper: in his nest at %.0f/%.0f/%.0f after %.0f s, %.0f m up, %d things to watch", bot->getBotId(), at.x, at.y, at.z, time - mind.since,
                mind.high, mind.count);
        }
        else if (!mind.walks && !hasRopeJob(bot) && !FootNavigator(own).reaches(at, mind.nest))
        {
            // Nothing leads up there but his hook. Not while he fights; and what misses from one place he throws from another.
            if (!canThrowNow(bot) && time - mind.since < 60.0)
                return true;
            const bool misses = ropeMisses(bot) - mind.roped > 2;
            if (misses || !ropeUpTo(bot, plan, mind.nest))
            {
                spoils(mind, bot, 180.0);
                leave(bot, mind, misses ? "his hook does not hold" : "no place to throw his hook from", time, 1.0);
                return false;
            }
            mind.since = time;
        }
        else if (time - mind.since > (mind.walks ? 45.0 : 95.0) + mind.way / 1.6f)
        {
            spoils(mind, bot, 120.0);
            leave(bot, mind, "does not get there", time, 2.0);
            return false;
        }
        return true;
    }
    if (metres > 9.0f || std::fabs(at.y - mind.nest.y) > 3.0f)
    {
        mind.there = mind.reported = false; // he has run for cover: back to it, or to another one
        mind.since = time;
        mind.way = metres;
        return true;
    }
    setsTrap(bot, own, mind, time);
    if (mind.near || hasGearJob(bot))
        return true;                        // where his leader wants him
    if (pressureOn(bot) > 0.55f)
    {
        mind.hot += std::min(time - mind.hotAsked, 0.5);
        mind.hotAt = time;
    }
    mind.hotAsked = time;
    NestStay stay;
    stay.shots = mind.shots;
    stay.most = static_cast<int>(t.Sniper_shots);
    stay.hot = mind.hot;
    stay.sinceHot = time - mind.hotAt;
    stay.lost = own->getPhysical() && mind.sound > 0.0f ? 1.0f - own->getPhysical()->getHealth() / mind.sound : 0.0f;
    stay.quiet = time - std::max(mind.thereAt, mind.seenAt);
    stay.patience = t.Sniper_stays;
    stay.elsewhere = mind.elsewhere;
    const NestEnd end = nestEnds(stay);
    if (end == NestEnough && mind.mark == kNobody)
        leave(bot, mind, "enough shots from one place", time, 0.0);
    else if (end == NestFound)
    {
        spoils(mind, bot, 60.0);
        const bool slides = tuning().Sniper_rope > 0.0f && mind.high > 4.0f && leavesByLine(bot, plan.route.empty() ? mind.middle : plan.route.front());
        leave(bot, mind, slides ? "they have found him, off by a line" : "they have found him", time, slides ? 6.0 : 0.0);
    }
    else if (end == NestQuiet)
        leave(bot, mind, "nobody comes", time, 0.0);
    return mind.has;
}

// ---- the man in his scope

void draw(Bot* bot, Mind& mind)
{
    const unsigned int id = bot->getBotId(), n = ++mind.draws;
    mind.wrongX = strays(chance(id, n, 157), chance(id, n, 163));
    mind.wrongY = strays(chance(id, n, 167), chance(id, n, 173));
    mind.wrongLead = strays(chance(id, n, 179), chance(id, n, 181));
}

void forgetMark(Mind& mind)
{
    mind.mark = kNobody;
    mind.shotsAt = mind.vain = 0;
    mind.yaw.has = mind.pitch.has = false;
}

const float kHull = 0.9f;                   // metres above where a light vehicle is said to be: its cabin

// What his rifle does to that: a heavy one stops a car.
bool breaks(WeaponInfo* rifle, Information* info)
{
    IPIPhysical* const body = info->getPhysical();
    IPIUnit* const unit = info->getUnit();
    return body && unit && unit->isOccupied() && body->getStrengthType() == 1 && rifle->getStrength(1) >= 3;
}

// Where a bullet finds his head or his chest. Neither is above his feet: he leans into his gun, and the head is seven centimetres wide.
Vec3 bodyOf(Information* him, bool head)
{
    Vec3 at = above(standsAt(him), head ? kEyes : 1.1f);
    static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->bodyPoint(him->getAIObject(), head, at);
    return at;
}
Vec3 headOf(Information* him) { return bodyOf(him, true); }
Vec3 chestOf(Information* him) { return bodyOf(him, false); }

float acrossOf(const Vec3& from, const Vec3& at, const Vec3& speed)
{
    const float metres = std::max(flat(from, at), 1.0f);
    return std::fabs(speed.x * (at.z - from.z) - speed.z * (at.x - from.x)) / metres;
}

MarkFacts factsOf(BotMain* bot, Information* info, const Vec3& from, const Vec3& at, const Mind& mind, double time)
{
    MarkFacts facts;
    facts.away = flat(from, at);
    facts.speed = info->getMobile() ? acrossOf(from, at, info->getMobile()->getSpeed()) : 0.0f;
    facts.flag = mind.has ? flat(at, mind.middle) : 100.0f;
    facts.same = info->getHandle() == mind.mark && keepsMark(time - mind.clearAt, time - mind.seenAt);
    const int kit = info->getKitType();     // his uniform and what he carries tell
    facts.sniper = kit == 1;
    facts.gunner = kit == 3;
    facts.launcher = kit == 6;
    facts.medic = kit == 5;
    IPIArmament* const arms = armsOf(info);
    WeaponInfo* const gun = arms ? weaponOf(info, arms->getActiveWeapon()) : 0;
    facts.shoots = gun && gun->getWeapon() && time - gun->getWeapon()->getTimeOfFiring() < 2.5;
    (void)bot;
    return facts;
}

// Nothing that stops a bullet: a fence or a railing that a bot sees through does.
bool passes(Information* own, Information* him, const Vec3& from, const Vec3& to)
{
    Vec3 hit = to;
    if (!clearLine(from, to, own->getAIObject(), him->getAIObject()))
        return false;
    return !hitsBefore(from, to, own->getAIObject(), hit) || (flat(hit, to) < 0.9f && std::fabs(hit.y - to.y) < 1.6f);
}

// Whether he has a clear line to the head or the chest from his eyes, or from where they are when he stands up.
bool inLine(Information* own, Information* him, const Vec3& eyes, bool& head)
{
    if (!him->isOfType(ITSoldier))
    {
        head = false;
        Vec3 hit = him->getPosition();
        return clearLine(eyes, above(him->getPosition(), kHull), own->getAIObject(), him->getAIObject())
               && (!hitsBefore(eyes, above(him->getPosition(), kHull), own->getAIObject(), hit) || flat(hit, him->getPosition()) < 4.0f);
    }
    if (passes(own, him, eyes, head ? headOf(him) : chestOf(him)))
        return true;
    if (!passes(own, him, eyes, head ? chestOf(him) : headOf(him)))
        return false;
    head = !head;
    return true;
}

} // namespace

bool isSniper(Bot* bot)
{
    Information* const own = selfOf(bot);
    return own && leads(bot) && isOnFoot(own) && own->getAIObject() && own->getAIObject()->isOfType(ITSniper) && rifleOf(own) >= 0;
}

bool isNested(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind && mind->has && now() - mind->askedAt < 1.5;
}

bool isInNest(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind && mind->has && mind->there && now() - mind->askedAt < 1.5;
}

bool sniperTask(BotMain* bot, const SquadPlan& plan, const Task& given, Task& task)
{
    if (!(tuning().Sniper_perSide > 0.0f) || !MeshNavigator::serves() || !isSniper(bot))
        return false;
    Information* const own = selfOf(bot);
    const double time = now();
    Mind& mind = freshMind(bot);
    if (mind.askedAt >= 0.0 && time >= mind.askedAt && time - mind.askedAt < 0.09)
    {
        if (mind.answer)
            task = mind.task;
        return mind.answer;                 // asked by everybody, several times a frame
    }
    mind.askedAt = time;
    mind.answer = false;
    if (mind.mark != kNobody && time - std::max(mind.seenAt, mind.chosenAt) > 4.0)
        forgetMark(mind);                   // he has gone on to something else, nobody has asked since
    const Told* const told = toldOf(bot);
    const bool byLeader = told && told->rank == RankStance, byPlayer = wordOfPlayer(bot) != 0;
    const bool led = ledByPlayer(bot);
    const char* no = 0;
    Vec3 middle = plan.objective;
    bool near = false;
    if (given.kind == TaskBoard || given.kind == TaskRide || given.kind == TaskDismount)
        no = "a vehicle";
    else if (byPlayer && !servesFromNest(told->mission.kind))
        no = "his leader wants him for something else";
    else if (byLeader)
    {
        middle = told->mission.place;
        near = true;
    }
    else if (led && !told)
        no = "with his leader";
    else if (!plan.hasObjective && objectives().empty())
        no = "nothing to watch";
    else if (!led && bot->getSquadMember() && bot->getSquadMember()->isSquadLeader())
        no = "he leads";
    else if (!hasSlot(bot, mind, time))
        no = "enough of them";
    if (plan.hasObjective && !near && !mind.has)
        lookForNests(own, plan.objective);  // it takes some seconds: known before he is there
    if (no)
    {
        if (no != mind.no)
            say(LogBot, "bot %u: sniper: no nest: %s", bot->getBotId(), no);
        mind.no = no;
        leave(bot, mind, no, time, 3.0);
        return false;
    }
    mind.no = 0;
    if (!byLeader)
        mind.slot = time;
    // Orders come and go, twice a minute in a fight, and he takes as long to be of use: he keeps the ground that he has chosen.
    mind.elsewhere = mind.has && !mind.near && plan.hasObjective && flat(mind.middle, plan.objective) > 35.0f;
    if (mind.has && !near && !mind.near && !byPlayer)      // but the word of a player counts at once
        middle = mind.middle;
    if (mind.has && (near != mind.near || flat(mind.middle, middle) > (near ? 6.0f : 35.0f)))
        leave(bot, mind, near ? "his leader sends him elsewhere" : "his leader does not need him there any more", time, 0.0);
    if (mind.has && !nestGoesOn(bot, own, mind, plan, time) && time < mind.next)
        return false;
    if (!mind.has && (time < mind.next || !findNest(bot, own, mind, plan, middle, near, time)))
        return false;
    mind.answer = true;
    task = mind.task;
    return true;
}

bool nestReport(BotMain* bot, int task, ReportState state, const char* why)
{
    if (task > kNestTask)
        return false;
    Mind* const mind = mindOf(bot);
    if (mind && mind->has && mind->task.id == task && (state == ReportFailed || state == ReportRefused) && !mind->there)
    {
        if (mind->near || mind->post)
            spoilLookout(mind->nest, 120.0);
        else
            spoilNest(mind->nest, bot->getSide(), 120.0);
        leave(bot, *mind, why, now(), 2.0);
    }
    else if (mind && mind->has && mind->task.id == task && state == ReportDone && metresTo(standsAt(selfOf(bot)), mind->nest) < 3.0f)
        mind->reported = true;
    return true;
}

static int sniperKitFor(Bot* bot, int kit)
{
    const int kSniper = 1, kMedic = 5;
    if (!advanced(LayerBot) || (kit != kSniper && !(tuning().Sniper_perSide > 0.0f))
        || !static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->hasRole(ITSniper))
        return kit;
    const int side = bot->getSide(), wanted = snipersWanted(tuning().Sniper_perSide, menOf(side)), key = squadKey(bot);
    int have = 0;
    bool ofSquad = false;
    const std::vector<IAIPlayer*>& all = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        IAIPlayer* const one = all[i];
        Bot* const other = one && one != bot->getPlayer() && one->getSide() == side ? IBotManager::instance->getBotFromPlayerId(one->getId()) : 0;
        if (!other || one->getSpawnKit() != kSniper)
            continue;
        ++have;
        ofSquad = ofSquad || squadKey(other) == key;
    }
    SquadCoordinator* const squad = squadOf(bot);
    const int men = squad ? squad->getNumberOfSquadMembers() : 0;
    SquadMember* const member = bot->getSquadMember();
    const bool may = men >= kLeastSquad && !ofSquad && member && (!member->isSquadLeader() || ledByPlayer(bot));
    int chosen = kit;
    if (kit == kSniper && (have >= wanted || !may))
    {
        static const int others[] = {2, 3, 6, 0};
        chosen = others[static_cast<int>(chance(bot->getBotId(), static_cast<unsigned int>(now() * 10.0), 191) * 3.999f)];
    }
    else if (kit != kSniper && kit != kMedic && may && have < wanted)
        chosen = kSniper;
    if (chosen != kit && chosen == kSniper && sayDue(0x5A200000u | bot->getBotId(), 30.0))
        say(LogBot, "bot %u: sniper: comes back with the kit of one: %d of %d on side %d", bot->getBotId(), have, wanted, side);
    return chosen;
}

int kitFor(Bot* bot, int kit)
{
    const int chosen = sniperKitFor(bot, kit), kAssault = 2, kSupport = 3, kLauncher = 6;
    if (!advanced(LayerBot) || (chosen != kAssault && chosen != kSupport) || !(tuning().Armour_perTank > 0.0f) || !(tuning().Armour_hunts > 0.0f))
        return chosen;                      // a medic, an engineer or a sniper is worth as much
    const int side = bot->getSide();
    std::vector<Contact> known;
    teamContacts(side, 90.0, known);
    std::vector<unsigned int> tanks;
    for (std::size_t i = 0; i < known.size(); ++i)
        if (known[i].armoured && !known[i].fell && known[i].handle != kNobody && !isGone(informationManager->getInformation(known[i].handle))
            && std::find(tanks.begin(), tanks.end(), known[i].handle) == tanks.end())
            tanks.push_back(known[i].handle);
    const int wanted = huntersWanted(static_cast<int>(tanks.size()), menOf(side), tuning().Armour_perTank);
    int have = 0;
    const std::vector<IAIPlayer*>& all = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
        have += all[i] && all[i] != bot->getPlayer() && all[i]->getSide() == side && all[i]->getSpawnKit() == kLauncher ? 1 : 0;
    if (have >= wanted)
        return chosen;
    if (sayDue(0x5A300000u | bot->getBotId(), 20.0))
        say(LogBot, "bot %u: comes back with a launcher: %d of %d on side %d, which knows of %d tanks", bot->getBotId(), have, wanted, side, static_cast<int>(tanks.size()));
    return kLauncher;
}

// ---- his rifle

int snipersRifle(Bot* bot) { return isSniper(bot) ? rifleOf(selfOf(bot)) : -1; }

float metresToMark(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    return mind && mind->mark != kNobody ? mind->away : -1.0f;
}

bool marksOne(BotMain* bot, Information* own, float pressure, bool rests, bool threatened)
{
    if (!isSniper(bot))
        return false;
    Mind& mind = freshMind(bot);
    if (isAtRope(bot))
    {
        forgetMark(mind);                   // his hands are for the hook, or the crossbow
        return false;
    }
    const double time = now();
    const Vec3 at = standsAt(own), eyes = above(at, kEyes);
    WeaponInfo* const rifle = weaponOf(own, rifleOf(own));
    const float sight = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->furthestSight(), close = tuning().Sniper_close;
    const float reach = std::min(sight, rests ? rifle->getMaxRange() * 1.6f : threatened ? (mind.has ? 70.0f : rifle->getMaxRange()) : mind.has ? 45.0f : 85.0f);
    const SniperHand hand = handAt(difficultyOf(bot->getSide()).accuracy);
    if (mind.mark != kNobody)
    {
        Information* const him = informationManager->getInformation(mind.mark);
        if (him && !isGone(him) && seesNow(bot, mind.mark, 1.0))
        {
            bool head = mind.head;
            mind.seenAt = time;
            mind.away = flat(him->getPosition(), at);
            if (inLine(own, him, eyes, head))
                mind.clearAt = time;        // when he gets up, at the latest
        }
        const char* const over = !him || isGone(him) ? "he is down" : time - mind.seenAt > 2.5 ? "out of sight" : mind.away < close ? "too close"
                                 : time - mind.clearAt > 2.2 ? "no clear line"
                                 : him->getMobile() && !canFollow(him->isOfType(ITSoldier), 0.8f * acrossOf(eyes, him->getPosition(), him->getMobile()->getSpeed())) ? "too fast for him"
                                 : time - std::max(mind.aimsAt, mind.markAt) > 6.0 + aimsFor(hand, mind.away, mind.shotsAt) ? "does not get his sights on him" : 0;
        if (over)
        {
            if (him && !isGone(him) && time - mind.seenAt < 2.5 && mind.away >= close)
            {
                mind.shun = mind.mark;
                mind.shunUntil = time + 4.0;
            }
            if (tuning().Log_every > 0.0f)
                say(LogBot, "bot %u: sniper: lets him go, %.0f m away, %.1f s and %d shots: %s", bot->getBotId(), mind.away, time - mind.markAt, mind.shotsAt, over);
            forgetMark(mind);
        }
    }
    if (!mind.there && pressure > (mind.has ? 0.35f : 0.6f))
        forgetMark(mind);                   // on his way he does not stand there and shoot it out
    else if (time - mind.chosenAt > 0.35 && (mind.mark == kNobody || !keepsMark(time - mind.clearAt, time - mind.seenAt)))
    {
        mind.chosenAt = time;
        float best = 0.0f;
        Information* chosen = 0;
        bool chest = false;
        const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
        for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
        {
            if (!seesNow(bot, it->first, 0.8) || (it->first == mind.shun && time < mind.shunUntil))
                continue;
            Information* const info = informationManager->getInformation(it->first);
            if (!info || info->getSide() != 3 - bot->getSide() || isGone(info) || !info->getAIObject() || (!info->isOfType(ITSoldier) && !breaks(rifle, info)))
                continue;
            const Vec3 his = info->isOfType(ITSoldier) ? standsAt(info) : info->getPosition();
            const float away = flat(his, at);
            if (away < close || away > reach)
                continue;
            if (!canFollow(info->isOfType(ITSoldier), info->getMobile() ? acrossOf(eyes, his, info->getMobile()->getSpeed()) : 0.0f))
                continue;
            const float worth = markWorth(factsOf(bot, info, eyes, his, mind, time)) * (info->isOfType(ITSoldier) ? 1.0f : 0.6f);
            bool head = goesForHead(hand, away, 0.0f);
            if (worth <= best || !inLine(own, info, eyes, head))
                continue;
            best = worth;
            chosen = info;
            chest = !head;
        }
        if (chosen && chosen->getHandle() != mind.mark)
        {
            forgetMark(mind);
            mind.mark = chosen->getHandle();
            mind.markAt = mind.aimsAt = mind.seenAt = mind.clearAt = time;
            mind.place = standsAt(chosen);
            mind.point = above(mind.place, 1.1f);
            mind.away = flat(chosen->getPosition(), at);
            mind.head = !chest;
            mind.narrowest = 1000.0f;
            draw(bot, mind);
            say(LogBot, "bot %u: sniper: has one in his scope, %.0f m away%s, kit %d", bot->getBotId(), mind.away, mind.there ? "" : ", from where he stands", chosen->getKitType());
            // As a player does: the others get him on their map.
            if (mind.away > 45.0f && time - mind.spotted > 8.0 && bot->getPlayer()->getPlayer())
            {
                mind.spotted = time;
                static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->enemySpottedByAI(bot->getPlayer()->getPlayer(), chosen->getAIObject()->getObject());
            }
        }
    }
    return mind.mark != kNobody;
}

int aimPosture(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    Information* const him = mind && own ? informationManager->getInformation(mind->mark) : 0;
    if (!him || isGone(him))
        return -1;
    const Vec3 at = standsAt(own);
    static const struct { int pose; float eyes; } kPoses[] = {{Prone, kFlatEyes}, {Crouching, kKneeEyes}, {Standing, kEyes}};
    for (int i = mind->has && mind->there ? 1 : 0; i < 3; ++i)
    {
        bool head = mind->head;
        if (inLine(own, him, above(at, kPoses[i].eyes), head))
            return kPoses[i].pose;
    }
    return Standing;
}

int rifleToHold(Bot* bot)
{
    Information* const own = selfOf(bot);
    const int rifle = rifleOf(own);
    return rifle >= 0 && armsOf(own)->getActiveWeapon() != rifle ? rifle : -1;
}

int sidearmOf(Bot* bot)
{
    Information* const own = selfOf(bot);
    const int rifle = rifleOf(own);
    int best = -1;
    float most = 0.0f;
    for (int i = 0; i < countOfWeapons(own); ++i)
    {
        WeaponInfo* const one = i == rifle ? 0 : weaponOf(own, i);
        if (one && one->getWeaponType() == 0 && !one->getIsThrown() && isKey(one->getWeaponActivate()) && one->getMaxRange() > 12.0f && roundsOf(one) > 0
            && static_cast<float>(one->getStrength(0)) > most)
        {
            most = static_cast<float>(one->getStrength(0));
            best = i;
        }
    }
    return best;
}

namespace {

// Where he has to point now. False: he is not to be seen, and that is where he was.
bool aimsNow(Bot* bot, Information* own, Mind& mind, Vec3& aim, float& flies)
{
    Information* const him = informationManager->getInformation(mind.mark);
    const double time = now();
    WeaponInfo* const rifle = weaponOf(own, rifleOf(own));
    if (!rifle)
        return false;
    const float* const m = cameraOf(bot);
    const Vec3 eyes = {m[12], m[13], m[14]};
    const SniperHand hand = handAt(difficultyOf(bot->getSide()).accuracy);
    const bool sees = him && !isGone(him) && seesNow(bot, mind.mark, 1.0);
    if (sees)
    {
        mind.seenAt = time;
        if (bot->getPlayer())
            static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->setBotFireTarget(bot->getPlayer(), him->getAIObject() ? him->getAIObject()->getObject() : 0);
        mind.soldierly = him->isOfType(ITSoldier);
        mind.place = mind.soldierly ? standsAt(him) : him->getPosition();
        mind.speed = him->getMobile() ? him->getMobile()->getSpeed() : Vec3();
        mind.away = flat(mind.place, eyes);
        bool head = mind.soldierly && goesForHead(hand, mind.away, acrossOf(eyes, mind.place, mind.speed));
        mind.clear = inLine(own, him, eyes, head);
        mind.head = head;
        mind.point = !mind.soldierly ? above(mind.place, kHull) : head ? headOf(him) : chestOf(him);
        if (mind.clear)
            mind.clearAt = time;
    }
    else
        mind.clear = false;
    const float left = corrects(mind.shotsAt), wide = hand.still * 0.001f * std::max(mind.away, 5.0f) * left;
    const Vec3 to = mind.point;
    const Vec3 rests = {0.0f, 0.0f, 0.0f};
    const float gravity = std::fabs(static_cast<IAIPhysics*>(CommonSingletonServer::m_iaiPhysics)->getGravity() * rifle->getGravityModifier());
    // The key goes down now, the round leaves with the next step of the game.
    const Aimed aimed = aimsAhead(eyes, to, sees ? mind.speed : rests, rifle->getExitVelocity(), gravity, 0.05f, mind.wrongLead * hand.lead * left);
    const float metres = std::max(mind.away, 1.0f), x = (mind.place.x - eyes.x) / metres, z = (mind.place.z - eyes.z) / metres;
    aim = aimed.at;
    aim.x += -z * mind.wrongX * wide;
    aim.y += mind.wrongY * wide;
    aim.z += x * mind.wrongX * wide;
    flies = aimed.seconds;
    return sees;
}

struct Off { float yaw, pitch; };
Off offOf(const float* m, const Vec3& aim)
{
    const float x = aim.x - m[12], y = aim.y - m[13], z = aim.z - m[14], level = std::sqrt(x * x + z * z);
    const Off off = {std::remainder(std::atan2(z, x) - std::atan2(m[10], m[8]), 2.0f * kPi),
                     std::atan2(y, level) - std::asin(std::max(-1.0f, std::min(1.0f, m[9])))};
    return off;
}

} // namespace

std::string aimSays(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    if (!mind || !own || mind->mark == kNobody)
        return std::string();
    const Off off = offOf(cameraOf(bot), mind->point);
    char text[160];
    std::snprintf(text, sizeof(text), ", %.0f m away, %.2f/%.2f degrees off him, turns %.3f/%.3f of what he asks%s%s", mind->away, off.yaw * 180.0f / kPi, off.pitch * 180.0f / kPi,
                  mind->yaw.rate, mind->pitch.rate, mind->turnedUp ? ", scope up" : "", mind->clear ? "" : ", not clear");
    return text;
}

bool aimLook(Bot* bot, Vec3& direction)
{
    Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    if (!mind || !own || mind->mark == kNobody)
        return false;
    const double time = now();
    const float step = mind->turnedAt < 0.0 || time - mind->turnedAt > 0.3 ? 0.0f : static_cast<float>(time - mind->turnedAt);
    if (time == mind->turnedAt)
    {
        direction = mind->looks;            // asked twice a frame
        return true;
    }
    Vec3 aim = mind->place;
    float flies = 0.0f;
    const bool sees = aimsNow(bot, own, *mind, aim, flies);
    const float* const m = cameraOf(bot);
    const Off off = offOf(m, aim);
    WeaponInfo* const rifle = rifleInHand(own);
    const bool up = rifle && rifle->isZoomed();
    if (mind->turnedAt < 0.0 || up != mind->turnedUp)
    {
        mind->yaw.begin(up ? 0.10f : 0.20f);                // measured with the rifles of the original game
        mind->pitch.begin(up ? 0.08f : 0.15f);              // too much rather than too little: he comes to it slowly, and not past it
    }
    if (step == 0.0f)
        mind->yaw.has = mind->pitch.has = false;
    mind->turnedAt = time;
    mind->turnedUp = up;
    const Vec3 next = {aim.x + mind->speed.x * step, aim.y + mind->speed.y * step, aim.z + mind->speed.z * step};
    const Off then = sees ? offOf(m, next) : off;
    const float quick = clamp01(difficultyOf(bot->getSide()).accuracy);
    const float yaw = std::atan2(m[10], m[8]) + mind->yaw.asks(off.yaw, std::remainder(then.yaw - off.yaw, 2.0f * kPi), quick);
    const float pitch = std::max(-1.4f, std::min(std::asin(std::max(-1.0f, std::min(1.0f, m[9]))) + mind->pitch.asks(off.pitch, then.pitch - off.pitch, quick), 1.4f));
    direction.x = std::cos(yaw) * std::cos(pitch);
    direction.y = std::sin(pitch);
    direction.z = std::sin(yaw) * std::cos(pitch);
    mind->looks = direction;
    return true;
}

bool scanLook(Bot* bot, Vec3& direction)
{
    Mind* const mind = mindOf(bot);
    if (!mind || !mind->has || !mind->there || mind->count == 0)
        return false;
    const double time = now();
    const unsigned int id = bot->getBotId();
    if (time > mind->scanAt)
    {
        // Every other look with his own eyes: they see the whole street, the scope one door of it.
        mind->eyes = !mind->eyes;
        std::vector<Contact> all;
        teamContacts(bot->getSide(), 12.0, all);
        const float* const c = cameraOf(bot);
        const Vec3 from = {c[12], c[13], c[14]};
        mind->known = false;
        for (std::size_t i = 0, first = ++mind->draws % std::max(static_cast<int>(all.size()), 1); i < all.size() && !mind->known; ++i)
        {
            const Contact& one = all[(first + i) % all.size()];
            const float away = flat(one.place, from);
            if (one.fell || away < tuning().Sniper_close || away > 260.0f || !clearLine(from, above(one.place, 1.2f)))
                continue;
            mind->known = true;
            mind->knownAt = one.place;
        }
        mind->scanAt = time + 2.4 + 2.2 * chance(id, static_cast<unsigned int>(time * 3.0), 193);
        mind->scan = static_cast<int>(chance(id, static_cast<unsigned int>(time * 3.0), 197) * mind->count) % mind->count;
    }
    Vec3 to = above(mind->views[mind->scan], 1.0f);
    // Where one of theirs was a moment ago, as his side knows: there first, one after the other.
    const float* const m = cameraOf(bot);
    const Vec3 eyes = {m[12], m[13], m[14]};
    if (mind->known)
        to = above(mind->knownAt, 1.0f);
    const float x = to.x - eyes.x, y = to.y - eyes.y, z = to.z - eyes.z, level = std::max(std::sqrt(x * x + z * z), 1.0f);
    const float yaw = std::atan2(z, x) + 0.045f * static_cast<float>(std::sin(time * 1.3 + id)), size = std::sqrt(level * level + y * y);
    direction.x = std::cos(yaw) * level / size;
    direction.y = y / size;
    direction.z = std::sin(yaw) * level / size;
    return true;
}

void worksScope(Bot* bot, bool snipes, bool watches)
{
    Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    io::PlayerInput* const input = bot->getInput();
    if (!mind || !own || !input || (!snipes && !watches && !mind->scoped))
        return;
    WeaponInfo* const rifle = rifleInHand(own);
    if (!rifle || !rifle->getWeapon())
    {
        mind->scoped = false;
        return;
    }
    const double time = now();
    const int zoom = rifle->getWeaponZoom();
    const io::PlayerInputMap fire = static_cast<io::PlayerInputMap>(rifle->getWeaponFire());
    const bool up = rifle->isZoomed(), wanted = snipes || (watches && !mind->eyes);
    if (isKey(zoom))
        input->setInput(static_cast<io::PlayerInputMap>(zoom), mind->zoom.at(time, up != wanted, 0.12, 0.45) ? 1.0f : 0.0f);
    mind->scoped = up || wanted;
    if (!snipes || mind->mark == kNobody)
    {
        if (mind->fire.down)
            input->setInput(fire, 0.0f);
        mind->fire.at(time, false, 0.1, 0.0);
        mind->rounds = -1;
        return;
    }
    const unsigned int id = bot->getBotId();
    IWeapon* const gun = rifle->getWeapon();
    gun->setBotSkill(1.0f, time - 100.0, 0.0f);             // the rifle shoots as it does for a player
    const float* const m = cameraOf(bot);
    Vec3 aim = mind->place;
    float flies = 0.0f;
    const bool sees = aimsNow(bot, own, *mind, aim, flies);
    const Off off = offOf(m, aim);
    const float miss = std::sqrt(off.yaw * off.yaw + off.pitch * off.pitch) * mind->away;
    const float spread = gun->getSpreadNow() * 0.01f * mind->away;
    const int loaded = loadedOf(rifle);
    if (mind->rounds >= 0 && loaded < mind->rounds)
    {
        ++mind->shots;
        ++mind->shotsAt;
        say(LogBot, "bot %u: sniper: shot %d at him, %.0f m away, aimed %.1f s at the %s, %.0f cm beside where he meant, the rifle strays %.0f cm%s", id, mind->shotsAt, mind->away,
            mind->pressedAt - mind->aimsAt, mind->head ? "head" : "chest", mind->missed * 100.0f, spread * 100.0f, up ? "" : ", NOT through the scope");
        mind->aimsAt = time;
        mind->narrowest = 1000.0f;
        draw(bot, *mind);
        Information* const him = informationManager->getInformation(mind->mark);
        const float health = him && him->getPhysical() ? him->getPhysical()->getHealth() : 0.0f;
        mind->vain = mind->shotsAt > 1 && health >= mind->health - 0.01f ? mind->vain + 1 : 0;
        mind->health = health;
        if (mind->vain >= 3)
        {
            say(LogBot, "bot %u: sniper: %d rounds for nothing, something stops them", id, mind->vain + 1);
            mind->shun = mind->mark;
            mind->shunUntil = time + 10.0;
            forgetMark(*mind);
            return;
        }
    }
    mind->rounds = loaded;
    if (!up && isKey(zoom))
        mind->aimsAt = std::max(mind->aimsAt, time - 0.1);
    else
        mind->narrowest = std::min(mind->narrowest, spread);
    const SniperHand hand = handAt(difficultyOf(bot->getSide()).accuracy);
    const bool took = time - mind->aimsAt > aimsFor(hand, mind->away, mind->shotsAt);
    const bool steady = spread < std::max(mind->head ? 0.10f : 0.2f, mind->narrowest * 1.15f);
    const bool ready = sees && mind->clear && took && steady && miss < pressesWithin(mind->head, mind->away) && (up || !isKey(zoom)) && rifle->isReadyToFire() && loaded > 0;
    if (ready && !mind->fire.down)
    {
        mind->missed = miss;
        mind->pressedAt = time;
    }
    input->setInput(fire, mind->fire.at(time, ready || mind->fire.down, 0.1, 0.0) && loaded > 0 ? 1.0f : 0.0f);
    input->setInput(io::PIReload, loaded == 0 && roundsOf(rifle) > 0 && std::fmod(time, 1.0) < 0.3 ? 1.0f : 0.0f);
    if (tuning().Log_follow == static_cast<float>(id) || tuning().Log_follow >= 1000.0f)
        say(LogBot, "follow %u: aims at %.0f m: off %.2f/%.2f thousandths, %.0f cm, turns %.3f/%.3f, strays %.0f cm, %s%s%s%s%s", id, mind->away, off.yaw * 1000.0f, off.pitch * 1000.0f, miss * 100.0f,
            mind->yaw.rate, mind->pitch.rate, spread * 100.0f, sees ? "sees, " : "", mind->clear ? "clear, " : "", took ? "took his time, " : "",
            steady ? "steady, " : "", up ? "scope up" : "scope down");
    else if (!ready && time - mind->aimsAt > aimsFor(hand, mind->away, mind->shotsAt) + 2.0 && sayDue(0x5A1F0000u | id, 3.0))
        say(LogBot, "bot %u: sniper: does not press: %s%s%s%s%s%s, %.0f cm off, strays %.0f cm", id, sees ? "" : "does not see him, ", mind->clear ? "" : "no clear line, ",
            steady ? "" : "not steady, ", up ? "" : "scope down, ", rifle->isReadyToFire() ? "" : "not ready, ", loaded > 0 ? "" : "empty, ", miss * 100.0f, spread * 100.0f);
}

float scopeSees(Bot* bot, const Vec3& at)
{
    const Mind* const mind = mindOf(bot);
    Information* const own = mind && mind->scoped ? selfOf(bot) : 0;
    WeaponInfo* const rifle = own ? rifleInHand(own) : 0;
    if (!rifle || !rifle->isZoomed())
        return 1.0f;
    const float* const m = cameraOf(bot);
    const float x = at.x - m[12], z = at.z - m[14], metres = std::sqrt(x * x + z * z);
    // Seven degrees to each side; beside that he has only the other eye.
    return metres > 1.0f && (x * m[8] + z * m[10]) / metres > 0.9925f ? tuning().Sniper_scopeSees : 0.55f;
}

float scopeReach(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    Information* const own = mind && mind->scoped ? selfOf(bot) : 0;
    WeaponInfo* const rifle = own ? rifleInHand(own) : 0;
    return rifle && rifle->isZoomed() ? reachThrough(bot, 1.6f) : 1.0f;
}

void forgetSnipers() { minds.clear(); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
