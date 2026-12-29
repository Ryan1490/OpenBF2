// [CHOSEN, not recovered] docs/bot-brain.md, "Who keeps the lookout".

#include "Lookouts.h"

#include <algorithm>
#include <vector>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kStep = 5.0f;
const int kSide = 19;                       // places a row: 45 m to every side
const float kRises[] = {3.5f, 6.5f, 10.0f, 14.0f, 19.0f};
const int kLevelCount = sizeof(kRises) / sizeof(kRises[0]);
const std::size_t kKept = 10;

struct Around
{
    Vec3 middle, ground;                    // what they hold, and where one stands there
    int step = 0;                           // of all the places to ask the mesh about
    std::vector<Vec3> up;                   // those where one can stand up there
    std::size_t looked = 0;                 // so many of them have been looked at
    std::vector<Lookout> best;
    bool done = false;
};
std::vector<Around> places;
double frame = -1.0;

struct Better { bool operator()(const Lookout& a, const Lookout& b) const { return a.worth > b.worth; } };

Around* aroundOf(const Vec3& middle)
{
    for (std::size_t i = 0; i < places.size(); ++i)
        if (flat(places[i].middle, middle) < 10.0f && std::fabs(places[i].middle.y - middle.y) < 4.0f)
            return &places[i];
    return 0;
}

Vec3 seenFrom(const Vec3& at, int way)
{
    const float angle = way * 2.0f * kPi / kWaysRound;
    Vec3 there = {at.x + std::cos(angle) * 32.0f, 0.0f, at.z + std::sin(angle) * 32.0f};
    there.y = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(there.x, there.z) + 1.0f;
    return there;
}

LookoutFacts factsOf(const Vec3& at, const Vec3& ground, unsigned int& ways)
{
    LookoutFacts facts;
    ways = 0;
    facts.high = at.y - ground.y;
    facts.away = flat(at, ground);
    int open = 0, low = 0;
    for (int i = 0; i < kWaysRound; ++i)
    {
        const float angle = i * 2.0f * kPi / kWaysRound, x = std::cos(angle), z = std::sin(angle);
        const Vec3 there = seenFrom(at, i);
        if (there.y > at.y + kEyes || !clearLine(above(at, kEyes), there))
            continue;
        ++open;
        ways |= 1u << i;
        const Vec3 edge = {at.x + x * 6.0f, at.y + 0.55f, at.z + z * 6.0f};
        low += clearLine(above(at, 0.55f), edge) ? 0 : 1;
    }
    facts.open = open / static_cast<float>(kWaysRound);
    facts.low = low * 3 >= open && low > 0;
    return facts;
}

// Whether what he fights with is for that: a scope, or a belt.
void gunOf(Information* own, bool& precise, bool& belt)
{
    precise = belt = false;
    IPIArmament* const arms = own->getArmament();
    for (std::size_t i = 0; arms && i < arms->getWeapons().size(); ++i)
    {
        WeaponInfo* const gun = WeaponInfoManager::m_instance->getInformation(arms->getWeapon(static_cast<int>(i)));
        if (!gun || gun->getWeaponType() != 0 || gun->getIsThrown() || gun->getStrength(0) <= 0 || gun->getAmmo() == 0)
            continue;
        precise = precise || isPrecise(gun->getUse().role == WRSniper, gun->getMaxRange(), gun->getMaxAmmoInMag());
        belt = belt || gun->getUse().role == WRSupport || gun->getMaxAmmoInMag() >= 60;
    }
}

} // namespace

const Lookout* lookoutFor(BotMain* bot, Information* own, const Vec3& middle, float& score)
{
    score = 0.0f;
    if (!MeshNavigator::serves() || !(tuning().Squad_lookouts > 0.0f))
        return 0;
    Around* const around = aroundOf(middle);
    if (!around)
    {
        if (places.size() >= 48)
            places.erase(places.begin());
        Around one;
        one.middle = one.ground = middle;
        one.done = !MeshNavigator().settle(standsAt(own), one.ground);
        places.push_back(one);
        return 0;
    }
    if (!around->done)
        return 0;
    bool precise = false, belt = false;
    gunOf(own, precise, belt);
    const Vec3 at = standsAt(own);
    const Lookout* found = 0;
    for (std::size_t i = 0; i < around->best.size(); ++i)
    {
        const Lookout& one = around->best[i];
        bool free = now() > one.until || one.by == bot->getBotId();
        for (std::size_t k = 0; k < around->best.size() && free; ++k)       // two of them do not lie side by side
            free = k == i || around->best[k].by == bot->getBotId() || around->best[k].side != bot->getSide() || now() > around->best[k].until
                   || flat(around->best[k].at, one.at) > 9.0f;
        const float his = free ? one.worth * climbsWorth(precise, belt, metresTo(at, one.at), personalityOf(bot->getBotId()).patience) : 0.0f;
        if (his > score)
        {
            score = his;
            found = &one;
        }
    }
    return found;
}

bool lookFrom(const Vec3& at, float towards, unsigned int turn, Vec3& look)
{
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t k = 0; k < places[i].best.size(); ++k)
            if (flat(places[i].best[k].at, at) < 0.5f && std::fabs(places[i].best[k].at.y - at.y) < 1.0f)
            {
                const int way = viewOf(places[i].best[k].open, towards, turn);
                if (way >= 0)
                    look = seenFrom(at, way);
                return way >= 0;
            }
    return false;
}

bool keepLookout(BotMain* bot, const Vec3& at, double seconds)
{
    const double time = now();
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t k = 0; k < places[i].best.size(); ++k)
        {
            Lookout& one = places[i].best[k];
            if (flat(one.at, at) > 0.5f || std::fabs(one.at.y - at.y) > 1.0f)
                continue;
            if (time < one.until && one.by != bot->getBotId())
                return false;
            one.by = bot->getBotId();
            one.side = bot->getSide();
            one.until = time + seconds;
            return true;
        }
    return false;
}

void spoilLookout(const Vec3& at, double seconds)
{
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t k = 0; k < places[i].best.size(); ++k)
            if (flat(places[i].best[k].at, at) < 0.5f && std::fabs(places[i].best[k].at.y - at.y) < 1.0f)
            {
                places[i].best[k].by = 0xFFFFFFFEu;     // no bot
                places[i].best[k].until = now() + seconds;
            }
}

void searchLookouts(Information* own)
{
    const double time = now();
    if (time == frame || !own || !MeshNavigator::serves())
        return;
    frame = time;
    std::size_t which = 0;
    while (which < places.size() && places[which].done)
        ++which;
    if (which == places.size())
        return;
    Around& one = places[which];
    const int all = kSide * kSide * kLevelCount;
    for (int asked = 0; asked < 30 && one.step < all; ++one.step)
    {
        const int cell = one.step / kLevelCount;
        const float x = (cell % kSide - kSide / 2) * kStep, z = (cell / kSide - kSide / 2) * kStep;
        if (x * x + z * z > 48.0f * 48.0f)
            continue;
        ++asked;
        Vec3 on = {one.ground.x + x, one.ground.y + kRises[one.step % kLevelCount], one.ground.z + z};
        if (!MeshNavigator::onLevel(one.ground, on, 2.4f, 1.6f, 2.0f) || on.y - one.ground.y < kLookoutFrom || isWet(on, 0.2f))
            continue;
        bool twice = false;
        for (std::size_t i = 0; i < one.up.size() && !twice; ++i)
            twice = flat(one.up[i], on) < 4.0f && std::fabs(one.up[i].y - on.y) < 1.5f;
        if (!twice && one.up.size() < 160)
            one.up.push_back(on);
    }
    if (one.step < all)
        return;
    if (one.looked < one.up.size())
    {
        Lookout post;
        post.at = one.up[one.looked++];
        post.facts = factsOf(post.at, one.ground, post.open);
        post.worth = lookoutWorth(post.facts);
        if (post.worth < 0.35f)
            return;
        // One place of each roof, and the best of them.
        for (std::size_t i = 0; i < one.best.size(); ++i)
            if (flat(one.best[i].at, post.at) < 7.0f && std::fabs(one.best[i].at.y - post.at.y) < 2.0f)
            {
                if (post.worth > one.best[i].worth)
                    one.best[i] = post;
                return;
            }
        one.best.push_back(post);
        return;
    }
    std::sort(one.best.begin(), one.best.end(), Better());
    if (one.best.size() > kKept)
        one.best.resize(kKept);
    one.done = true;
    if (one.best.empty())
        say(LogSquad, "lookouts around %.0f/%.0f: none, of %d places up there", one.middle.x, one.middle.z, static_cast<int>(one.up.size()));
    else
        say(LogSquad, "lookouts around %.0f/%.0f: %d, of %d places up there; the best at %.0f/%.0f, %.0f m up, %.0f m away, %.0f%% of it in sight%s",
            one.middle.x, one.middle.z, static_cast<int>(one.best.size()), static_cast<int>(one.up.size()), one.best[0].at.x, one.best[0].at.z,
            one.best[0].facts.high, one.best[0].facts.away, one.best[0].facts.open * 100.0f, one.best[0].facts.low ? ", something low at the edge" : "");
}

void forgetLookouts() { places.clear(); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
