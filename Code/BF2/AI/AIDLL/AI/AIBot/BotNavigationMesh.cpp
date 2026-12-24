// [CHOSEN, not recovered] docs/navmesh.md. A soldier on his way over the navigation mesh: what BotNavigation does for him in
// place of the shipped searches. His way fills the same points, so whoever reads them sees no difference. At the wheel it is
// BotNavigationRoad.cpp.

#include "BotNavigation.h"

#include <algorithm>
#include <cmath>

#include "BotMain.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIPathFinding/NavMesh/QuadTree.h"
#include "../Brain/BrainSettings.h"
#include "../Brain/RopeBrain.h"
#include "../Brain/BrainWorld.h"
#include "../Brain/SoldierBrain.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/InformationManager.h"
#include "../Navmesh/NavmeshPilot.h"
#include "../Navmesh/NavmeshSystem.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kDirect = 60.0f;            // metres a straight line is tried over before anything is searched
const float kRoom = 1.5f;               // metres before a corner at which he may cut it
const double kLook = 0.3;               // seconds between two looks whether he is still on his way
const double kMount = 4.0;              // seconds he tries to get onto a ladder
const double kEyes = 12.0;              // seconds he waits at it for his eyes
const float kLooksDown = 0.573f;        // the sine of the engine's ladder-down-angle-limit, 35 degrees
const double kTrapped = 20.0;           // seconds in a trap before he starts again
const double kTurns = 2.0, kRuns = 3.0; // seconds he turns to where he jumps, at most, and runs before he gives it up
const double kFalls = 6.0;              // seconds from there until he is down, or under his parachute
const double kShut = 30.0;              // how long a refused way counts for that: longer, or who asks seldom never gets there
const double kRefused = 3.0;            // seconds a refused search of the shipped kind holds

double gameTime() { return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime(); }

float aside(const Vec3& a, const Vec3& b)
{
    return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
}

bool isLow(dtPolyRef polygon)
{
    unsigned char area = AreaStand;
    return !dtStatusFailed(NavmeshSystem::instance().store(BodySoldier).mesh()->getPolyArea(polygon, &area)) && area == AreaCrouch;
}

bool isHung(const WayPoint& point) { return point.crossing == CrossRope || point.crossing == CrossZipline; }
bool isWalked(const WayPoint& point) { return point.crossing != CrossLadder && point.crossing != CrossLeap && !isHung(point); }

Vec3 forwardOf(Bot* bot)                // of his eyes
{
    const float* const m = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    const Vec3 forward = {m[8], m[9], m[10]};
    return forward;
}

} // namespace

int BotNavigation::meshBody() const
{
    const NavmeshSystem& mesh = NavmeshSystem::instance();
    if (!mesh.isAdvanced() || !mesh.isReady())
        return -1;
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    if (!own || !own->getMobile() || !own->getUnit())
        return -1;
    if (!own->isOfType(ITSoldier))
        return roadBody(own);
    return brain::leads(m_bot) ? BodySoldier : -1;          // nobody else looks along a ladder
}

bool BotNavigation::meshTrace(const Vec3& to, Vec3& end) const
{
    const NavmeshWays& ways = NavmeshSystem::instance().ways(std::max(0, meshBody()));
    end = brain::standsAt(informationManager->getInformation(m_bot->getCurrentEquipment()));
    NavmeshSpot here, there;
    if (!ways.under(end, here))
        return false;
    const bool all = ways.straight(here, to, true, there);
    end = there.at;
    return all;
}

void BotNavigation::leaveMesh()
{
    if (m_mesh.asked)
        NavmeshSystem::instance().ways(m_body).forget(m_bot->getBotId());
    if (m_byMesh && m_body != BodySoldier)
    {
        NavmeshSystem::instance().ways(m_body).forgetDrive(m_bot->getBotId());
        m_road = Road();
    }
    m_byMesh = false;
    m_body = BodySoldier;
    m_mesh = MeshWay();
}

bool BotNavigation::askMesh(const Vec3& to, float arriveDistance)
{
    const int body = meshBody();
    if (body != BodySoldier)
        return askRoad(body, to, arriveDistance);
    if (m_byMesh && m_body == BodySoldier && m_flag193 && std::fabs(to.x - m_goal.x) + std::fabs(to.y - m_goal.y) + std::fabs(to.z - m_goal.z) < 1e-5f)
        return true;
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    if (aside(to, m_goal) > 0.01f || std::fabs(to.y - m_goal.y) > 0.01f)
        clearProgress();
    reset();
    m_pathfinding = IAIPathfinding::instance;               // for who looks to his sides
    m_mapIndex = own->getMobile()->getVehicleNumber();
    m_equipmentType = own->getUnit()->getEquipmentType();
    m_updateSpaceLeftAndRight = true;
    m_useClusterSearch = m_polygonSearchPending = false;
    m_byMesh = m_flag193 = true;
    m_flag192 = false;
    m_goal = m_mesh.to = to;
    if (m_climb.on)
        m_climb = Climb();                                  // he is down from it
    const Vec3 at = brain::standsAt(own);
    NavmeshWays& ways = NavmeshSystem::instance().ways();
    NavmeshSpot here, end;
    bool dear = false;
    if (aside(at, to) < kDirect && ways.under(at, here) && ways.straight(here, to, true, end, &dear) && !dear)
    {
        const WayPoint there = {{to.x, end.at.y, to.z}, kWorldFrame, CrossWalk, PostureStand, -1};
        takeWay(std::vector<WayPoint>(1, there));
        return true;
    }
    askAgain(at);
    return true;
}

// He goes on by what he has until there is an answer.
void BotNavigation::askAgain(const Vec3& at)
{
    NavmeshWays& ways = NavmeshSystem::instance().ways(m_body);
    std::vector<WayPoint> way;
    ways.forget(m_bot->getBotId());
    ways.ask(m_bot->getBotId(), at, m_mesh.to, way);
    m_mesh.asked = true;
    m_mesh.lost = 0.0;
}

bool BotNavigation::findsAnew(const Vec3& at, const Vec3& next)
{
    if (!m_byMesh || !m_flag193 || m_currentPoint >= m_mesh.points.size() || aside(m_mesh.points[m_currentPoint].at, next) > 0.5f)
        return false;
    const double time = gameTime();
    if (m_mesh.asked)
        return true;
    if (time - m_mesh.renewed < 1.0 && time >= m_mesh.renewed)
        return false;
    m_mesh.renewed = time;
    askAgain(at);
    return true;
}

void BotNavigation::takeWay(const std::vector<WayPoint>& way)
{
    const std::size_t first = way.size() > 1 ? 1 : 0;       // where he was when he asked
    m_mesh.points.assign(way.begin() + first, way.end());
    m_mesh.asked = false;
    m_mesh.lost = 0.0;
    m_mesh.version = NavmeshSystem::instance().version();
    m_navigationPoints.assign(m_mesh.points.size(), NavigationPoint());
    for (std::size_t i = 0; i < m_mesh.points.size(); ++i)
        m_navigationPoints[i].m_position = m_navigationPoints[i].edgePoint1 = m_navigationPoints[i].m_pointC = m_mesh.points[i].at;
    m_currentPoint = 0;
    m_int56 = 2;
}

// The points he walks to, one after the other: a ladder ends them, or the edge of a roof.
unsigned int BotNavigation::walkedUntil() const
{
    const unsigned int count = static_cast<unsigned int>(m_navigationPoints.size());
    unsigned int i = m_byMesh ? m_currentPoint : count;
    while (i < count && isWalked(m_mesh.points[i]))
        ++i;
    return i;
}

// Past the corners he has reached, and those he need not go round any more.
void BotNavigation::passCorners(const Vec3& at, bool on, const NavmeshSpot& here)
{
    const NavmeshWays& ways = NavmeshSystem::instance().ways();
    const std::vector<WayPoint>& points = m_mesh.points;
    NavmeshSpot end;
    bool dear = false;
    while (m_currentPoint + 1 < points.size() && isWalked(points[m_currentPoint]))
    {
        const WayPoint &corner = points[m_currentPoint], &next = points[m_currentPoint + 1];
        const float away = aside(at, corner.at);
        const float near = !isWalked(next) ? 0.35f : next.crossing == CrossWalk ? 0.2f : 0.5f;
        const bool afloat = corner.crossing == CrossSwim && next.crossing == CrossSwim;     // he turns in wide bends
        const bool there = away < (afloat ? 0.6f : near) && std::fabs(at.y - corner.at.y) < 1.2f;
        const bool cuts = !there && on && away < kRoom && corner.crossing == CrossWalk && next.crossing == CrossWalk
                          && ways.straight(here, next.at, next.posture == PostureStand, end, &dear) && !dear;
        if (!there && !cuts)
            return;
        ++m_currentPoint;
    }
}

// Every now and then: he may have gone round something, or have been pushed, and the mesh may have changed.
void BotNavigation::lookAlong(const Vec3& at, bool on, const NavmeshSpot& here, double time)
{
    const NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshWays& ways = NavmeshSystem::instance().ways();
    const std::vector<WayPoint>& points = m_mesh.points;
    if (time < m_mesh.looked && time > m_mesh.looked - 1.0)
        return;
    m_mesh.looked = time + kLook;
    const unsigned int until = walkedUntil();
    NavmeshSpot from, end;
    if (m_mesh.version != mesh.version())
    {
        m_mesh.version = mesh.version();
        float metres = 0.0f;
        bool cut = false;
        for (unsigned int i = m_currentPoint + 1; i < until && metres < 80.0f && !cut; ++i)
        {
            metres += aside(points[i - 1].at, points[i].at);
            cut = points[i].crossing == CrossWalk
                  && (!ways.under(points[i - 1].at, from) || !ways.straight(from, points[i].at, false, end));
        }
        if (cut && !m_mesh.asked)
            askAgain(at);
    }
    bool sees = m_currentPoint >= until || points[m_currentPoint].crossing != CrossWalk, upright = true;
    unsigned int furthest = m_currentPoint;
    float metres = 0.0f;
    for (unsigned int i = m_currentPoint; on && i < until && i < m_currentPoint + 5 && metres < 25.0f; ++i)
    {
        if (points[i].crossing != CrossWalk)
            break;
        upright = upright && points[i].posture == PostureStand;
        bool dear = false;
        if (ways.straight(here, points[i].at, upright, end, &dear))
        {
            furthest = dear ? furthest : i;
            sees = true;
        }
        if (i + 1 < until)
            metres += aside(points[i].at, points[i + 1].at);
    }
    m_currentPoint = furthest;
    if (sees)
        m_mesh.lost = 0.0;
    else if (m_mesh.lost == 0.0 || time < m_mesh.lost)
        m_mesh.lost = time;
    else if (time - m_mesh.lost > (on ? 0.6 : 3.0) && !m_mesh.asked)        // off it the search is long, and he is slow
        askAgain(at);
}

bool BotNavigation::followMesh(Vec2& point, bool& arrived, bool& direct)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const double time = gameTime();
    m_double244 = time;
    if (m_double168 == -666.0)
        m_double168 = time;                 // the shipped jump of who does not get on: the brain sees to that
    arrived = direct = false;
    if (!m_flag193 || !mesh.isReady())
        return false;
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    const Vec3 at = brain::standsAt(own);
    if (m_mesh.asked)
    {
        std::vector<WayPoint> way;
        const NavmeshWays::Answer answer = mesh.ways().ask(m_bot->getBotId(), at, m_mesh.to, way);
        if (answer == NavmeshWays::Found)
        {
            // docs/bot-soldiers.md: a rope of theirs that nobody of his side has seen is no way for him.
            for (std::size_t i = 1; i < way.size(); ++i)
                if (isHung(way[i]) && !brain::knowsRope(m_bot, way[i - 1].at, way[i].at))
                {
                    if (mesh.ways().shun(m_bot->getBotId(), way[i - 1].at, 45.0))
                    {
                        askAgain(at);
                        return true;
                    }
                    m_mesh.asked = false;
                    return giveUp();
                }
            takeWay(way);
        }
        else if (answer == NavmeshWays::None)
        {
            m_mesh.asked = false;
            m_trap.refused = time;
            mesh.noWay(m_bot->getBotId(), at, m_mesh.to);
            return giveUp();
        }
    }
    if (m_navigationPoints.empty())
    {
        direct = true;
        return true;
    }
    if (m_climb.on && !getOff(at) && !m_mesh.asked)
        askAgain(at);
    NavmeshSpot here;
    const bool on = mesh.ways().under(at, here);
    passCorners(at, on, here);
    lookAlong(at, on, here, time);
    const WayPoint next = m_mesh.points[m_currentPoint];
    if (next.crossing == CrossLadder && next.by >= 0)
        return mount(at, next, point, direct, time);
    if (next.crossing == CrossLeap)
        return leap(at, next, point, direct, time);
    if (isHung(next))
    {
        // To where it hangs; there his hands take over, and what he does next starts from where they have brought him.
        const Vec3 begins = m_currentPoint ? m_mesh.points[m_currentPoint - 1].at : at;
        brain::comesToRope(m_bot, begins, next.at, next.crossing == CrossZipline);
        point.x = begins.x;
        point.y = begins.z;
        return true;
    }
    const bool last = m_currentPoint + 1 == m_mesh.points.size();
    const float away = aside(at, next.at);
    m_sentinel188 = away;
    for (std::size_t i = m_currentPoint + 1; i < m_mesh.points.size(); ++i)
        m_sentinel188 += aside(m_mesh.points[i - 1].at, m_mesh.points[i].at);
    if (last && away < 0.5f && std::fabs(at.y - next.at.y) < 1.5f)
    {
        m_double244 = 0.0;
        m_sentinel188 = 1.0e8f;
        clearProgress();
        arrived = true;
    }
    // He is down before the roof comes down.
    m_mesh.pose = next.posture == PostureProne ? SPLying : on && isLow(here.polygon) ? SPCrouching : -1;
    const bool low = next.posture == PostureCrouch || (!last && m_mesh.points[m_currentPoint + 1].posture == PostureCrouch);
    if (m_mesh.pose < 0 && low && away > 0.01f)
    {
        const float ahead = std::min(away, 0.4f + 0.45f * static_cast<float>(own->getMobile()->getSpeedMagnitude()));
        const float share = ahead / away;
        const Vec3 there = {at.x + (next.at.x - at.x) * share, at.y + (next.at.y - at.y) * share, at.z + (next.at.z - at.z) * share};
        NavmeshSpot spot;
        if (ahead == away || (mesh.ways().under(there, spot) && isLow(spot.polygon)))
            m_mesh.pose = SPCrouching;
    }
    vec3ToVec2XZ(next.at, point);
    return true;
}

bool BotNavigation::giveUp()
{
    m_navigationPoints.resize(0);
    m_mesh.points.clear();
    m_currentPoint = 0;
    m_int56 = 0;
    m_flag193 = false;
    return false;
}

void BotNavigation::noWayOut()
{
    m_trap.refused = gameTime();
}

bool BotNavigation::isTrapped()
{
    const double time = gameTime();
    Information* const own = meshBody() == BodySoldier ? informationManager->getInformation(m_bot->getCurrentEquipment()) : 0;
    if (!own || m_bot->getPlayer()->isParachuting())
    {
        m_trap = Trap();
        return false;
    }
    const Vec3 at = brain::standsAt(own);
    if (time - m_trap.looked > 2.0 || time < m_trap.looked || aside(at, m_trap.at) > 4.0f)
    {
        // Who holds a roof with his squad leader finds his ways there: it is no trap to him.
        const bool shut = time >= m_trap.refused && time - m_trap.refused < kShut && NavmeshSystem::instance().isTrap(at);
        m_trap.looked = time;
        m_trap.at = at;
        if (!shut || m_trap.since > time)
            m_trap.since = 0.0;
        else if (m_trap.since == 0.0)
            m_trap.since = time;
    }
    return m_trap.since > 0.0 && time - m_trap.since > kTrapped;
}

// ---- off a roof. His parachute opens by itself once he falls at 10 m/s (BotMain::planExecution presses the key), 2.8 m wide on
// either side of him, and carries him where he looks: he turns first, and he must run, or he falls along the wall and it never opens.

bool BotNavigation::leap(const Vec3& at, const WayPoint& next, Vec2& point, bool& direct, double time)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    if (!m_leap.on || aside(m_leap.to, next.at) > 0.5f)
    {
        const Vec3& start = m_currentPoint ? m_mesh.points[m_currentPoint - 1].at : at;     // he asked from there
        const float away = std::max(aside(at, next.at), 0.01f);
        dropLeap();
        NavmeshSpot here;
        if (aside(at, start) > 2.0f || std::fabs(at.y - start.y) > 1.5f || !mesh.ways().under(at, here))
        {
            if (!m_mesh.asked)
                askAgain(at);                               // he is not there any more
            direct = true;
            return true;
        }
        m_leap.on = true;
        m_leap.came = time;
        m_leap.zone = mesh.store(BodySoldier).zoneOf(here.polygon);
        m_leap.from = at;
        m_leap.to = next.at;
        m_leap.along.x = (next.at.x - at.x) / away;
        m_leap.along.z = (next.at.z - at.z) / away;
    }
    m_leap.asked = time;
    const Vec3 eyes = forwardOf(m_bot);
    const float level = std::sqrt(eyes.x * eyes.x + eyes.z * eyes.z);
    if (!m_leap.runs && (eyes.x * m_leap.along.x + eyes.z * m_leap.along.z > 0.97f * level || time - m_leap.came > kTurns))
    {
        m_leap.runs = true;
        m_leap.ran = time;
    }
    direct = !m_leap.runs;
    point.x = at.x + m_leap.along.x * 8.0f;
    point.y = at.z + m_leap.along.z * 8.0f;
    if (!m_leap.runs)
        return true;
    if (time - m_leap.ran > kRuns)
    {
        mesh.leaps(m_leap.from, m_leap.to, false);
        dropLeap();
        return giveUp();
    }
    // Over the wall around it: highest when he is right above it, 0.4 s after he has jumped. Over whatever else holds him, too.
    float metres = 0.0f;
    const float speed = static_cast<float>(informationManager->getInformation(m_bot->getCurrentEquipment())->getMobile()->getSpeedMagnitude());
    if (!m_leap.air && time - m_leap.jumped > 1.0
        && ((speed < 1.0f && time - std::max(m_leap.ran, m_leap.jumped + 0.5) > 0.7)
            || (mesh.leapsOver(at, m_leap.along, metres) > 0.0f && metres + 0.45f < 0.47f * speed)))
        m_leap.jumped = time;
    holdJump(time - m_leap.jumped < 0.3);
    return true;
}

// The key as well: checkProgress() lets go of it a second later only.
void BotNavigation::dropLeap()
{
    if (m_leap.on && gameTime() - m_leap.jumped < 1.0)
        holdJump(false);
    m_leap = Leap();
}

// Nobody asks for his way while he is in the air (BAPAMoveToFinding::update). Down without the parachute he looks for it anew.
// Under it he sits in a vehicle of its own, which nobody steers: it goes on the way he looked. Where that lands him
// BotMain::updateBotVehicle has him begin again by itself.
void BotNavigation::watchLeap()
{
    if (!m_leap.on)
        return;
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const double time = gameTime();
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    if (!mesh.isReady() || !own || !own->isOfType(ITSoldier) || !own->getPhysical() || m_bot->getPlayer()->isParachuting()
        || time - m_leap.asked > 0.5 || time < m_leap.asked)
    {
        dropLeap();                                         // he hangs under it, he is dead, or about something else
        return;
    }
    if (!m_leap.runs)
        return;
    const Vec3 at = brain::standsAt(own);
    IPIPhysical* const body = own->getPhysical();
    m_leap.air = body->isInAir() && !body->isInWater();
    if (m_leap.air)
    {
        m_leap.asked = time;
        holdJump(time - m_leap.jumped < 0.3);
    }
    const bool late = time - m_leap.ran > kFalls;           // something keeps his feet off the ground
    if (!m_leap.off)
    {
        // A sloping roof leads down as well; and above and below may be one zone, where some other way leads up again.
        NavmeshSpot here;
        m_leap.off = m_leap.from.y - at.y > 0.5f
                     && (at.y < 0.5f * (m_leap.from.y + m_leap.to.y)
                         || !(mesh.ways().under(at, here) && mesh.store(BodySoldier).zoneOf(here.polygon) == m_leap.zone));
        if (!m_leap.off && !late)
            return;
        mesh.leaps(m_leap.from, m_leap.to, m_leap.off);
    }
    if (m_leap.air && !late)
        return;
    dropLeap();
    if (!m_byMesh || !m_flag193 || m_body != BodySoldier)
        return;
    m_navigationPoints.resize(0);
    m_mesh.points.clear();
    m_currentPoint = 0;
    askAgain(at);
}

bool BotNavigation::keepsCourse(Vec2& point) const
{
    if (!takesLeap() || !m_leap.air)
        return false;
    const Vec3 at = brain::standsAt(informationManager->getInformation(m_bot->getCurrentEquipment()));
    point.x = at.x + m_leap.along.x * 8.0f;
    point.y = at.z + m_leap.along.z * 8.0f;
    return true;
}

bool BotNavigation::takesLeap() const
{
    const double since = gameTime() - m_leap.asked;
    return m_leap.on && since < 0.3 && since >= 0.0;
}

// ---- vehicles, which still go by the shipped searches. One that finds no way has gone through every cluster of the level, and
// who is refused asks again on the next frame: half a dozen tanks sent to the other side of the sea took a third of the AI's time.

std::vector<BotNavigation::Refusal> BotNavigation::s_refusals;

BotNavigation::Refusal BotNavigation::searched() const
{
    const Refusal none = {-1, -1, -1, -1, -1, -1000.0};
    QuadTree* const tree = m_pathfinding ? static_cast<QuadTree*>(m_pathfinding->getQuadTree(m_mapIndex, static_cast<unsigned int>(m_startIsland))) : 0;
    if (!tree || m_startPolygon < 0 || m_goalPolygon < 0)
        return none;
    const Refusal search = {m_mapIndex, m_startIsland, tree->getPolygon(static_cast<unsigned int>(m_startPolygon))->cluster,
                            tree->getPolygon(static_cast<unsigned int>(m_goalPolygon))->cluster, m_equipmentType, gameTime()};
    return search;
}

bool BotNavigation::wasRefused() const
{
    if (!NavmeshSystem::instance().isAdvanced() || !brain::advanced(brain::LayerBot))
        return false;
    const Refusal search = searched();
    for (std::size_t i = 0; i < s_refusals.size() && search.map >= 0; ++i)
    {
        const Refusal& old = s_refusals[i];
        if (old.from == search.from && old.to == search.to && old.map == search.map && old.island == search.island
            && old.unit == search.unit && search.time >= old.time && search.time - old.time < kRefused)
            return true;
    }
    return false;
}

void BotNavigation::rememberRefusal() const
{
    if (!NavmeshSystem::instance().isAdvanced() || !brain::advanced(brain::LayerBot))
        return;
    const Refusal search = searched();
    if (search.map < 0)
        return;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < s_refusals.size(); ++i)
        if (search.time >= s_refusals[i].time && search.time - s_refusals[i].time < kRefused)
            s_refusals[kept++] = s_refusals[i];
    s_refusals.resize(kept, search);
    s_refusals.push_back(search);
}

int BotNavigation::poseOnWay() const
{
    if (!m_byMesh || gameTime() - m_double244 > 0.5)
        return -1;
    return isCommitted() ? static_cast<int>(SPStanding) : m_mesh.pose;
}

// ---- ladders. The engine takes onto one who touches it, faces it, and looks up; at its head, down by 35 degrees or more.

// He has been on one. Is he where his way goes on?
bool BotNavigation::getOff(const Vec3& at)
{
    m_climb = Climb();
    const WayPoint& landing = m_mesh.points[m_currentPoint];
    if (landing.crossing != CrossLadder || landing.by < 0)
        return false;
    const NavmeshLadder& ladder = NavmeshSystem::instance().scene().level.ladders[landing.by];
    const bool high = landing.at.y > 0.5f * (ladder.foot.y + ladder.top.y);
    if (aside(at, landing.at) > 1.5f || std::fabs(at.y - landing.at.y) > std::fabs(at.y - (high ? ladder.foot.y : ladder.top.y)))
        return false;
    if (m_currentPoint + 1 < m_mesh.points.size())
        ++m_currentPoint;
    else
        m_mesh.points[m_currentPoint].crossing = CrossWalk;
    return true;
}

bool BotNavigation::mount(const Vec3& at, const WayPoint& next, Vec2& point, bool& direct, double time)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshLadder& ladder = mesh.scene().level.ladders[next.by];
    if (m_climb.ladder != next.by || m_climb.on || time - m_climb.asked > 1.0 || time < m_climb.asked)
    {
        m_climb = Climb();
        m_climb.ladder = next.by;
        m_climb.up = next.at.y > at.y;
        m_climb.came = m_climb.began = m_climb.looked = time;
        m_climb.from = at;
    }
    m_climb.asked = time;
    const float sign = m_climb.up ? 1.0f : -1.0f;
    const Vec3& axis = m_climb.up ? ladder.foot : ladder.top;
    m_climb.along.x = ladder.facing.x * sign;
    m_climb.along.y = 0.0f;
    m_climb.along.z = ladder.facing.z * sign;
    const Vec3 eyes = forwardOf(m_bot);
    const float level = std::sqrt(eyes.x * eyes.x + eyes.z * eyes.z);
    const bool faces = eyes.x * m_climb.along.x + eyes.z * m_climb.along.z > 0.9f * level;
    const bool minds = time - m_climb.looked < 0.4;         // else his eyes are on something else, an enemy above him: he waits for them
    const bool aims = minds && faces && level > 0.01f && (m_climb.up ? eyes.y > 0.05f : eyes.y < -kLooksDown - 0.07f);
    if (!minds)
        m_climb.began = time;
    const double spent = time - m_climb.began;
    const bool vain = spent > kMount || std::fabs(at.y - m_climb.from.y) > 1.5f;
    if (vain || time - m_climb.came > kEyes)
    {
        if (vain)                                           // else it is not the ladder's fault
            mesh.climbs(next.by, m_climb.up, false);
        m_climb = Climb();
        return giveUp();
    }
    // Who swims goes where he looks, and always: straight at it. BAPAMergeSoldierInputs lifts his eyes.
    direct = !aims && !brain::swims(informationManager->getInformation(m_bot->getCurrentEquipment()));
    // Into it: the rungs are up to a metre behind the line he climbs. Once he has stood there for nothing, a step back first.
    const bool back = spent > 0.4 * kMount && spent < 0.55 * kMount;
    point.x = back ? m_climb.from.x : axis.x + m_climb.along.x * 1.5f;
    point.y = back ? m_climb.from.z : axis.z + m_climb.along.z * 1.5f;
    return true;
}

bool BotNavigation::takesLadder() const
{
    const double since = gameTime() - m_climb.asked;
    return m_climb.ladder >= 0 && !m_climb.on && since < 0.3 && since >= 0.0;
}

bool BotNavigation::nearsCrossing() const
{
    const std::size_t next = walkedUntil();
    if (!m_byMesh || !NavmeshSystem::instance().isReady() || next >= m_mesh.points.size() || next > m_currentPoint + 1)
        return false;
    const Vec3 at = brain::standsAt(informationManager->getInformation(m_bot->getCurrentEquipment()));
    Vec3 end = next ? m_mesh.points[next - 1].at : at;
    if (m_mesh.points[next].by >= 0)
    {
        const NavmeshLadder& ladder = NavmeshSystem::instance().scene().level.ladders[m_mesh.points[next].by];
        end = m_mesh.points[next].at.y > at.y ? ladder.foot : ladder.top;
    }
    return aside(at, end) < 2.5f && std::fabs(at.y - end.y) < 2.5f;
}

bool BotNavigation::looksAlongWay(Vec3& direction)
{
    if (takesLeap())
    {
        direction = m_leap.along;
        return true;
    }
    if (!takesLadder())
        return false;
    m_climb.looked = gameTime();
    direction = m_climb.along;
    direction.y = m_climb.up ? 0.35f : -1.6f;
    return true;
}

bool BotNavigation::climbs()
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    IAIObject* const holds = m_bot->getPlayer()->getCurrentVehicle();
    if (!holds || !mesh.isAdvanced() || !mesh.isReady() || !brain::leads(m_bot))
        return false;
    const double time = gameTime();
    const Vec3 at = holds->getPosition();
    if (!m_climb.on || time - m_climb.asked > 1.0 || time < m_climb.asked)
    {
        const bool meant = m_climb.ladder >= 0 && !m_climb.on && time - m_climb.asked < 1.0 && time >= m_climb.asked;
        if (!meant)
        {
            // He only brushed against it. From its foot he gets off again, from further up he climbs to its top.
            m_climb = Climb();
            const std::vector<NavmeshLadder>& ladders = mesh.scene().level.ladders;
            for (std::size_t i = 0; i < ladders.size(); ++i)
                if (aside(ladders[i].foot, at) < 1.0f && at.y > ladders[i].foot.y - 1.0f && at.y < ladders[i].top.y + 1.0f)
                    m_climb.up = at.y > ladders[i].foot.y + 2.5f;
        }
        m_climb.on = true;
        m_climb.began = time;
        m_climb.from = at;
        mesh.climbs(meant ? m_climb.ladder : -1, m_climb.up, true);
    }
    m_climb.asked = time;
    if (std::fabs(at.y - m_climb.from.y) > 0.2f)
    {
        m_climb.from = at;
        m_climb.began = time;
    }
    const double held = time - m_climb.began;       // someone stands where he wants to get off
    if (held > 6.0)
    {
        m_climb.up = !m_climb.up;
        m_climb.began = time;
    }
    // Forwards is up or down by where he looks. Near the turn the engine may see it the other way round: at its head he would be off again.
    const float down = -forwardOf(m_bot).y;
    const bool turns = std::fabs(down - kLooksDown) < 0.12f;
    io::PlayerInput* const input = m_bot->getInput();
    input->setInput(io::PIThrottle, turns ? 0.0f : m_climb.up == (down > kLooksDown) ? -1.0f : 1.0f);
    input->setInput(io::PIMouseLookY, m_climb.up ? 1.0f : -1.0f);
    input->setInput(io::PISprint, m_climb.up ? 0.0f : 1.0f);            // he slides down
    input->setInput(io::PIAction, held > 2.0 && std::fmod(held, 1.0) < 0.5 ? 1.0f : 0.0f);      // off to the side
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
