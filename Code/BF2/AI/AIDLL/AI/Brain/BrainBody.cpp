// [CHOSEN, not recovered] docs/bot-brain.md

#include "BrainBody.h"

#include <map>

#include "BrainRules.h"
#include "BrainWorld.h"
#include "SoldierBrain.h"
#include "ToolUse.h"
#include "WorkBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/SquadManager.h"
#include "../AIBotActionPlan/BAPALook.h"
#include "../AIBotActionPlan/BAPAMergeSoldierInputs.h"
#include "../AIBotActionPlan/BAPActionInline.h"
#include "../AIBotActionPlan/BAPCombinerParallel.h"
#include "../AIBotActionPlan/BAPConFalse.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kThere = 0.3f;                  // metres

class LookAsTold : public BAPALook
{
public:
    LookAsTold(Bot* bot, BAPCondition* never, unsigned long long controls)
        : BAPALook(0.0f, never, controls, kLookPattern), m_who(bot)
    {
        never->setOwner(this);
    }
    virtual ~LookAsTold() { delete m_endCondition; }
    virtual Vec3 getLookDirection(bool& ok)
    {
        Vec3 direction = {0.0f, 0.0f, 1.0f};
        ok = gaze(m_who, direction);
        return direction;
    }

private:
    Bot* m_who;
};

bool shelledThere(const Vec3& at, const Vec3& next, int side)
{
    double since;
    int by;
    SquadManager* const squads = SquadManager::m_instance;
    return squads->isInArtilleryDangerZone(next, side, since, by) && !squads->isInArtilleryDangerZone(at, side, since, by);
}

} // namespace

WalkAsTold::WalkAsTold(Bot* bot, const Vec3& from, float speed, unsigned long long controls, int patternId)
    : BAPAMoveToFinding(bot, from, speed, speed, 0, controls, patternId, 0.0f, 0.0f), m_who(bot), m_refused(-1000.0), m_how(""), m_edge(-1.0)
{
    m_way.x = m_way.y = 0.0f;
}

namespace {

struct Feet { const char* how = ""; double at = -1000.0; };
std::map<unsigned int, Feet> feetOf;

// Whether the ground goes away under him in that direction.
bool dropsAhead(Information* own, const Vec3& at, float x, float z, bool (*deep)(float, float) = isDrop, float until = 100.0f)
{
    static const float metres[] = {1.2f, 2.4f};
    for (int i = 0; i < 2 && metres[i] <= until; ++i)
    {
        const Vec3 over = {at.x + x * metres[i], at.y + 1.0f, at.z + z * metres[i]}, under = {over.x, at.y - 7.0f, over.z};
        Vec3 hit = under;
        const float terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getTerrainAltitude(over.x, over.z);
        float floor = hitsBefore(over, under, own->getAIObject(), hit) ? hit.y : under.y;
        if (terrain < at.y + 1.0f)
            floor = std::max(floor, terrain);
        if (deep(metres[i], at.y - floor))
            return true;
    }
    return false;
}

} // namespace

bool overTheEdge(Bot* bot, const Vec2& way)
{
    Information* const own = selfOf(bot);
    const float length = std::sqrt(way.x * way.x + way.y * way.y);
    if (!own || length < 0.1f || own->getPhysical()->isInAir() || own->getPhysical()->isInWater() || bot->getPlayer()->isClimbingLadder()
        || bot->getBotNavigation()->isCommitted() || bot->getBotNavigation()->takesLadder())
        return false;
    const std::map<unsigned int, Feet>::const_iterator it = feetOf.find(bot->getBotId());
    if (it != feetOf.end() && now() - it->second.at < 0.1)
        return false;                       // WalkAsTold has seen to it: by the mesh, or with a look ahead
    return dropsAhead(own, standsAt(own), way.x / length, way.y / length, isCliff);
}

const char* feetSay(Bot* bot)
{
    const std::map<unsigned int, Feet>::const_iterator it = feetOf.find(bot->getBotId());
    return it != feetOf.end() && now() - it->second.at < 2.0 ? it->second.how : "";
}

int WalkAsTold::update(Vec2& point, bool& reached, bool& stop, float slice)
{
    reached = false;                        // the statement never ends by itself
    m_how = "";
    const int answer = goes(point, stop, slice);
    if (stop || !*m_how)
        return answer;
    Information* const own = selfOf(m_who);
    Feet& feet = feetOf[m_who->getBotId()];
    if (own && !own->getPhysical()->isInAir())      // what he did before he fell
    {
        feet.how = m_how;
        feet.at = now();
    }
    // Straight on without the mesh, not over an edge: beside it, or he waits for a way. By the mesh too he may have been pushed off it, or have run
    // past a corner: not over a cliff that lies before the next one.
    const bool blind = now() - m_refused < 0.7, meant = m_who->getBotNavigation()->isCommitted();
    if (own && !meant && !own->getPhysical()->isInAir() && !own->getPhysical()->isInWater())
    {
        const Vec3 at = standsAt(own);
        const float x = point.x - at.x, z = point.y - at.z, metres = std::max(std::sqrt(x * x + z * z), 0.01f);
        static const float turns[] = {0.0f, 0.7f, -0.7f, 1.4f, -1.4f};
        for (int i = 0; i < 5; ++i)
        {
            const float c = std::cos(turns[i]), s = std::sin(turns[i]), wayX = (x * c - z * s) / metres, wayZ = (x * s + z * c) / metres;
            if (dropsAhead(own, at, wayX, wayZ, blind ? isDrop : isCliff, blind || i > 0 ? 100.0f : metres + 0.3f))
                continue;
            m_edge = i == 0 ? -1.0 : m_edge;
            if (i > 0)
            {
                point.x = at.x + wayX * 3.0f;
                point.y = at.z + wayZ * 3.0f;
            }
            return answer;
        }
        // There for good he is of no use either: after some seconds he takes it.
        if (m_edge < 0.0 || now() - m_edge > 12.0)
            m_edge = now();
        stop = !blind || now() - m_edge < 6.0;
    }
    return answer;
}

int WalkAsTold::goes(Vec2& point, bool& stop, float slice)
{
    stop = true;
    Information* const own = selfOf(m_who);
    Vec3 to = {0.0f, 0.0f, 0.0f};
    if (m_who->getBotNavigation()->keepsCourse(point))      // off a roof, docs/navmesh.md
    {
        stop = false;
        m_how = "off a roof as he meant to";
        return 1;
    }
    if (!own || !own->getMobile() || !walksTo(m_who, to))
        return 1;
    const Vec3 at = standsAt(own);
    const float left = flat(at, to);
    if ((left < kThere && metresTo(at, to) < 1.5f) || m_who->getBotNavigation()->isTrapped())
        return 1;
    point.x = to.x;
    point.y = to.z;
    stop = false;
    FootNavigator feet(own);
    Vec3 end = at;
    const double time = now();
    m_how = "the last steps";
    if (left < 3.0f && feet.straight(at, to, end))
        return 1;
    m_how = "straight on, no way known";
    if (time - m_refused < 0.7)
        return 1;
    getCoordinate() = to;
    bool there = false, waits = false;
    Vec2 next = point;
    if (!BAPAMoveToFinding::update(next, there, waits, slice))
    {
        m_refused = time;                   // no way known: straight on; the brain sees whether he gets anywhere
        return 1;
    }
    m_how = "his way";
    if (m_who->getBotNavigation()->isCommitted())       // docs/navmesh.md
    {
        m_how = "a ladder or a leap";
        point = next;
        stop = waits;
        return 1;
    }
    if (there)
        return 1;
    // His feet leave the ground for an instant on every bump of a slope. The shipped statement lets go of every key
    // there, and he slides back as much as he climbed: he holds them instead. Nor does it look for a path: who has come
    // down on something that keeps his feet off the ground would wait there for good.
    if (waits && own->getPhysical()->isInAir() && !own->getPhysical()->isInWater())
    {
        const bool walked = m_way.x != 0.0f || m_way.y != 0.0f;
        point.x = walked ? at.x + m_way.x * 4.0f : to.x;
        point.y = walked ? at.z + m_way.y * 4.0f : to.z;
        // docs/navmesh.md: the head of some stairs lifts him too, and straight on there is a wall.
        std::vector<Vec3> path;
        if (MeshNavigator::serves() && flat(m_who->getBotNavigation()->getGoal(), to) < 0.1f)
            m_who->getBotNavigation()->pathAhead(path);
        for (std::size_t i = 0; i < path.size(); ++i)
            if (flat(at, path[i]) > 0.5f || i + 1 == path.size())
            {
                vec3ToVec2XZ(path[i], point);
                break;
            }
        return 1;
    }
    const Vec3 point3 = {next.x, at.y, next.y};
    const bool barrage = waits && shelledThere(at, point3, m_who->getSide());
    // Shipped defect: after a retrace updatePath answers with the first point of the path it has just emptied.
    waits = waits || !m_who->getBotNavigation()->hasPath();
    if (!waits)
    {
        point = next;
        const float metres = std::sqrt((next.x - at.x) * (next.x - at.x) + (next.y - at.z) * (next.y - at.z));
        if (metres > 0.1f)
        {
            m_way.x = (next.x - at.x) / metres;
            m_way.y = (next.y - at.z) / metres;
        }
        return 1;
    }
    // The search is under way, or a barrage lies ahead. He sets out straight towards it when that is free for a few
    // steps, or goes on as he went as long as that does not take him away from it.
    const Vec2 there_ = {(to.x - at.x) / left, (to.z - at.z) / left};
    const Vec2 ways[2] = {there_, m_way};
    const int count = m_way.x * there_.x + m_way.y * there_.y > 0.25f ? 2 : 1;
    for (int i = 0; i < count; ++i)
    {
        const Vec3 ahead = {at.x + ways[i].x * 4.0f, at.y, at.z + ways[i].y * 4.0f};
        if (shelledThere(at, ahead, m_who->getSide()) || !feet.straight(at, ahead, end))
            continue;
        point.x = ahead.x;
        point.y = ahead.z;
        m_how = "straight on for now";
        return 1;
    }
    if (barrage)
        shelledAhead(m_who);
    stop = true;
    return 1;
}

WalkAsTold* walkAsTold(Bot* bot, int patternId)
{
    Information* const own = selfOf(bot);
    return checkPointer(new WalkAsTold(bot, standsAt(own), own->getMobile()->getMaxSpeed(),
                                       own->getControlInfo()->getDriveControls(), patternId));
}

namespace {

class KeepGun : public BAPAction
{
public:
    explicit KeepGun(int patternId) : m_key(io::PINone)
    {
        m_patternId = patternId;
        m_controls = 0;
    }
    virtual bool execute(Bot* bot, bool& ok, bool& failed)
    {
        ok = true;
        failed = false;
        io::PlayerInput* const input = bot->getInput();
        const int wanted = gunToHold(bot);
        Information* const own = selfOf(bot);
        WeaponInfo* const weapon =
            wanted < 0 || !own ? 0 : WeaponInfoManager::m_instance->getInformation(own->getArmament()->getWeapon(wanted));
        const int key = weapon ? weapon->getWeaponActivate() : static_cast<int>(io::PINone);
        if (m_key != key && m_key != static_cast<int>(io::PINone))
            input->setInput(static_cast<io::PlayerInputMap>(m_key), 0.0f);
        if (key != static_cast<int>(io::PINone))
        {
            input->setInput(io::PIFire, 0.0f);
            input->setInput(io::PIAltFire, 0.0f);
            input->setInput(static_cast<io::PlayerInputMap>(key), 1.0f);
        }
        m_key = key;
        return true;
    }
    virtual BAPStatementType getId() const { return BAPSTChangeWeapon; }
    virtual bool hasDefault() { return true; }

private:
    int m_key;
};

class UseTools : public BAPAction
{
public:
    explicit UseTools(int patternId) : m_works(false)
    {
        m_patternId = patternId;
        m_controls = 0;
    }
    virtual bool execute(Bot* bot, bool& ok, bool& failed)
    {
        ok = true;
        failed = false;
        const bool works = isWorking(bot);
        if (works)
            useTool(bot);
        else if (m_works)
        {
            bot->getInput()->setInput(io::PIFire, 0.0f);
            bot->getInput()->setInput(io::PIAltFire, 0.0f);
        }
        m_works = works;
        if (!works)
            pullsTrigger(bot);
        return true;
    }
    virtual BAPStatementType getId() const { return BAPSTChangeWeapon; }
    virtual bool hasDefault() { return true; }

private:
    bool m_works;
};

} // namespace

BAPStatement* keepGun(int patternId) { return checkPointer(new KeepGun(patternId)); }
BAPStatement* useTools(int patternId) { return checkPointer(new UseTools(patternId)); }

BotScript* lookAsTold(Bot* bot)
{
    Information* const own = selfOf(bot);
    IPIControlInfo* const control = own ? own->getControlInfo() : 0;
    if (!control)
        return 0;
    BAPCombinerParallel* const both = checkPointer(new BAPCombinerParallel(kLookPattern, -1, false));
    both->addStatement(checkPointer(new LookAsTold(bot, checkPointer(new BAPConFalse()), control->getLookControls())));
    both->addStatement(checkPointer(new BAPAMergeSoldierInputs(kLookPattern)));
    return both;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
