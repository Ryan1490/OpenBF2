// [CHOSEN, not recovered] docs/navmesh.md. A driver on his way over the navigation mesh of his vehicle's size. BotNavigation asks
// for the way and fills its points with it, as for a soldier; NavmeshPilot drives along it. A boat takes the same ways, and is
// steered by the shipped code.

#include "BotNavigation.h"

#include <algorithm>
#include <cmath>

#include "BotMain.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../Brain/CrewBrain.h"
#include "../Brain/SoldierBrain.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/InformationManager.h"
#include "../Navmesh/NavmeshPilot.h"
#include "../Navmesh/NavmeshSystem.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const double kLook = 0.5;               // seconds between two looks whether his way is still open
const float kOff = 9.0f;                // metres beside it before he looks for another
const double kAnew = 2.0;               // seconds between two such searches
const float kMoved = 4.0f;              // metres what he goes to has to move before he asks again
const double kRefused = 20.0;           // seconds the shipped search has him when there is no way for him here
const float kNearEnough = 60.0f;        // metres left where nothing leads on: so near he is there, and walks on. Else he leaves it
const double kPullsOut = 4.0;           // seconds at most until the mesh no longer goes round his own vehicle
const float kFastest = 18.0f;           // metres a second
const float kNear = 60.0f;              // metres around him others matter to him

double gameTime() { return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime(); }

float aside(const Vec3& a, const Vec3& b) { return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z)); }

bool isSame(const Vec3& a, const Vec3& b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) < 1e-5f; }

float halfOf(const NavmeshVehicle& one) { return std::max(std::fabs(one.low.x), std::fabs(one.high.x)); }

// `along` metres in front of its origin, and the way it faces.
DrivePose poseOf(const NavmeshVehicle& one, float along)
{
    const float level = std::max(0.01f, std::sqrt(one.forward.x * one.forward.x + one.forward.z * one.forward.z));
    const DrivePose pose = {{one.at.x + one.forward.x * along, one.at.y + one.forward.y * along, one.at.z + one.forward.z * along},
                            one.forward.x / level, one.forward.z / level};
    return pose;
}

DriveHull hullOf(const NavmeshVehicle& one, float said)
{
    DriveHull hull;
    hull.front = one.high.z - one.axle;
    hull.rear = one.axle - one.low.z;
    hull.half = halfOf(one);
    hull.tracked = one.tracked;
    hull.turn = one.tracked ? 5.0f : std::max(3.0f, std::min(20.0f, one.turn > 0.0f ? one.turn : said * 1.2f));
    return hull;
}

} // namespace

int BotNavigation::roadBody(Information* own) const
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const double since = gameTime() - m_roadRefused;
    if (mesh.settings.Drive < 1.0f || !brain::leads(m_bot) || !own->isPrimary() || (since >= 0.0 && since < kRefused))
        return -1;
    const NavmeshVehicle* const vehicle = mesh.vehicle(own->getObjectId());
    const int body = vehicle ? mesh.bodyOf(*vehicle) : -1;
    // The main zone is that of the flags, and none of them is afloat.
    return body >= 0 && (body == BodyBoat ? mesh.ways(body).isOpen() && brain::sailsRide(m_bot) : mesh.mainZone(body) >= 0) ? body : -1;
}

bool BotNavigation::askRoad(int body, const Vec3& to, float arriveDistance)
{
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    const bool drives = m_byMesh && m_body == body && m_flag193;
    m_road.near = std::max(std::max(1.0f, std::min(arriveDistance, 30.0f)), own->getPhysical() ? own->getPhysical()->getSmallestRadius() - 1.0f : 1.0f);
    const bool elsewhere = !isSame(to, m_goal);
    if (drives && !elsewhere)
        return true;
    if (elsewhere)
        clearProgress();
    // Until he hears of the new way he goes on by the old one: orders come thick and fast, and he would stop at each.
    Road road;
    MeshWay way;
    std::vector<NavigationPoint> points;
    const unsigned int current = m_currentPoint;
    const float near = m_road.near;
    if (drives)
    {
        std::swap(road, m_road);
        std::swap(way, m_mesh);
        points.swap(m_navigationPoints);
        m_byMesh = false;                       // reset() forgets nothing of what he has asked for then
    }
    reset();
    std::swap(road, m_road);
    std::swap(way, m_mesh);
    points.swap(m_navigationPoints);
    m_currentPoint = drives ? current : 0;
    m_int56 = m_navigationPoints.empty() ? 0 : 2;
    m_road.near = near;
    m_road.there = false;
    m_road.elsewhere = m_road.elsewhere || elsewhere;
    if (!m_road.pilot && body != BodyBoat)
        m_road.pilot.reset(new NavmeshPilot());
    if (!drives)
        m_road.began = gameTime();
    m_pathfinding = IAIPathfinding::instance;
    m_mapIndex = own->getMobile()->getVehicleNumber();
    m_equipmentType = own->getUnit()->getEquipmentType();
    m_updateSpaceLeftAndRight = m_useClusterSearch = m_polygonSearchPending = false;
    m_arriveDistance = near;
    m_radius = own->getPhysical() ? own->getPhysical()->getSmallestRadius() : 3.0f;
    m_byMesh = m_flag193 = true;
    m_flag192 = false;
    m_body = body;
    m_goal = m_mesh.to = to;
    askAgain(own->getPosition());
    return true;
}

void BotNavigation::takesRoad(const std::vector<WayPoint>& way)
{
    takeWay(way);
    m_road.there = false;
    if (m_road.pilot)
        m_road.pilot->take(way, m_road.elsewhere);
    m_road.elsewhere = false;
}

// What he goes to is a vehicle or a soldier on the move.
void BotNavigation::follows(const Vec3& at)
{
    const double time = gameTime();
    if (m_mesh.asked || aside(at, m_mesh.to) + std::fabs(at.y - m_mesh.to.y) < kMoved || (time - m_mesh.renewed < 1.0 && time >= m_mesh.renewed))
        return;
    m_mesh.to = at;
    m_mesh.renewed = time;
    askAgain(informationManager->getInformation(m_bot->getCurrentEquipment())->getPosition());
}

// Every now and then: something may stand on it by now, or he has been pushed off it, or has had other things to do.
void BotNavigation::lookDownRoad(double time)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    if (m_mesh.asked || (time < m_mesh.looked && time > m_mesh.looked - 1.0))
        return;
    m_mesh.looked = time + kLook;
    bool anew = m_road.pilot && m_road.pilot->off() > kOff;
    if (m_mesh.version != mesh.version())
    {
        m_mesh.version = mesh.version();
        const NavmeshWays& ways = mesh.ways(m_body);
        NavmeshSpot from, end;
        float metres = 0.0f;
        for (std::size_t i = m_currentPoint + 1; i < m_mesh.points.size() && metres < 150.0f && !anew; ++i)
        {
            metres += aside(m_mesh.points[i - 1].at, m_mesh.points[i].at);
            anew = !ways.under(m_mesh.points[i - 1].at, from) || !ways.straight(from, m_mesh.points[i].at, false, end);
        }
    }
    if (!anew || (time - m_mesh.renewed < kAnew && time >= m_mesh.renewed))
        return;
    m_mesh.renewed = time;
    askAgain(informationManager->getInformation(m_bot->getCurrentEquipment())->getPosition());
}

bool BotNavigation::followRoad(Vec2& point, bool& arrived, bool& direct)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const double time = gameTime();
    m_double244 = time;
    arrived = direct = false;
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    if (!m_flag193 || !mesh.isReady() || mesh.settings.Drive < 1.0f || !own || !mesh.vehicle(own->getObjectId()))
        return giveUp();
    const Vec3 at = own->getPosition();
    if (m_mesh.asked)
    {
        std::vector<WayPoint> way;
        const NavmeshWays::Answer answer = mesh.ways(m_body).ask(m_bot->getBotId(), at, m_mesh.to, way);
        if (answer == NavmeshWays::Found)
            takesRoad(way);
        else if (answer == NavmeshWays::None)
        {
            m_mesh.asked = false;
            m_roadRefused = time;
            mesh.noWay(m_bot->getBotId(), at, m_mesh.to);
            return giveUp();
        }
    }
    if (m_navigationPoints.empty())
    {
        direct = true;                          // the entries take that for: stand still
        return true;
    }
    lookDownRoad(time);
    const unsigned int last = static_cast<unsigned int>(m_navigationPoints.size()) - 1;
    if (m_road.pilot)
        m_currentPoint = std::min(last, static_cast<unsigned int>(m_road.pilot->leg()));
    else
        for (NavmeshSpot here, end; m_currentPoint < last; ++m_currentPoint)
        {
            const float away = aside(at, m_navigationPoints[m_currentPoint].m_position);
            if (away > 6.0f && (away > 25.0f || !mesh.ways(m_body).under(at, here)
                                || !mesh.ways(m_body).straight(here, m_navigationPoints[m_currentPoint + 1].m_position, false, end)))
                break;
        }
    const Vec3& next = m_navigationPoints[m_currentPoint].m_position;
    m_sentinel188 = aside(at, next);
    for (unsigned int i = m_currentPoint; i < last; ++i)
        m_sentinel188 += aside(m_navigationPoints[i].m_position, m_navigationPoints[i + 1].m_position);
    const Vec3& end = m_navigationPoints[last].m_position;
    if (!m_mesh.asked && (m_road.there || (m_currentPoint == last && aside(at, end) <= m_road.near && std::fabs(at.y - end.y) < 4.0f)))
    {
        m_road.there = true;
        m_double244 = 0.0;
        m_sentinel188 = 1.0e8f;
        clearProgress();
        arrived = true;
    }
    vec3ToVec2XZ(next, point);
    return true;
}

// A move straight at something, as the shipped code makes to get out of somebody's way, changes nothing: the pilot goes round him or
// waits for him on his own way.
bool BotNavigation::drives()
{
    if (!m_byMesh || !m_flag193 || !m_road.pilot)
        return false;
    NavmeshSystem& mesh = NavmeshSystem::instance();
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    const NavmeshVehicle* const vehicle = own && mesh.isReady() ? mesh.vehicle(own->getObjectId()) : 0;
    if (!vehicle || !own->getControlInfo() || !own->getMobile())
        return false;
    const double time = gameTime();
    PilotView view;
    view.who = static_cast<unsigned int>(m_bot->getPlayerId()) + 1u;
    view.hull = hullOf(*vehicle, own->getMobile()->getTurnRadius());
    view.state.pose = poseOf(*vehicle, vehicle->axle);
    view.state.speed = vehicle->speed.x * vehicle->forward.x + vehicle->speed.y * vehicle->forward.y + vehicle->speed.z * vehicle->forward.z;
    view.state.yaw = vehicle->yaw;
    view.fastest = std::min(kFastest, own->getMobile()->getMaxSpeed());
    view.near = m_road.near;
    view.time = time;
    const std::vector<NavmeshVehicle>& all = mesh.vehicles();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const NavmeshVehicle& other = all[i];
        if (&other == vehicle || aside(other.at, vehicle->at) > kNear)
            continue;
        const bool stands = std::fabs(other.speed.x) + std::fabs(other.speed.z) < 0.3f;
        if (stands && mesh.goesRound(other.object))
            continue;                           // the mesh keeps him clear of it, and leaves no more room than it needs
        const DriveOther one = {{poseOf(other, 0.0f), other.high.z, -other.low.z, halfOf(other)}, other.speed.x, other.speed.z,
                                other.driver >= 0 && !other.byHand ? static_cast<unsigned int>(other.driver) + 1u : 0u};
        view.others.push_back(one);
    }

    float throttle = 0.0f, turn = 0.0f;
    const bool holds = brain::holdsWheels(m_bot);           // docs/bot-brain.md: somebody gets in, or off
    const bool waits = holds || (mesh.goesRound(vehicle->object) && time - m_road.began < kPullsOut && time >= m_road.began);
    if (holds && !getIsStuck())
        clearProgress();
    NavmeshPilot::Answer answer = NavmeshPilot::Waits;
    if (!waits)
        answer = m_road.pilot->drive(mesh.ways(m_body), m_bot->getBotId(), view, throttle, turn);
    m_road.answer = answer;
    const bool lost = answer == NavmeshPilot::Lost;
    if ((answer == NavmeshPilot::Arrived && !m_mesh.asked) || (lost && m_road.pilot->left() <= kNearEnough))
        m_road.there = true;
    else if (lost)
    {
        // As if there were no way at all, and he is told to get out: a pilot left without one takes himself to be there.
        m_roadRefused = time;
        giveUp();
        setIsStuck(true);
    }
    else if (answer == NavmeshPilot::Elsewhere)
        askAgain(own->getPosition());
    if (throttle != 0.0f)
        m_road.pressed = time;
    if (throttle != 0.0f)
    {
        IAIObjectPhysical* const object = own->getAIObject()->getPhysical();
        object->enablePhysics(1);
        object->enablePhysics(2);
    }
    io::PlayerInput* const input = m_bot->getInput();
    input->setInput(own->getControlInfo()->getDriveTurnControl(), turn);
    input->setInput(own->getControlInfo()->getDriveThrottleControl(), throttle);
    return true;
}

const char* BotNavigation::roadState(float& left, int& bumps) const
{
    left = m_road.pilot ? m_road.pilot->left() : m_sentinel188;
    bumps = m_road.pilot ? m_road.pilot->bumps() : 0;
    if (!m_byMesh || m_body == BodySoldier)
        return "shipped";
    static const char* const kStates[] = {"goes", "waits", "blocked", "there", "elsewhere", "lost"};
    return m_navigationPoints.empty() ? "asks" : m_road.answer < 0 ? "new" : kStates[m_road.answer];
}

bool BotNavigation::brakes(float forwardSpeed)
{
    if (!m_byMesh || !m_road.pilot)
        return false;
    io::PlayerInput* const input = m_bot->getInput();
    input->setInput(io::PIYaw, 0.0f);
    input->setInput(io::PIRoll, 0.0f);
    input->setInput(io::PIPitch, 0.0f);
    Information* const own = informationManager->getInformation(m_bot->getCurrentEquipment());
    const NavmeshVehicle* const vehicle = own ? NavmeshSystem::instance().vehicle(own->getObjectId()) : 0;
    input->setInput(io::PIThrottle, driveStop(vehicle && vehicle->tracked ? kTracks : kWheels, forwardSpeed));
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
