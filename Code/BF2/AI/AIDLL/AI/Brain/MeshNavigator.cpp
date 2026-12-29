// [CHOSEN, not recovered] docs/navmesh.md

#include "MeshNavigator.h"

#include <algorithm>
#include <cmath>

#include "BrainSettings.h"
#include "BrainWorld.h"
#include "../Navmesh/NavmeshSystem.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const unsigned int kRoutes = 0x10000;       // who asks for one; below it are the bots on their own way
const float kWide = 250.0f;                 // square metres: what is smaller leads nowhere
const float kLeg = 10.0f;                   // metres between two points of a route, for its heights

const NavmeshStore& soldiers() { return NavmeshSystem::instance().store(BodySoldier); }

// The floor he walks on: the one under him, or the nearest he gets to. -1: any, he swims or climbs about.
struct Stand { int floor, zone, coast; };

Stand standOf(const Vec3& at)
{
    const NavmeshStore& store = soldiers();
    NavmeshSpot spot;
    Stand stand = {-1, -1, -1};
    if ((!store.find(at, 0.6f, 0.6f, 1.5f, -1, spot) || store.areaOfZone(store.zoneOf(spot.polygon)) < kWide)
        && !store.find(at, 6.0f, 1.0f, 6.5f, -1, spot))
        return stand;
    stand.zone = store.zoneOf(spot.polygon);
    stand.floor = store.floorOf(spot.polygon);
    stand.coast = store.coastOf(spot.polygon);
    return stand;
}

bool isWide(const NavmeshSpot& spot) { return soldiers().areaOfZone(soldiers().zoneOf(spot.polygon)) > kWide; }

} // namespace


bool MeshNavigator::serves()
{
    const NavmeshSystem& mesh = NavmeshSystem::instance();
    return mesh.isAdvanced() && mesh.isReady() && advanced(LayerBot);
}

bool MeshNavigator::isOpen(const Vec3& from, const Vec3& to)
{
    NavmeshSpot here, end;
    const NavmeshWays& ways = NavmeshSystem::instance().ways();
    return serves() && ways.under(from, here) && ways.straight(here, to, false, end);
}

float MeshNavigator::room(const Vec3& from, const Vec2& way, float most)
{
    NavmeshSpot here, end;
    const NavmeshWays& ways = NavmeshSystem::instance().ways();
    const Vec3 to = {from.x + way.x * most, from.y, from.z + way.y * most};
    if (!ways.under(from, here))
        return 0.0f;
    unsigned char area = AreaStand;             // he does not duck for another man, nor go near a drop
    soldiers().mesh()->getPolyArea(here.polygon, &area);
    return ways.straight(here, to, area == AreaStand, end) ? most : flat(from, end.at);
}

void MeshNavigator::corners(const Vec3& at, float reach, std::vector<Vec3>& out)
{
    if (serves())
        soldiers().corners(at, reach, 2.5f, 2.5f, out);
}

bool MeshNavigator::route(int who, const Vec3& from, const Vec3& to, std::vector<Vec3>& way, bool& failed)
{
    NavmeshWays& ways = NavmeshSystem::instance().ways();
    std::vector<WayPoint> points;
    const NavmeshWays::Answer answer = ways.ask(kRoutes + static_cast<unsigned int>(who), from, to, points);
    failed = answer == NavmeshWays::None;
    if (answer != NavmeshWays::Found)
        return false;
    way.assign(1, from);
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const Vec3 last = way.back(), &next = points[i].at;
        const float metres = flat(last, next);
        const int parts = points[i].crossing == CrossWalk ? static_cast<int>(metres / kLeg) + 1 : 1;
        for (int part = 1; part < parts; ++part)
        {
            const float share = static_cast<float>(part) / parts;
            const Vec3 at = {last.x + (next.x - last.x) * share, last.y + (next.y - last.y) * share, last.z + (next.z - last.z) * share};
            NavmeshSpot spot;
            way.push_back(soldiers().find(at, 0.3f, 4.0f, 4.0f, -1, spot) ? spot.at : at);
        }
        if (metres > 1.0f || std::fabs(next.y - last.y) > 1.5f || i + 1 == points.size())
            way.push_back(next);
    }
    return true;
}

bool MeshNavigator::straight(const Vec3& from, const Vec3& to, Vec3& end)
{
    const NavmeshWays& ways = NavmeshSystem::instance().ways();
    NavmeshSpot here, there;
    end = from;
    if (!ways.under(from, here))
        return false;
    const bool through = ways.straight(here, to, true, there);
    end = there.at;
    return through;
}

bool MeshNavigator::stands(const Vec3& at)
{
    NavmeshSpot spot;
    return soldiers().find(at, 0.2f, 6.0f, 6.0f, -1, spot, GroupZone, true);
}

bool MeshNavigator::reaches(const Vec3& from, const Vec3& to)
{
    const Stand stand = standOf(from);
    NavmeshSpot spot;
    return soldiers().find(to, 0.3f, 1.5f, 2.5f, stand.floor, spot, GroupFloor) && (stand.floor >= 0 || isWide(spot));
}

bool MeshNavigator::onLevel(const Vec3& from, Vec3& at, float around, float up, float down)
{
    const Stand stand = standOf(from);
    NavmeshSpot spot;
    if (stand.zone < 0 || !soldiers().find(at, around, up, down, stand.zone, spot, GroupZone, true))
        return false;
    at = spot.at;
    return true;
}

bool MeshNavigator::floorAt(const Vec3& from, Vec3& at, float around, float up, float down, bool& walks)
{
    const Stand stand = standOf(from);
    NavmeshSpot spot;
    if (stand.zone >= 0 && soldiers().find(at, around, up, down, stand.zone, spot, GroupZone, true))
        walks = true;
    else if (soldiers().find(at, around, up, down, -1, spot, GroupZone, true))
        walks = soldiers().zoneOf(spot.polygon) == stand.zone;
    else
        return false;
    at = spot.at;
    return true;
}

bool MeshNavigator::settle(const Vec3& from, Vec3& at)
{
    static const struct { float around, up, down; bool sure; } kReaches[] = {
        {0.4f, 1.0f, 2.0f, true}, {1.5f, 2.0f, 3.0f, true}, {0.4f, 1.0f, 2.0f, false}, {1.5f, 2.0f, 3.0f, false},
        {6.0f, 3.0f, 5.0f, true}, {6.0f, 3.0f, 5.0f, false}};
    const std::size_t count = sizeof(kReaches) / sizeof(kReaches[0]);
    const Stand stand = standOf(from);
    const NavmeshStore& store = soldiers();
    NavmeshSpot spot;
    bool found = false;
    for (std::size_t i = 0; i < count && !found; ++i)       // rather where he gets without a ladder
        found = (store.find(at, kReaches[i].around, kReaches[i].up, kReaches[i].down, stand.floor, spot, GroupFloor, kReaches[i].sure)
                 || store.find(at, kReaches[i].around, kReaches[i].up, kReaches[i].down, stand.zone, spot, GroupZone, kReaches[i].sure))
                && (stand.zone >= 0 || isWide(spot));
    for (std::size_t i = 0; i < count && !found && stand.coast >= 0; ++i)       // and swims when there is nothing else
        found = store.find(at, kReaches[i].around, kReaches[i].up, kReaches[i].down, stand.coast, spot, GroupCoast, kReaches[i].sure);
    if (!found)                                             // or jumps off a roof, or steps off a crate
    {
        std::vector<int> further = store.beyond(stand.zone);
        const std::vector<int> off = NavmeshSystem::instance().ways().stepsTo(from);
        further.insert(further.end(), off.begin(), off.end());
        for (std::size_t i = 0; i < count && !found; ++i)
            for (std::size_t j = 0; j < further.size() && !found; ++j)
                found = store.find(at, kReaches[i].around, kReaches[i].up, kReaches[i].down, further[j], spot, GroupZone, kReaches[i].sure);
    }
    if (found)
        at = spot.at;
    return found;
}

float MeshNavigator::ground(float x, float z, float near)
{
    const Vec3 at = {x, near, z};
    NavmeshSpot spot;
    return soldiers().find(at, 0.3f, 3.0f, 6.0f, -1, spot) ? spot.at.y : near;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
