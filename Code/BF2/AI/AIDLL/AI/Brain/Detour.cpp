// [CHOSEN, not recovered] docs/bot-brain.md

#include "Detour.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <string>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "MeshNavigator.h"
#include "SoldierBrain.h"
#include "WaySearch.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kPace = 0.5f;                   // metres between two looks at the ground
const float kStep = 0.25f, kSill = 0.12f;    // a kerb he walks up, if slowly; from a slope, where he slides along it
const float kClimb = 1.2f;                  // metres up a floor per metre on
const float kDrop = 2.2f;                   // what he takes down in one pace
const float kLeap = 6.5f;                   // and down when there is no other way: it hurts
// Measured: 6 m/s up against 14.7 m/s2 take him 1.2 m high. What he jumps onto, and how high he needs room for that.
const float kHop = 0.9f, kApex = 1.15f;
// From a steeper floor he has no say in the air (m_feetContactNormal in Soldier::handlePlayerInput).
const float kSpring = 0.8f;

IAIObjectEnvironment* engine() { return static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment); }
const IAITerrain* terrain() { return static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain); }

// What carries him there: the ground, or the water that he swims in, with his feet a metre under it.
float carries(const Vec3& at)
{
    return std::max(terrain()->getHeight(at.x, at.z), terrain()->getWaterLevel(at.x, at.z) - 1.0f);
}

bool drivesOff(IAIObject* object)
{
    IAIObjectMobile* const mobile = object ? object->getMobile() : 0;
    return mobile && mobile->getSpeedMagnitude() > 1.5f;
}

Vec3 between(const Vec3& a, const Vec3& b, float share)
{
    const Vec3 point = {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share};
    return point;
}

// Metres up per metre on, straight up the open ground there. Slantwise he climbs no better: he slides off all the same.
float gradeAt(const Vec3& at)
{
    Vec3 normal = {0.0f, 1.0f, 0.0f};
    terrain()->getNormal(at.x, at.z, normal);
    return std::sqrt(normal.x * normal.x + normal.z * normal.z) / std::max(normal.y, 0.01f);
}

// The foot of a bank, straight down from where he stands on it.
bool footOfBank(const Vec3& at, Vec3& foot)
{
    foot = at;
    for (int i = 0; i < 40; ++i)
    {
        Vec3 normal = {0.0f, 1.0f, 0.0f};
        terrain()->getNormal(foot.x, foot.z, normal);
        const float level = std::sqrt(normal.x * normal.x + normal.z * normal.z);
        if (level < 0.5f * normal.y)
            return i > 1;
        foot.x += normal.x / level * kPace;
        foot.z += normal.z / level * kPace;
        foot.y = terrain()->getHeight(foot.x, foot.z);
        if (terrain()->getWaterLevel(foot.x, foot.z) > foot.y + 1.0f)
            break;
    }
    return false;
}

Traps& trapsOf(int side)                    // what held men where nobody saw anything coming
{
    static Traps traps[2] = {Traps(0.4f), Traps(0.4f)};
    return traps[side == 2 ? 1 : 0];
}

Traps& forsakenBy(int side)
{
    static Traps places[2] = {Traps(1.5f), Traps(1.5f)};
    return places[side == 2 ? 1 : 0];
}

// What his own collision says about the ground around a place, half a metre at a time.
class Footing : public IGround
{
public:
    // `bars`: where something holds him that his collision does not tell.
    Footing(IAIObject* self, const Vec3& middle, float radius, float margin = 0.0f, const Bars* bars = 0,
            const Traps* traps = 0)
        : m_self(self), m_start(middle), m_margin(margin), m_drop(kDrop), m_bars(bars), m_traps(traps), m_time(now())
    {
        engine()->bodyGround(self, middle, radius + 2.0f, m_ground);
        // Anything that holds him as well as ordinary ground does where he still gets up.
        const float steepest = std::max(tuning().Detour_steepest, 0.01f);
        m_ground.grip = soleGrip(1.0f, 1.0f / std::sqrt(1.0f + steepest * steepest));
    }

    void leaps() { m_drop = kLeap; }
    void crawls() { m_crawls = true; m_rise = kStep; }          // flat where he cannot stand; nobody jumps from there
    void floats() { m_swim = 1.0f; }        // he is in the water already
    bool meets(const Vec3& from, const Vec3& by, BodyHit& hit, float margin = 0.0f) const
    {
        return engine()->bodyMeets(m_self, from, by, margin, m_ground, hit);
    }
    bool rests(const Vec3& from, float down, BodyFloor& floor) const
    {
        return engine()->bodyRests(m_self, from, down, m_ground, floor);
    }
    bool rests(const Vec3& from, float down, float& height) const
    {
        BodyFloor floor;
        const bool some = rests(from, down, floor);
        height = floor.height;
        return some;
    }
    // Up, across and down again.
    bool clears(const Vec3& from, const Vec3& level) const
    {
        const Vec3 up = {0.0f, kApex, 0.0f};
        BodyHit hit;
        return !meets(above(from, kHop), level, hit) && !meets(above(from, kApex), level, hit)
               && !meets(from, up, hit, -0.05f);            // not the wall he touches
    }

    virtual bool stands(Vec3& at, float from, float& cost)
    {
        const Vec3 over = {at.x, from + m_rise, at.z};
        const float afloat = terrain()->getWaterLevel(at.x, at.z) - 1.0f;       // where his feet are when he swims
        BodyFloor floor;
        const bool grounded = rests(over, m_rise + m_drop, floor);
        if (!grounded && (afloat < from - m_drop || terrain()->getHeight(at.x, at.z) > afloat))
            return false;                   // on nothing, or inside a bank: the water goes on under it
        const bool swims = !grounded || floor.height < afloat;
        if (!swims && floor.edge > kSill)
            return false;                   // on stairs, against the edge of the floor beside them
        at.y = swims ? std::min(afloat, from + kHop) : floor.height;
        m_slides = !swims && floor.up < 0.95f && floor.grip < m_ground.grip;
        // He goes into the water, or jumps down, when there is no other way. There with his feet on a steep bank he makes
        // 0.5 m/s, and 1.8 as soon as he swims (measured).
        cost = swims ? isEarth(at, 0.25f) && gradeAt(at) > 1.0f ? 6.0f : m_swim : at.y < from - kDrop ? 30.0f
               : at.y < from - 1.0f ? 8.0f : 1.0f;
        return true;
    }
    virtual bool passes(const Vec3& from, const Vec3& to, float& cost)
    {
        if (m_bars && m_bars->shuts(from, to, m_time))
            return false;
        if (m_traps && m_traps->lies(from, to))
            cost = std::max(cost, 8.0f);
        const float rise = to.y - from.y, run = flat(from, to);
        const bool starts = flat(from, m_start) < 0.01f;        // on a slope his feet are a little above the middle of it
        if (rise > 0.05f && isWet(from, 0.8f) && isEarth(to, 0.1f) && !getsOut(from, to))
            return false;
        if (isEarth(from, starts ? 0.35f : 0.1f) && isEarth(to, 0.1f))
        {
            const float grade = std::max(gradeAt(between(from, to, 0.5f)), gradeAt(to)), most = tuning().Detour_steepest;
            if (grade > (rise > 0.1f * run ? most : most + 0.2f) && rise > -0.7f * grade * run)
                return false;               // aslant down it he ends straight below
            if (grade > most && rise > -0.1f * run)
                cost = std::max(cost, 3.0f);        // along it, and slipping
        }
        const Vec3 by = {to.x - from.x, rise < -1.0f ? 0.0f : rise, to.z - from.z};
        BodyHit hit, other;
        // He may lean on something where he stands.
        if (!meets(from, by, hit, m_margin) || drivesOff(hit.object) || (starts && !meets(from, by, hit, -0.03f)))
            return rise <= kClimb * std::max(run, kPace) && (!m_slides || rise < 0.3f * run || isEarth(to, 0.1f));     // a roof, a smooth ramp
        if (isWet(from, 0.9f))
            return false;                   // nobody jumps while he swims
        if (m_crawls)
        {
            cost = std::max(cost, hit.moves ? 12.0f : 4.0f);    // slow, and nobody likes it under a tank
            m_ground.flat = true;
            const bool free = !meets(from, by, other) || (starts && !meets(from, by, other, -0.03f));
            m_ground.flat = false;
            return free && rise < 0.6f * run;
        }
        if (rise <= kStep && !meets(above(from, kStep), by, other) && walksUp(from, to, hit))
        {
            cost = std::max(cost, 2.0f);
            return true;
        }
        const Vec3 level = {by.x, 0.0f, by.z};
        BodyFloor floor;
        cost = std::max(cost, 6.0f);        // he jumps
        return clears(from, level) && (!rests(above(from, 0.1f), 0.5f, floor) || floor.up >= kSpring);
    }
    // Straight on over the ground, no dearer than `most` anywhere.
    bool leads(const Vec3& from, const Vec3& to, float most)
    {
        const int paces = std::max(1, static_cast<int>(std::ceil(flat(from, to) / kPace)));
        Vec3 at = from;
        for (int i = 1; i <= paces; ++i)
        {
            Vec3 next = between(from, to, static_cast<float>(i) / paces);
            float cost = 1.0f;
            next.y = at.y;
            if (!stands(next, at.y, cost) || !passes(at, next, cost) || cost > most)
                return false;
            at = next;
        }
        m_end = at;
        return true;
    }
    // Straight on to a corner of his way, on the floor where that lies.
    bool reaches(const Vec3& from, const Vec3& corner)
    {
        return leads(from, corner, 1.0f) && std::fabs(m_end.y - corner.y) < 0.5f;
    }

    // Out of the water: nowhere too steep from where his feet touch the bank.
    static bool getsOut(const Vec3& from, const Vec3& to)
    {
        for (int i = 1; i <= 4; ++i)
        {
            const Vec3 at = between(from, to, 0.25f * i);
            if (terrain()->getHeight(at.x, at.z) > from.y - 0.05f && gradeAt(at) > tuning().Detour_steepest)
                return false;
        }
        return true;
    }
    static bool isEarth(const Vec3& at, float within)
    {
        return std::fabs(terrain()->getHeight(at.x, at.z) - at.y) < within;
    }

    // Whether he gets up the kerb that he meets: as high as it is where he crosses it, for aslant beside the stairs it
    // grows while he slides down along it.
    bool walksUp(const Vec3& from, const Vec3& to, const BodyHit& hit) const
    {
        const float run = flat(from, to), side = std::sqrt(hit.normal.x * hit.normal.x + hit.normal.z * hit.normal.z);
        const float x = (to.x - from.x) / std::max(run, 0.01f), z = (to.z - from.z) / std::max(run, 0.01f);
        const float into = -(x * hit.normal.x + z * hit.normal.z) / std::max(side, 0.01f);
        if (side < 0.1f || into < 0.1f)
            return true;                    // he brushes past
        const float off = -((hit.at.x - from.x) * hit.normal.x + (hit.at.z - from.z) * hit.normal.z) / side;
        const float edge = std::max(0.0f, std::min(off / into, run));
        const Vec3 before = between(from, to, std::max(0.0f, edge - 0.05f) / run);
        const Vec3 behind = between(from, to, std::min(run, edge + 0.05f) / run);
        BodyFloor low, high;
        return rests(above(before, kStep), 1.0f, low) && rests(above(behind, kStep + 0.1f), 1.0f, high)
               && high.height - low.height <= (low.up > 0.95f ? kStep + 0.01f : kSill);
    }

private:
    IAIObject* m_self;
    float m_swim = 8.0f;
    Vec3 m_start, m_end = {0.0f, 0.0f, 0.0f};       // where he stands, and where leads() has brought him
    float m_margin, m_drop, m_rise = kHop;
    bool m_crawls = false;
    bool m_slides = false;                  // off the place asked about last
    const Bars* m_bars;
    const Traps* m_traps;
    double m_time;
    BodyGround m_ground;
};

enum Hindrance { HinderNone, HinderScenery, HinderVehicle, HinderWreck, HinderSlope, HinderTrap, HinderBar, HinderMan, HinderUnknown };

struct Obstacle
{
    Hindrance kind = HinderNone;
    IAIObject* object = 0;                  // null for scenery the AI has no record of
    std::string name;
    float metres = 0.0f;                    // he gets this far

    std::string text() const
    {
        static const char* const names[] = {"nothing", "scenery", "vehicle", "wreck", "a slope", "a place that held others",
                                            "a place that held him", "another soldier", "something"};
        return name.empty() ? names[kind] : std::string(names[kind]) + " " + name;
    }
};

// The legs of one soldier.
struct Legs
{
    unsigned int soldier = kNobody;
    double asked = -1000.0, since = 0.0, look = 0.0;    // when his walk last asked; when he last got on; when he looks again
    Vec3 from = {0.0f, 0.0f, 0.0f};         // where he last got on
    Vec3 goal = {0.0f, 0.0f, 0.0f};         // of this walk
    Vec2 pushed = {0.0f, 0.0f};             // which way he went last
    int pose = SPStanding;
    bool slow = false;                      // he crawls, or wades
    double flatAt = -1000.0;                // when he last lay
    Obstacle met;
    std::unique_ptr<WaySearch> search;
    int effort = 0;                         // 1: he looks again, further around; 2: and down from where he is; 3: crawling
    bool blind = false;                     // he knows no path there: he makes for the place itself
    double began = 0.0;
    int questions = 0;
    std::vector<Vec3> way;                  // round what he met
    std::size_t step = 0;
    Vec3 legFrom = {0.0f, 0.0f, 0.0f};      // where the leg to its next corner begins
    float room = 0.0f, nearest = 1000.0f;   // it keeps that far off things; how close he has come to that corner
    double cornerLook = 0.0;
    bool low = false, lies = false;         // there are places on it where he cannot stand; here is one
    double lowLook = 0.0, lieSince = 0.0;
    Bars held = Bars(0.4f, 30.0), bars = Bars(0.4f, 30.0);      // where he stood when it did, and what he keeps off now
    Trail trail;
    bool back = false;                      // he goes back the way he came
    double backAt = 0.0;
    bool shut = false;
    double shutAt = 0.0;
    int wanted = -1;                        // the pose his way asks for
    double wantedUntil = -1000.0;
    Rest rest;
    double restLook = 0.0, floorLook = 0.0;
    double groundAt = 0.0;                  // when he last stood on something, or swam
    float patience = 0.0f;                  // seconds for 0.4 m, where he is slow
    bool wedged = false;                    // he lies there to get free
    bool walked = true;                     // his feet went, the last time: not while he stands to shoot
    Vec3 pit = {0.0f, 0.0f, 0.0f};          // where he has been since `pitSince`, for all he tried
    double pitSince = 0.0, pitAsked = -1000.0, pitNext = 0.0;
    int struggles = 0;                      // ways he has pushed there
    Vec3 struggledFrom = {0.0f, 0.0f, 0.0f};
    float stirred = 0.0f;                   // how far that has moved him at the most

    bool left = false;                      // the side he lets another man pass on
    double asideUntil = -1000.0, asideLook = 0.0;

    bool key = false;                       // he holds the jump
    double jumpAt = -1000.0, hopLook = 0.0;
    bool judged = true;                     // whether that jump brought him over
    Vec3 jumpFrom = {0.0f, 0.0f, 0.0f}, jumpWay = {0.0f, 0.0f, 0.0f}, jumpTo = {0.0f, 0.0f, 0.0f};
    float jumpOver = 0.0f, rose = 0.0f;     // metres he has to get on for that; how high he came
    std::string jumpName;

    void begin(const Vec3& to)
    {
        goal = to;
        if (back)
            return;                         // first out of here
        search.reset();
        way.clear();
        step = 0;
        look = 0.0;
        shut = false;
    }
    void take(const std::vector<Vec3>& corners, float margin, const Vec3& at)
    {
        way = corners;
        room = margin;
        cornerLook = lowLook = 0.0;
        low = lies = false;
        head(0, at);
    }
    void head(std::size_t corner, const Vec3& at)
    {
        step = corner;
        legFrom = at;
        nearest = 1000.0f;
    }
    bool crawls() const { return lies && !way.empty(); }
    void want(SoldierPose which, double until)
    {
        wanted = which;
        wantedUntil = until;
    }
};
std::map<unsigned int, Legs> all;

struct Watch
{
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    ~Watch()
    {
        const double spent = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
        detourStats().microseconds += spent;
        detourStats().worst = std::max(detourStats().worst, spent);
    }
};

// All the soldiers share so many questions a frame.
int& questionsLeft(double time)
{
    static double frame = -1.0;
    static int left = 0;
    if (time != frame)
    {
        frame = time;
        left = static_cast<int>(tuning().Detour_perFrame);
    }
    return left;
}

bool onBank(const Vec3& at) { return Footing::isEarth(at, 0.35f) && gradeAt(at) > tuning().Detour_steepest; }

// Another man on foot that near, whichever side of him.
bool isCrowded(Information* own, const Vec3& at, float within)
{
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIObject* const object = players[i] && players[i]->getIsAlive() ? players[i]->getCurrentVehicle() : 0;
        if (!object || object == own->getAIObject() || !object->isOfType(ITSoldier))
            continue;
        const Vec3 there = object->getPosition();
        if (flat(there, at) < within && std::fabs(there.y - 1.0f - at.y) < 1.8f)
            return true;
    }
    return false;
}

// What holds him there is not to be seen: he keeps off it for a while, and the team once it has held another man.
void bar(BotMain* bot, Legs& legs, const Vec3& at, double time)
{
    if (MeshNavigator::serves() && isCrowded(selfOf(bot), standsAt(selfOf(bot)), 2.0f))
        return;                             // docs/navmesh.md: a crowd on some stairs is no trap
    legs.bars.add(at, time);
    if (trapsOf(bot->getSide()).note(at, bot->getBotId()))
        say(LogBot, "bot %u: the place %.1f/%.1f has held two of us: the team keeps off it", bot->getBotId(), at.x, at.z);
}

// Another man on foot, whoever he is, and he walks into him.
bool manInWay(Information* own, const Vec3& at, const Vec2& way)
{
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIObject* const object = players[i] && players[i]->getIsAlive() ? players[i]->getCurrentVehicle() : 0;
        if (object && object != own->getAIObject() && object->isOfType(ITSoldier)
            && runsInto(at, way, above(object->getPosition(), -1.0f)))
            return true;
    }
    return false;
}

// No faster than a crawl, and another man against him: round him, on the right unless there is a wall.
void giveWay(Information* own, Legs& legs, const Vec3& at, double time, Vec2& direction)
{
    if (direction.x == 0.0f && direction.y == 0.0f)
        return;
    if (time > legs.asideUntil)
    {
        if (time - legs.since < 0.25 || time < legs.asideLook || legs.slow)
            return;
        legs.asideLook = time + 0.1;
        if (!manInWay(own, at, direction))
            return;
        const Vec2 right = bearsAside(direction, false);
        const Vec3 by = {right.x * 0.3f, 0.0f, right.y * 0.3f};
        BodyHit hit;
        legs.left = Footing(own->getAIObject(), at, 1.0f).meets(at, by, hit);
        legs.asideUntil = time + 0.4;
    }
    direction = bearsAside(direction, legs.left);
}

// docs/navmesh.md: the mesh tells him how much room he has on either side. So he keeps off another man in time; with a wall
// on that side he goes on along it when the other gives way, and round him on the other side when he stands there.
void getBy(Information* own, const Vec3& at, Vec2& direction)
{
    if (direction.x == 0.0f && direction.y == 0.0f)
        return;
    const float speed = static_cast<float>(own->getMobile()->getSpeedMagnitude());
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    Passing next = {0, 0.0f, 1000.0f, false};
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        IAIObject* const object = players[i] && players[i]->getIsAlive() ? players[i]->getCurrentVehicle() : 0;
        if (!object || object == own->getAIObject() || !object->isOfType(ITSoldier))
            continue;
        IAIObjectMobile* const mobile = object->getMobile();
        const Vec3 pace3 = mobile ? mobile->getSpeed() : Vec3();
        const Vec2 pace = {pace3.x, pace3.z};
        const Passing passing = passes(at, direction, speed, above(object->getPosition(), -1.0f), pace);
        if (passing.side && passing.ahead < next.ahead)
            next = passing;
    }
    if (!next.side)
        return;
    float side = static_cast<float>(next.side), metres = next.metres;
    const Vec2 right = {direction.y, -direction.x};
    Vec2 way = {right.x * side, right.y * side};
    float room = MeshNavigator::room(at, way, metres);
    if (room < 0.1f && !next.comes)
    {
        side = -side;
        metres = 1.2f - metres;
        way.x = -way.x;
        way.y = -way.y;
        room = MeshNavigator::room(at, way, metres);
    }
    if (room < 0.1f)
        return;
    const float off = std::min(1.2f, std::min(metres, room) / std::max(next.ahead - 0.4f, 0.4f));
    const float length = std::sqrt(1.0f + off * off);
    direction.x = (direction.x + way.x * off) / length;
    direction.y = (direction.y + way.y * off) / length;
}

// Whether that is the very thing he wants to reach.
bool isGoal(IAIObject* met, unsigned int object)
{
    Information* const wanted = met && object != kNobody ? informationManager->getInformation(object) : 0;
    return wanted && flat(met->getPosition(), wanted->getPosition()) < 4.0f;
}

// Nothing moves him there, whichever way he pushes. Flat, he slips out of it.
void getDown(Bot* bot, Legs& legs, const Vec3& at, double time, const std::string& why)
{
    ++detourStats().hung;
    say(LogBot, "bot %u: %s at %.1f/%.1f/%.1f, down to get free", bot->getBotId(), why.c_str(), at.x, at.y, at.z);
    legs.wedged = true;
    legs.restLook = time + 5.5;             // and if that does not help, once more: up he has pushed every way in between
    legs.want(SPLying, time + 3.0);
}

// Looks for a way past it, to any point of the path behind it.
void lookFor(BotMain* bot, Information* own, Legs& legs, const Vec3& at, const Vec3& next, double time)
{
    const Tuning& t = tuning();
    std::vector<Vec3> path(1, at), goals;
    bot->getBotNavigation()->pathAhead(path);
    legs.blind = false;
    if (path.size() < 2 || flat(path[1], next) > 0.5f)
    {
        path.resize(1);                     // he does not walk by the path now
        path.push_back(next);
        legs.blind = flat(at, next) > 5.0f;
    }
    const bool wide = legs.effort == 1;
    const float from = std::min(legs.met.metres, t.Detour_ahead) + (wide ? 1.5f : 0.8f);
    const float apart = wide ? 2.5f : 1.0f, until = from + apart * 12.0f;
    float way = 0.0f, due = from;
    for (std::size_t i = 1; i < path.size() && due < until; ++i)
    {
        const float metres = flat(path[i - 1], path[i]);
        for (; due <= way + metres && due < until; due += apart)
            goals.push_back(between(path[i - 1], path[i], (due - way) / std::max(metres, 0.01f)));
        way += metres;
    }
    if (due < until)
        goals.push_back(path.back());
    const Footing ground(own->getAIObject(), at, until);
    std::vector<Vec3> useful;
    for (std::size_t i = 0; i < goals.size(); ++i)
    {
        const bool last = i + 1 == goals.size();
        Vec3 goal = goals[i];
        float height;                       // the path runs a little over or under the ground
        if (ground.rests(above(goal, 1.0f), 3.0f, height))
            goal.y = height;
        const bool deep = isWet(goal, 1.0f);
        if (deep)
            goal.y = carries(goal);
        // Not before what he met, nor on top of it.
        if (last || (flat(goal, at) > 1.3f
                     && (deep || Footing::isEarth(goal, 0.1f) || std::fabs(goal.y - goals[i].y) < 0.5f)))
            useful.push_back(goal);
    }
    legs.search.reset(new WaySearch());
    if (wide)
        legs.search->begin(at, useful, t.Detour_furthest, 900, 0.8f, 1.0f);
    else
        legs.search->begin(at, useful, t.Detour_radius, 600, 0.4f);
    legs.began = time;
    legs.questions = 0;
    ++detourStats().searches;
}

// Whatever he tries here, he gets nowhere: out of it the way he came in. Then the brain has to think of another place.
void turnBack(BotMain* bot, Legs& legs, const Vec3& at, double time, const std::string& why)
{
    ++detourStats().turned;
    if (legs.met.kind != HinderMan)
        bar(bot, legs, legs.trail.circling() > 0.5f ? legs.trail.middle() : at, time);
    legs.trail.rest();
    legs.held.clear();
    legs.way.clear();
    legs.search.reset();
    std::vector<Vec3> behind = legs.trail.back(at, 3.0f);
    Vec3 foot;
    if (onBank(at) && footOfBank(at, foot))
        behind.assign(1, foot);             // nobody stays there, nor gets up
    say(LogBot, "bot %u: %s at %.1f/%.1f, %s: %s", bot->getBotId(), why.c_str(), at.x, at.z, doingWhat(bot).c_str(),
        behind.empty() ? "and no way back" : "back the way he came");
    legs.shut = behind.empty();
    legs.shutAt = time;
    legs.back = !behind.empty();
    legs.backAt = time;
    if (behind.empty())
        return;
    legs.effort = 0;
    legs.search.reset(new WaySearch());
    legs.search->begin(at, behind, tuning().Detour_radius, 600, 0.6f);
    legs.began = time;
    legs.questions = 0;
}

// Goes on with the search, and takes the way it finds.
void think(BotMain* bot, Information* own, Legs& legs, const Vec3& at, const Vec3& next, double time)
{
    const Tuning& t = tuning();
    int& left = questionsLeft(time);
    const int most = std::min(left, 240);
    if (most <= 0)
        return;
    const float radius = legs.effort == 1 ? t.Detour_furthest : t.Detour_radius;
    const float margin = legs.effort || legs.back ? 0.0f : t.Detour_margin;
    Footing ground(own->getAIObject(), at, radius, margin, &legs.bars, &trapsOf(bot->getSide()));
    if (legs.effort == 2)
        ground.leaps();
    else if (legs.effort == 3)
        ground.crawls();
    if (legs.pose == SPSwimming || isWet(at, 0.8f))
        ground.floats();
    const SearchState state = legs.search->run(ground, most);
    left -= most;
    legs.questions += most;
    detourStats().questions += most;
    if (state == SearchRuns)
        return;
    const std::vector<Vec3>& way = legs.search->way();
    if (state == SearchFound || (state == SearchNearer && flat(way.back(), legs.goal) < 1.6f))
    {
        ++detourStats().found;
        legs.take(way, margin, at);
        legs.low = legs.effort == 3;
        // He has walked on meanwhile.
        for (std::size_t i = std::min<std::size_t>(way.size() - 1, 2); i > 0 && !legs.step; --i)
            if (ground.reaches(at, way[i]))
                legs.head(i, at);
        legs.from = at;
        legs.since = time;
        float metres = flat(at, legs.way[legs.step]);
        for (std::size_t i = legs.step + 1; i < legs.way.size(); ++i)
            metres += flat(legs.way[i - 1], legs.way[i]);
        if (!legs.back)
            say(LogBot, "bot %u: %s in his way at %.1f/%.1f: round it, %.0f m, %d corners (%.2f s, %d questions%s)",
                bot->getBotId(), legs.met.text().c_str(), at.x, at.z, metres, static_cast<int>(legs.way.size() - legs.step),
                time - legs.began, legs.questions,
                legs.effort == 3 ? ", flat on the ground" : legs.effort == 2 ? ", with a leap down" : legs.effort ? ", far around" : "");
        legs.search.reset();
        return;
    }
    if (legs.back)
    {
        legs.search.reset();                // then just as he came
        legs.take(legs.trail.back(at, 0.5f), 0.0f, at);
        legs.from = at;
        legs.since = time;
        return;
    }
    const bool pinned = legs.search->places() < 2;
    if (legs.effort < 3 && (!legs.blind || pinned))
    {
        legs.effort = legs.blind ? 3 : legs.effort + 1;
        lookFor(bot, own, legs, at, next, time);
        return;
    }
    legs.search.reset();
    if (pinned && !legs.struggles && flat(at, legs.pit) < 1.2f)
    {
        legs.pitSince = time - tuning().Detour_trapped;     // not a single step is free: no use in waiting
        legs.look = time + 1.0;
        return;
    }
    legs.shut = true;
    legs.shutAt = time;
    ++detourStats().shut;
    say(LogBot, "bot %u: no way past %s at %.1f/%.1f (%d questions)", bot->getBotId(), legs.met.text().c_str(), at.x, at.z,
        legs.questions);
    legs.held.add(at, time);
    if (onBank(at) || legs.held.count(at, 1.5f, time) > 2)
        turnBack(bot, legs, at, time, "shut in");
}

// What stands between him and the next metres of his path, if that is worth going round.
bool meets(BotMain* bot, Information* own, Legs& legs, const Vec3& at, const Vec3& next, unsigned int object, bool stalled,
           double time)
{
    const float away = flat(at, next), metres = std::min(away, tuning().Detour_ahead);
    ++detourStats().looks;
    Obstacle& met = legs.met;
    met = Obstacle();
    met.metres = metres;
    const Vec3 ahead = between(at, next, metres / away);
    const Vec3 by = {ahead.x - at.x, std::max(-metres, std::min(ahead.y - at.y, metres)), ahead.z - at.z};
    Footing ground(own->getAIObject(), between(at, ahead, 0.5f), metres * 0.5f + 1.0f);
    if (legs.pose == SPSwimming)
        ground.floats();
    BodyHit hit;
    if (ground.meets(at, by, hit))
    {
        IAIObjectPhysical* const physical = hit.moves && hit.object ? hit.object->getPhysical() : 0;
        met.kind = !hit.moves ? HinderScenery : physical && !(physical->getHealth() > 0.0f) ? HinderWreck : HinderVehicle;
        met.object = hit.object;
        met.name = hit.name;
        met.metres = hit.metres;
    }
    if (stalled && (met.kind == HinderNone || met.kind == HinderScenery) && MeshNavigator::isOpen(at, ahead))
    {
        // docs/navmesh.md: nothing that stays stands there. Others crowd round him, and let each other by; or he brushed
        // against something, and is over it.
        const bool crowd = isCrowded(own, at, 1.2f);
        legs.held.add(at, time);
        if (legs.held.count(at, 1.0f, time) <= (crowd ? 4 : 1))
        {
            legs.from = at;
            legs.since = time - 0.25;
            return false;
        }
    }
    if (stalled)
    {
        const bool seen = met.kind != HinderNone && met.metres < 0.6f;
        if (seen && legs.held.count(at, 1.0f, time))        // that way he tried already
            legs.bars.add(between(at, next, std::min(1.0f, 0.45f / away)), time);
        if (seen)
            return true;
        met = Obstacle();
        met.kind = manInWay(own, at, legs.pushed) ? HinderMan : HinderUnknown;
        const Vec3 there = {at.x + legs.pushed.x * 0.45f, at.y, at.z + legs.pushed.y * 0.45f};
        if (met.kind == HinderUnknown)
            bar(bot, legs, there, time);
        return true;
    }
    if (drivesOff(met.object) || isGoal(met.object, object))
        return false;
    if (met.kind == HinderVehicle || met.kind == HinderWreck)
        return true;
    // docs/navmesh.md: where the mesh leads straight on, no scenery and no slope stands in his way.
    const bool open = MeshNavigator::isOpen(at, ahead);
    // Stairs and ramps look like walls from afar, what is low he jumps over, and no slope meets the body.
    if (!open && met.kind == HinderScenery && !ground.leads(at, between(at, next, std::min(1.0f, (met.metres + 0.6f) / away)), 6.0f))
        return !bot->getBotNavigation()->findsAnew(at, next);
    const bool afloat = legs.pose == SPSwimming;
    const float most = own->getPhysical()->isInWater() ? 0.4f : 1.0f;
    float climbs = 0.0f, foot = 0.0f;       // metres up where it is too steep, and how far that is
    float slips = 0.0f;                     // metres along a bank that he would slide down
    for (float on = 0.0f; !open && on + kPace <= metres; on += kPace)
    {
        const Vec3 a = between(at, next, on / away), b = between(at, next, (on + kPace) / away);
        const float rise = afloat ? carries(b) - carries(a) : terrain()->getHeight(b.x, b.z) - terrain()->getHeight(a.x, a.z);
        const float grade = gradeAt(between(a, b, 0.5f));
        const bool steep = rise > 0.1f * kPace && grade > tuning().Detour_steepest;
        const bool slides = !steep && rise > -0.7f * grade * kPace && grade > tuning().Detour_steepest + 0.2f
                            && terrain()->getHeight(b.x, b.z) > carries(b) - 0.05f;
        foot = !(steep || slides) || climbs + slips > 0.0f ? foot : on;
        climbs = steep ? climbs + rise : 0.0f;
        slips = slides ? slips + kPace : 0.0f;
        if ((climbs < most && slips < 0.9f) || ground.leads(at, b, 6.0f))
            continue;                       // less than that his run takes him up; nobody runs in the water
        met = Obstacle();
        met.kind = HinderSlope;
        met.metres = foot;
        return !bot->getBotNavigation()->findsAnew(at, next);
    }
    const bool barred = legs.bars.shuts(at, ahead, time);
    if (!barred && !trapsOf(bot->getSide()).lies(at, ahead))
        return false;
    met = Obstacle();
    met.kind = barred ? HinderBar : HinderTrap;
    met.metres = 0.5f;
    return true;
}

// Presses the key. `way`: a metre on; `over`: how far he has to get on that he is over it; `lands`: where he means to.
bool jump(Bot* bot, Information* own, Legs& legs, const Vec3& at, const Vec3& way, float over, const Vec3& lands,
          const std::string& name, const Footing& ground, double time)
{
    legs.want(SPStanding, time + 0.8);
    // Nobody jumps from his knees, in the air, or within a second of getting up (jump-delay-after-prone).
    float height;
    if (own->getSoldierPose() != SPStanding || time - legs.flatAt < 1.05 || !ground.rests(above(at, 0.1f), 0.3f, height))
        return false;
    static_cast<BotMain*>(bot)->getBotNavigation()->holdJump(true);
    legs.key = true;
    legs.jumpAt = time;
    legs.jumpFrom = at;
    legs.jumpWay = way;
    legs.jumpTo = lands;
    legs.jumpOver = over;
    legs.jumpName = name;
    legs.rose = 0.0f;
    legs.judged = false;
    ++detourStats().hops;
    return true;
}

// A low wall, the trail of a gun: over it, without stopping. `there`: no further than `next`.
void hop(Bot* bot, Information* own, Legs& legs, const Vec3& at, const Vec3& next, bool there, unsigned int object, double time)
{
    const float away = flat(at, next);
    if (legs.key || !legs.judged || time < legs.hopLook || away < 0.1f || legs.pose == SPSwimming)
        return;
    legs.hopLook = time + 0.1;
    const float speed = static_cast<float>(own->getMobile()->getSpeedMagnitude()), reach = 0.3f + 0.2f * speed;
    const Vec3 way = {(next.x - at.x) / away, 0.0f, (next.z - at.z) / away};
    const Vec3 ahead = {at.x + way.x * reach, at.y + kHop, at.z + way.z * reach};
    const Footing ground(own->getAIObject(), at, reach + 1.0f);
    BodyFloor floor;
    if (!ground.rests(above(at, 0.1f), 0.5f, floor) || floor.up < kSpring)
        return;
    const float kerb = floor.up > 0.95f ? kStep : kSill;
    // As the ground goes: up the stairs, not into them.
    const float rise = ground.rests(ahead, kHop + reach, floor) ? floor.height - at.y : 0.0f;
    const Vec3 by = {way.x * reach, std::max(-0.3f * reach, std::min(rise, reach)), way.z * reach};
    BodyHit hit, other;
    if (!ground.meets(at, by, hit) || drivesOff(hit.object) || isGoal(hit.object, object)
        || (!hit.moves && MeshNavigator::isOpen(at, {ahead.x, at.y, ahead.z}))      // docs/navmesh.md: he walks up that
        || (speed > 1.2f && !ground.meets(above(at, kerb), by, other)))             // he walks up a kerb
        return;
    const float across = hit.metres + 0.6f;
    const Vec3 level = {way.x * across, 0.0f, way.z * across};
    const Vec3 over = {at.x + level.x, at.y + kHop, at.z + level.z};
    if (legs.bars.shuts(at, over, time))
        return;                             // he has tried that
    float height;
    if (!ground.clears(at, level) || !ground.rests(over, kHop + kDrop, height))
        return;
    const float metres = there ? std::max(away, across) : across + 4.0f;
    const Vec3 lands = {at.x + way.x * metres, at.y, at.z + way.z * metres};
    jump(bot, own, legs, at, way, hit.metres, lands, hit.name, ground, time);
}

// Down again: if that was not over it, he does not try there a second time.
void judge(BotMain* bot, Information* own, Legs& legs, const Vec3& at, double time)
{
    if (legs.judged)
        return;
    const double passed = time - legs.jumpAt;
    if (passed < 0.95 && (passed < 0.5 || legs.rose < 0.3f))
        return;
    Footing ground(own->getAIObject(), at, 4.0f);
    float height;
    if (passed < 0.95 && !ground.rests(above(at, 0.05f), 0.15f, height))
        return;
    legs.judged = true;
    legs.from = at;
    legs.since = legs.look = time;
    if (legs.rose < 0.3f || legs.struggles)
        return;                             // he never left the ground, or only wants to get out of there
    const float on = (at.x - legs.jumpFrom.x) * legs.jumpWay.x + (at.z - legs.jumpFrom.z) * legs.jumpWay.z;
    if (on > legs.jumpOver + 0.3f || (on > legs.jumpOver && at.y > legs.jumpFrom.y + 0.25f))
    {
        // Over it, and perhaps further than he thought: what he planned before must not lead him back.
        std::size_t next = legs.way.size();
        for (std::size_t i = legs.step; i < legs.way.size() && flat(at, legs.way[i]) < 4.0f; ++i)
            if (ground.reaches(at, legs.way[i]))
                next = i;
        if (next < legs.way.size())
            legs.head(next, at);
        else
        {
            legs.way.clear();
            bot->getBotNavigation()->rejoin(at);
        }
        return;
    }
    ++detourStats().missed;
    say(LogBot, "bot %u: could not jump over %s at %.1f/%.1f", bot->getBotId(), legs.jumpName.c_str(), legs.jumpFrom.x,
        legs.jumpFrom.z);
    const float metres = legs.jumpOver + 0.3f;
    const Vec3 there = {legs.jumpFrom.x + legs.jumpWay.x * metres, legs.jumpFrom.y, legs.jumpFrom.z + legs.jumpWay.z * metres};
    bar(bot, legs, there, time);
    legs.way.clear();
}

// The edge of a floor or a bonnet between his spheres: his feet find no ground, or something presses on him from above,
// and whatever he moves to the collision takes back. No path starts there either. Or it is something else, and no key
// stirs him.
void freeBody(Bot* bot, Information* own, Legs& legs, double time)
{
    const Vec3 at = standsAt(own);
    if (time > legs.floorLook && time > legs.restLook && (legs.pose == SPStanding || legs.pose == SPCrouching))
    {
        legs.floorLook = time + 0.4;
        const Footing ground(own->getAIObject(), at, 1.0f);
        float height;
        if (ground.rests(above(at, kHop), kHop - 0.15f, height) && height > at.y + 0.15f)
        {
            getDown(bot, legs, at, time, "stands in a floor");  // as after a spawn next to his leader by a porch
            return;
        }
    }
    if (legs.rest.stirs(at, time, legs.walked, legs.wedged ? 0.6f : 0.15f))
    {
        if (legs.wedged && !legs.crawls())
            legs.wantedUntil = time;
        legs.wedged = false;
        return;
    }
    const int pose = own->getSoldierPose();
    if (legs.rest.seconds() < 0.7f || time < legs.restLook || pose == SPLying || pose == SPSwimming)
        return;
    legs.wedged = false;
    legs.restLook = time + 0.5;
    const Footing ground(own->getAIObject(), at, 1.0f);
    const Vec3 up = {0.0f, 0.1f, 0.0f};
    BodyHit hit;
    float height;
    const bool hangs = !ground.rests(above(at, 0.05f), 0.45f, height);
    const bool pressed = !hangs && ground.meets(at, up, hit, -0.03f) && hit.normal.y < -0.3f && hit.metres < 0.06f;
    if (hangs || pressed)
        getDown(bot, legs, at, time, hangs ? "hangs on something, his feet on nothing," : std::string("wedged in ") + hit.name);
    else if (legs.rest.pushed() > 1.5f && !onBank(at))      // there he would slide where he cannot get up any more
        getDown(bot, legs, at, time, "does not stir");
}

// The next corner of the detour; false when he is through. He leaves none out unless he gets straight to the one behind:
// that would take him against the very thing he goes round.
bool goesOn(BotMain* bot, Information* own, Legs& legs, const Vec3& at, double time)
{
    while (legs.step < legs.way.size())
    {
        const Vec3& corner = legs.way[legs.step];
        const bool last = legs.step + 1 == legs.way.size();
        const float away = flat(at, corner);
        if ((away < (last ? 0.35f : 0.15f) || (legs.nearest < 0.35f && away > legs.nearest + 0.03f))
            && std::fabs(at.y - corner.y) < 0.7f)
        {
            legs.head(legs.step + 1, corner);       // there, or just past it
            continue;
        }
        legs.nearest = std::min(legs.nearest, away);
        if (last || away > 1.5f || time < legs.cornerLook)
            return true;
        legs.cornerLook = time + 0.1;
        const Vec3& next = legs.way[legs.step + 1];
        Footing ground(own->getAIObject(), at, flat(at, next), legs.room, &legs.bars, &trapsOf(bot->getSide()));
        if (!ground.reaches(at, next))
            return true;
        legs.head(legs.step + 1, at);
    }
    return false;
}

// How long he may take for the next step.
double patienceOf(const Legs& legs) { return std::max(legs.patience, tuning().Detour_stalled); }

void towards(const Vec3& at, const Vec3& to, Vec2& direction)
{
    const float away = flat(at, to);
    direction.x = away > 0.01f ? (to.x - at.x) / away : 0.0f;
    direction.y = away > 0.01f ? (to.z - at.z) / away : 0.0f;
}

// Slid down a bank behind a hedge, or the like: for seconds nothing has brought him a metre on. He does what anyone does
// there, jumps and pushes this way and that, and keeps to a way as long as it gets him on. Never up the bank, nor off a
// roof.
bool struggles(BotMain* bot, Information* own, Legs& legs, const Vec3& at, double time, Vec2& direction)
{
    const double passed = time - legs.pitAsked;
    legs.pitAsked = time;
    if (flat(at, legs.pit) > 1.2f || std::fabs(at.y - legs.pit.y) > 1.2f || passed < 0.0)
    {
        if (legs.struggles)
        {
            say(LogBot, "bot %u: out of the hole at %.1f/%.1f after %.0f s", bot->getBotId(), legs.pit.x, legs.pit.z,
                time - legs.pitSince);
            bar(bot, legs, legs.pit, time);
            legs.back = false;
            legs.begin(legs.goal);
            legs.trail.rest();
        }
        legs.pit = at;
        legs.pitSince = time;
        legs.struggles = 0;
        legs.stirred = 0.0f;
        return false;
    }
    // Only the time that he wants to walk and his way lets him: not while he stands to shoot.
    if (passed > 0.5 || (!legs.walked && (legs.pushed.x != 0.0f || legs.pushed.y != 0.0f)))
        legs.pitSince = std::min(time, legs.pitSince + passed);
    if (time - legs.pitSince < tuning().Detour_trapped || legs.pose == SPSwimming || (direction.x == 0.0f && direction.y == 0.0f))
        return false;
    // Nor as long as a way that he has found gets him on.
    if (!legs.struggles && !legs.way.empty() && time - legs.since < patienceOf(legs))
        return false;
    const Vec2 wanted = direction;
    const Footing ground(own->getAIObject(), at, 2.0f);
    if (legs.struggles)
        legs.stirred = std::max(legs.stirred, flat(at, legs.struggledFrom) + std::fabs(at.y - legs.struggledFrom.y));
    if (!legs.struggles || time > legs.pitNext)
    {
        if (!legs.struggles)
            say(LogBot, "bot %u: trapped at %.1f/%.1f/%.1f, %s: jumps and pushes every way", bot->getBotId(), at.x, at.y, at.z,
                doingWhat(bot).c_str());
        // All the way round in vain, or he does not even stir, as in the branches of a tree. Flat he is lower than what
        // holds him; but he may slide where he cannot get up any more, so that comes last.
        const bool round = legs.struggles > 7 && flat(at, legs.struggledFrom) < 0.25f;
        if (!legs.wedged && (round || (legs.struggles > 1 && legs.stirred < 0.1f)))
            getDown(bot, legs, at, time, "still trapped");
        if (!legs.struggles || flat(at, legs.struggledFrom) < 0.25f)
        {
            Vec3 normal = {0.0f, 1.0f, 0.0f};
            if (onBank(at))
                terrain()->getNormal(at.x, at.z, normal);
            for (int i = 0; i < 8; ++i)
            {
                const Vec2 way = struggleWay(wanted, legs.struggles++);
                const Vec3 over = {at.x + way.x, at.y + kHop, at.z + way.y};
                float height;
                if (way.x * normal.x + way.y * normal.z > -0.35f && ground.rests(over, kHop + kLeap, height))
                    break;
            }
        }
        legs.struggledFrom = at;
        legs.pitNext = time + 1.2;
    }
    direction = struggleWay(wanted, legs.struggles - 1);
    const Vec3 way = {direction.x, 0.0f, direction.y}, lands = {at.x + way.x * 1.5f, at.y, at.z + way.z * 1.5f};
    if (!legs.key && !(legs.wedged && time < legs.wantedUntil))
        jump(bot, own, legs, at, way, 0.0f, lands, "what holds him", ground, time);
    return true;
}

// Flat on the ground as long as the next metres of his way leave no room to stand.
bool crawls(Information* own, Legs& legs, const Vec3& at, double time, Vec2& direction)
{
    if (legs.low && time >= legs.lowLook)
    {
        legs.lowLook = time + 0.2;
        Footing ground(own->getAIObject(), at, 3.0f);
        const bool lay = legs.lies;
        Vec3 from = at;
        float metres = 0.0f;
        legs.lies = false;
        for (std::size_t i = legs.step; i < legs.way.size() && metres < 1.5f && !legs.lies; ++i)
        {
            legs.lies = !ground.reaches(from, legs.way[i]);
            metres += flat(from, legs.way[i]);
            from = legs.way[i];
        }
        if (!lay)
            legs.lieSince = time;
    }
    if (legs.pose == SPLying)
        legs.lieSince = time;
    if (!legs.lies)
        return false;
    legs.want(SPLying, time + 0.5);
    if (legs.pose != SPLying)
    {
        const Vec2 waits = {0.0f, 0.0f};
        direction = waits;
        if (time - legs.lieSince > 2.5)     // he cannot even do that
        {
            legs.way.clear();
            legs.lies = false;
            legs.shut = true;
            legs.shutAt = time;
        }
    }
    return true;
}

void walk(BotMain* bot, Information* own, Legs& legs, const Vec3& at, const Vec3& to, unsigned int object, double time,
          Vec2& direction)
{
    const Vec2 waits = {0.0f, 0.0f};
    judge(bot, own, legs, at, time);
    if (!legs.judged)
    {
        legs.pitAsked = time;
        towards(at, legs.jumpTo, direction);        // in the air he does not change his mind
        if (flat(at, legs.jumpTo) < 0.25f)
            direction = waits;
        return;
    }
    towards(at, to, direction);
    if (struggles(bot, own, legs, at, time, direction))
        return;
    if (legs.shut)
    {
        direction = waits;                  // until the brain has another idea
        if (time - legs.shutAt > 4.0)
            legs.begin(legs.goal);          // it has none
        return;
    }
    if (legs.trail.circling() > tuning().Detour_circling && MeshNavigator::serves() && isCrowded(own, at, 1.5f))
        legs.trail.rest();                  // docs/navmesh.md: the others push him about; who stands still there holds them all up
    if (legs.trail.circling() > tuning().Detour_circling)
    {
        turnBack(bot, legs, at, time, "gets nowhere");
        if (legs.shut)
        {
            direction = waits;
            return;
        }
    }
    if (legs.step < legs.way.size() && strays(at, legs.legFrom, legs.way[legs.step]))
    {
        legs.way.clear();
        legs.back = false;
        legs.look = time;
    }
    const bool stalled = time - legs.since > patienceOf(legs);
    const bool leads = !legs.way.empty() && goesOn(bot, own, legs, at, time);
    if (leads && !stalled)
    {
        towards(at, legs.way[legs.step], direction);
        if (!crawls(own, legs, at, time, direction))
            hop(bot, own, legs, at, legs.way[legs.step], true, object, time);
        return;
    }
    if (legs.back && !legs.search)
    {
        legs.back = false;                  // out of it, or held once more
        legs.way.clear();
        legs.shut = !stalled;
        legs.shutAt = time - 3.0;
        direction = waits;
        return;
    }
    if (!legs.way.empty())
    {
        if (!stalled)
            bot->getBotNavigation()->rejoin(at);
        legs.way.clear();
        legs.look = time;
    }
    // docs/navmesh.md: with his feet off the ground he heads for what need not be his way.
    const bool flies = MeshNavigator::serves() && own->getPhysical()->isInAir() && !own->getPhysical()->isInWater();
    if (!legs.search && flat(at, to) > 0.3f && ((time >= legs.look && !flies) || stalled))
    {
        legs.look = time + tuning().Detour_every;
        const Vec2 pushed = legs.pushed;
        if (meets(bot, own, legs, at, to, object, stalled, time))
        {
            // Held there once more by nothing that he sees, as on the steep bank of a river: anyone jumps then.
            const bool again = stalled && legs.met.kind == HinderUnknown && legs.held.count(at, 1.0f, time) > 0;
            if (stalled)
                legs.held.add(at, time);
            const Vec3 way = {pushed.x, 0.0f, pushed.y}, up = {0.0f, kApex, 0.0f};
            const Vec3 lands = {at.x + way.x * 1.5f, at.y, at.z + way.z * 1.5f};
            const Footing ground(own->getAIObject(), at, 1.0f);
            BodyHit hit;
            if (again && !ground.meets(at, up, hit, -0.05f)
                && jump(bot, own, legs, at, way, 0.0f, lands, "what holds him", ground, time))
                return;
            legs.effort = 0;
            if (legs.held.count(at, 1.5f, time) > 3)        // whatever he tries, it holds him
                turnBack(bot, legs, at, time, "held by " + legs.met.text());
            else
                lookFor(bot, own, legs, at, to, time);
        }
    }
    if (!legs.search)
    {
        if (legs.shut)
            direction = waits;
        else
            hop(bot, own, legs, at, to, flat(to, legs.goal) < 0.3f, object, time);
        return;
    }
    think(bot, own, legs, at, to, time);
    if (legs.shut || legs.back || (legs.search && (stalled || legs.met.metres < 1.0f)))
        direction = waits;
    else if (!legs.way.empty() && goesOn(bot, own, legs, at, time))
        towards(at, legs.way[legs.step], direction);
}

} // namespace

bool steer(Bot* bot, const Vec2& next, const Vec3& goal, unsigned int object, Vec2& direction)
{
    BotMain* const self = static_cast<BotMain*>(bot);
    if (!(tuning().Detour_active > 0.0f) || !controls(self))
        return false;
    const Watch watch;
    const double time = now();
    Information* const own = selfOf(bot);
    const Vec3 at = standsAt(own);
    Legs& legs = all[bot->getBotId()];
    if (legs.soldier != bot->getCurrentEquipment() || time < legs.asked)
    {
        legs = Legs();
        legs.soldier = bot->getCurrentEquipment();
    }
    const int pose = own->getSoldierPose();
    const bool wades = own->getPhysical()->isInWater();
    legs.slow = pose == SPLying || wades;
    // Crawling; up to the chest in water, where he makes 0.6 m/s (measured; 1 at 0.7 m, 2.4 at half a metre).
    legs.patience = pose == SPLying ? 1.6f : wades && isWet(at, 0.6f) ? 1.0f : 0.0f;
    legs.trail.walk(at, time, !legs.walked ? 0.0f : legs.slow ? 0.4f : 1.0f, legs.judged);
    if (flat(at, goal) < 0.8f)
        legs.trail.rest();
    // No wonder that he does not get on: he was told to wait, or he gets up.
    if (time - legs.asked > 0.4 || flat(at, legs.from) > 0.4f || pose != legs.pose || !legs.walked
        || (legs.pushed.x == 0.0f && legs.pushed.y == 0.0f))
    {
        legs.from = at;
        legs.since = time;
    }
    legs.pose = pose;
    if (pose == SPLying)
        legs.flatAt = time;
    if (legs.back && (time - legs.asked > 3.0 || time - legs.backAt > 6.0))
        legs.back = false;
    if (time - legs.asked > 3.0 || flat(goal, legs.goal) > 2.0f)
        legs.begin(goal);
    legs.asked = time;

    Vec3 to = {next.x, at.y, next.y};
    if (self->getBotNavigation()->isCommitted())
    {
        legs.begin(goal);                   // into it, or off it: what he meets there is what he wants
        towards(at, to, direction);
        legs.pushed = direction;
        return true;
    }
    std::vector<Vec3> path;
    self->getBotNavigation()->pathAhead(path);
    if (flat(goal, to) < 0.3f)
        to.y = goal.y;
    else if (!path.empty() && flat(path[0], to) < 0.3f)
        to.y = path[0].y;
    if (legs.judged && time - legs.groundAt > 0.4)
    {
        towards(at, to, direction);         // he falls: what there is in his way he sees once he is down
        legs.begin(goal);
        legs.from = legs.pit = at;
        legs.since = legs.pitSince = time;
    }
    else
        walk(self, own, legs, at, to, object, time, direction);
    if (legs.judged && MeshNavigator::serves())
        getBy(own, at, direction);
    else if (legs.judged)
        giveWay(own, legs, at, time, direction);
    if (MeshNavigator::serves() && direction.x * legs.pushed.x + direction.y * legs.pushed.y < -0.3f)
    {
        legs.from = at;                     // he turns round: that takes him a while (docs/navmesh.md)
        legs.since = time;
    }
    legs.pushed = direction;
    const float left = flat(at, goal);
    if (legs.judged && legs.way.empty() && left < 1.0f && flat(goal, to) < 0.3f)
    {
        direction.x *= std::max(left, 0.4f);    // at a run he would circle round it
        direction.y *= std::max(left, 0.4f);
    }
    return true;
}

std::string whatHolds(unsigned int bot)
{
    const std::map<unsigned int, Legs>::const_iterator it = all.find(bot);
    return it == all.end() || now() - it->second.asked > 1.0 || it->second.met.kind == HinderNone ? std::string()
                                                                                                 : it->second.met.text();
}

int poseForWay(unsigned int bot)
{
    const std::map<unsigned int, Legs>::const_iterator it = all.find(bot);
    return it != all.end() && now() < it->second.wantedUntil ? it->second.wanted : -1;
}

void restLegs(Bot* bot)
{
    Information* const own = selfOf(bot);
    const bool ours = tuning().Detour_active > 0.0f && controls(static_cast<BotMain*>(bot));
    const std::map<unsigned int, Legs>::iterator it = all.find(bot->getBotId());
    const bool same = it != all.end() && it->second.soldier == bot->getCurrentEquipment();
    if (!own || (!same && !ours))
        return;
    Legs& legs = all[bot->getBotId()];
    if (!same)
    {
        legs = Legs();                      // he may come down on something that holds him before he takes a step
        legs.soldier = bot->getCurrentEquipment();
    }
    const double time = now();
    // The keys as he left them: by the time he walks they are let go.
    const io::PlayerInput* const keys = bot->getInput();
    legs.walked = std::fabs(keys->inputs[io::PIThrottle]) + std::fabs(keys->inputs[io::PIYaw]) > 0.05f;
    if (!own->getPhysical()->isInAir() || own->getPhysical()->isInWater() || own->getMobile()->getSpeed().y > -1.0f)
        legs.groundAt = time;
    if (ours)
        freeBody(bot, own, legs, time);
    if (legs.judged)
        return;
    legs.rose = std::max(legs.rose, standsAt(own).y - legs.jumpFrom.y);
    if (!legs.key)
        return;
    // Held longer it lifts him again while he still touches the ground: 1.6 m, and into the ceiling.
    legs.key = legs.rose < 0.1f && time - legs.jumpAt < (legs.rose > 0.0f ? 0.03 : 0.3);
    static_cast<BotMain*>(bot)->getBotNavigation()->holdJump(legs.key);
}

// Where he has to jump, or squeezes past something, there is always one.
bool turnsOnDetour(unsigned int bot, const Vec3& at)
{
    const std::map<unsigned int, Legs>::const_iterator it = all.find(bot);
    if (it == all.end() || it->second.way.empty() || now() - it->second.asked > 0.5)
        return false;
    const Legs& legs = it->second;
    return legs.step >= legs.way.size() || flat(at, legs.way[legs.step]) < tuning().Pace_turns + 1.0f;
}

bool isShut(unsigned int bot)
{
    const std::map<unsigned int, Legs>::const_iterator it = all.find(bot);
    return it != all.end() && it->second.shut && now() - it->second.asked < 0.5;
}

void forsake(int side, const Vec3& place, unsigned int bot)
{
    if (forsakenBy(side).note(place, bot))
        say(LogBot, "bot %u: two of us gave up the place %.0f/%.0f: the team forgets it", bot, place.x, place.z);
}

bool isForsaken(int side, const Vec3& place) { return forsakenBy(side).lies(place, place); }

DetourStats& detourStats()
{
    static DetourStats stats;
    return stats;
}

void forgetDetours()
{
    all.clear();
    for (int side = 1; side <= 2; ++side)
    {
        trapsOf(side) = Traps(0.4f);
        forsakenBy(side) = Traps(1.5f);
    }
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
