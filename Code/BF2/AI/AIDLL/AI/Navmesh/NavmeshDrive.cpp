// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshDrive.h"

#include <algorithm>
#include <cmath>

#include "NavmeshBuilder.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kPi = 3.14159265f;
const int kMost = 2500, kMostFine = 15000;                  // poses it looks at before it takes the best it has
const int kSeen = 1 << 12, kSeenFine = 1 << 15;
const float kFast = 9.0f, kBack = 3.5f; // metres a second he drives forwards and backwards where nothing keeps him from it
const float kRoom = 0.35f;              // metres it keeps from other vehicles
const float kSlack = 0.02f;
const float kKeeps = 0.6f;              // metres: nearer than that to something it goes there only if it has to
const float kAligned = 0.6f;            // radians off the way at the end of a stretch, at most
const float kStays = 0.5f;              // metres a second: told to go no faster it stays where it is

float between(float angle)              // -pi to pi
{
    while (angle > kPi)
        angle -= 2.0f * kPi;
    while (angle < -kPi)
        angle += 2.0f * kPi;
    return angle;
}

// Where an arc ends that is `length` long, negative for backwards.
void along(float& x, float& z, float& angle, float bend, float length)
{
    const float end = angle + bend * length;
    if (std::fabs(bend) < 1e-4f)
    {
        x += std::sin(angle) * length;
        z += std::cos(angle) * length;
    }
    else
    {
        x += (std::cos(angle) - std::cos(end)) / bend;
        z += (std::sin(end) - std::sin(angle)) / bend;
    }
    angle = between(end);
}

float offLine(float x, float z, float ax, float az, float bx, float bz)
{
    const float alongX = bx - ax, alongZ = bz - az, squared = alongX * alongX + alongZ * alongZ;
    const float share = squared > 0.0f ? std::max(0.0f, std::min(1.0f, ((x - ax) * alongX + (z - az) * alongZ) / squared)) : 0.0f;
    const float dx = ax + alongX * share - x, dz = az + alongZ * share - z;
    return std::sqrt(dx * dx + dz * dz);
}

float cross(float ax, float az, float bx, float bz, float x, float z) { return (bx - ax) * (z - az) - (bz - az) * (x - ax); }

float apart(float ax, float az, float bx, float bz, float cx, float cz, float dx, float dz)
{
    if (cross(ax, az, bx, bz, cx, cz) * cross(ax, az, bx, bz, dx, dz) < 0.0f && cross(cx, cz, dx, dz, ax, az) * cross(cx, cz, dx, dz, bx, bz) < 0.0f)
        return 0.0f;
    return std::min(std::min(offLine(ax, az, cx, cz, dx, dz), offLine(bx, bz, cx, cz, dx, dz)),
                    std::min(offLine(cx, cz, ax, az, bx, bz), offLine(dx, dz, ax, az, bx, bz)));
}

} // namespace

// bends holds stops brakes shifts pivots steers lags rolls idles gains runs reverses creeps presses
const DriveFeel kWheels = {5.0f, 8.0f, 4.0f, 6.0f, 1.0f, 0.9f, 0.6f, 0.5f, 0.05f, 1.0f, 0.25f, 0.0f, 0.6f, 1.5f, 2.2f};
const DriveFeel kTracks = {5.0f, 8.0f, 4.0f, 6.0f, 1.0f, 0.9f, 0.6f, 0.5f, 0.7f, 0.7f, 0.35f, 0.7f, 0.6f, 1.5f, 2.2f};

NavmeshDriver::NavmeshDriver(const NavmeshStore& store, const dtNavMeshQuery& query, float radius)
    : m_store(store), m_query(query), m_radius(radius), m_outside(false), m_height(0.0f), m_front(0.0f), m_rear(0.0f), m_turn(6.0f), m_shy(1.0f),
      m_tracked(false), m_feel(&kWheels), m_cell(0.8f), m_angles(36), m_looked(0)
{
}

float NavmeshDriver::pace(float bend) const
{
    return std::min(kFast, std::sqrt(m_feel->bends / std::max(std::fabs(bend), 1e-3f)));
}

// Where it is on the mesh, or the nearest place it gets back onto.
bool NavmeshDriver::stands(const Vec3& at, NavmeshSpot& spot, bool& outside) const
{
    static const float kReaches[] = {1.0f, kDriveReach};        // most of them are on it
    const auto away = [&at](const Vec3& to)
    {
        return std::sqrt((to.x - at.x) * (to.x - at.x) + (to.z - at.z) * (to.z - at.z)) + std::fabs(to.y - at.y) * 0.5f;
    };
    for (int i = 0; i < 2; ++i)
    {
        NavmeshSpot inside = NavmeshSpot();
        const bool home = m_store.find(at, kReaches[i], 2.5f, 5.0f, -1, inside);
        outside = m_store.findFloor(at, kReaches[i], 2.5f, 5.0f, spot) && !(home && away(inside.at) < away(spot.at) + 0.05f);
        if (!outside)
            spot = inside;
        if ((outside || home) && (i || away(spot.at) <= kReaches[i]))
            return true;
    }
    return false;
}

bool NavmeshDriver::isOutside(const Vec3& at) const
{
    NavmeshSpot spot;
    bool outside;
    return stands(at, spot, outside) && outside;
}

bool NavmeshDriver::nearest(const Vec3& at, float reach, float up, float down, NavmeshSpot& spot) const
{
    return m_outside ? m_store.findFloor(at, reach, up, down, spot) : m_store.find(at, reach, up, down, -1, spot);
}

// The mesh keeps its middle as far from everything as a circle a little wider than itself. So does a line along it, from where
// such a circle just covers its front corners to where one covers the rear ones.
void NavmeshDriver::begin(const DriveHull& hull, const std::vector<DriveThing>& things, const Vec3& at, bool outside)
{
    m_outside = outside;
    m_ground.setIncludeFlags(FlagOpen);
    m_ground.setExcludeFlags(static_cast<unsigned short>(outside ? 0 : FlagOutside));
    const float corner = std::sqrt(std::max(0.0f, m_radius * m_radius - hull.half * hull.half));
    m_front = std::max(0.0f, hull.front - corner);
    m_rear = std::max(0.0f, hull.rear - corner);
    m_turn = std::max(1.0f, hull.turn);
    m_tracked = hull.tracked;
    m_feel = &hull.feel();
    m_height = at.y;
    m_lines.clear();
    for (std::size_t i = 0; i < things.size(); ++i)
    {
        const DriveThing& thing = things[i];
        if (std::fabs(thing.pose.at.y - at.y) > 5.0f)
            continue;
        const float front = std::max(0.0f, thing.front - thing.half), rear = std::max(0.0f, thing.rear - thing.half);
        const Line line = {thing.pose.at.x + thing.pose.x * front, thing.pose.at.z + thing.pose.z * front,
                           thing.pose.at.x - thing.pose.x * rear, thing.pose.at.z - thing.pose.z * rear, thing.half + hull.half + kRoom,
                           thing.pose.at.y};
        m_lines.push_back(line);
    }
    m_looked = 0;
}

float NavmeshDriver::ray(dtPolyRef& polygon, float ax, float az, float bx, float bz) const
{
    const float from[3] = {ax, m_height, az}, to[3] = {bx, m_height, bz};
    dtPolyRef passed[64];
    dtRaycastHit hit;
    hit.path = passed;
    hit.maxPath = 64;
    if (dtStatusFailed(m_query.raycast(polygon, from, to, &m_ground, 0, &hit)) || !hit.pathCount)
        return 0.0f;
    polygon = passed[hit.pathCount - 1];
    return std::min(hit.t, 1.0f);
}

bool NavmeshDriver::sees(const Place& from, const Place& to, unsigned int within) const
{
    for (std::size_t i = 0; i < m_lines.size(); ++i)
        if (!(within >> i & 1u)
            && apart(from.at.x, from.at.z, to.at.x, to.at.z, m_lines[i].ax, m_lines[i].az, m_lines[i].bx, m_lines[i].bz) < m_lines[i].wide - 0.02f)
            return false;
    dtPolyRef polygon = from.polygon;
    return ray(polygon, from.at.x, from.at.z, to.at.x, to.at.z) > 0.999f;
}

// Where something stands on the way: the short way round it, from corner to corner, for somebody who turns on the spot. Without
// that the search ahead would try every bend in front of it before it tries one beside it.
void NavmeshDriver::around(const DriveAsk& ask)
{
    m_way = ask.way;
    const std::size_t given = m_way.size();
    bool blocked = false;
    std::vector<Line> near;
    for (std::size_t i = 0; i < m_lines.size(); ++i)
    {
        const Line& line = m_lines[i];
        float least = 1e9f;
        for (std::size_t j = 0; j + 1 < given; ++j)
            least = std::min(least, apart(m_way[j].x, m_way[j].z, m_way[j + 1].x, m_way[j + 1].z, line.ax, line.az, line.bx, line.bz));
        blocked = blocked || least < line.wide;
        if (least < line.wide + 5.0f && near.size() < 8)
            near.push_back(line);
    }
    if (!blocked)
        return;
    const std::vector<Line> all = m_lines;
    m_lines.swap(near);
    std::vector<Place> places;
    unsigned int within = 0;                    // those whose reach it stands or ends in: they stop it nowhere
    for (std::size_t i = 0; i < given + m_lines.size() * 10; ++i)
    {
        Place place = Place();
        if (i < given)
            place.at = m_way[i];
        else
        {
            static const float kRound[10][2] = {{-1, 0}, {-0.8f, 0.8f}, {-0.8f, -0.8f}, {0, 1}, {0, -1}, {1, 0}, {0.8f, 0.8f}, {0.8f, -0.8f}, {0, 1}, {0, -1}};
            const Line& line = m_lines[(i - given) / 10];
            const std::size_t k = (i - given) % 10;
            const float length = std::sqrt((line.bx - line.ax) * (line.bx - line.ax) + (line.bz - line.az) * (line.bz - line.az));
            const float x = length > 0.01f ? (line.bx - line.ax) / length : 0.0f, z = length > 0.01f ? (line.bz - line.az) / length : 1.0f;
            const float reach = line.wide + 0.2f;
            place.at.x = (k < 5 ? line.ax : line.bx) + (x * kRound[k][0] + z * kRound[k][1]) * reach;
            place.at.z = (k < 5 ? line.az : line.bz) + (z * kRound[k][0] - x * kRound[k][1]) * reach;
            place.at.y = line.height;
        }
        NavmeshSpot spot;
        const bool ends = i == 0 || i + 1 == given;         // the latter may be cut off between two corners, high over a hill
        if (!nearest(place.at, ends ? 2.0f : 0.05f, ends ? 40.0f : 4.0f, ends ? 40.0f : 6.0f, spot))
        {
            if (!ends)
                continue;
            m_lines = all;
            return;                                         // nothing to go from, or to: by what it was asked for
        }
        place.polygon = spot.polygon;
        place.at.y = spot.at.y;
        bool free = true;
        for (std::size_t j = 0; j < m_lines.size(); ++j)
            if (offLine(place.at.x, place.at.z, m_lines[j].ax, m_lines[j].az, m_lines[j].bx, m_lines[j].bz) < m_lines[j].wide)
            {
                free = false;
                within |= ends ? 1u << j : 0u;
            }
        place.spent = 1e9f;
        place.before = -1;
        if (free || ends)
            places.push_back(place);
        if (i + 1 == given)
            std::swap(places[std::min<std::size_t>(1, places.size() - 1)], places.back());     // the end right after the start
    }
    if (places.size() > 2)
        places[0].spent = 0.0f;
    for (std::size_t round = 0; places.size() > 2 && round < places.size(); ++round)
    {
        int at = -1;
        float least = 1e8f;
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            const float x = places[1].at.x - places[i].at.x, z = places[1].at.z - places[i].at.z, whole = places[i].spent + std::sqrt(x * x + z * z);
            if (!places[i].done && whole < least)
            {
                least = whole;
                at = static_cast<int>(i);
            }
        }
        if (at < 0)
            break;
        places[at].done = true;
        if (at == 1)
        {
            m_way.clear();
            for (int i = 1; i >= 0; i = places[i].before)
                m_way.push_back(places[i].at);
            std::reverse(m_way.begin(), m_way.end());
            break;
        }
        for (std::size_t i = 1; i < places.size(); ++i)
        {
            const float x = places[i].at.x - places[at].at.x, z = places[i].at.z - places[at].at.z;
            const float spent = places[at].spent + std::sqrt(x * x + z * z);
            if (places[i].done || spent >= places[i].spent || !sees(places[at], places[i], within))
                continue;
            places[i].spent = spent;
            places[i].before = at;
        }
    }
    m_lines = all;
}

// Metres it stands too near to another vehicle.
float NavmeshDriver::into(float x, float z, float sin, float cos) const
{
    float most = 0.0f;
    for (std::size_t i = 0; i < m_lines.size(); ++i)
    {
        const Line& line = m_lines[i];
        most = std::max(most, line.wide - apart(x + sin * m_front, z + cos * m_front, x - sin * m_rear, z - cos * m_rear, line.ax, line.az, line.bx, line.bz));
    }
    return most;
}

// Whether it may go there from where it is. Who sticks in something may do so, but never deeper: so it gets out again.
bool NavmeshDriver::check(const Node& from, float x, float z, float angle, Check& out) const
{
    const float sin = std::sin(angle), cos = std::cos(angle);
    out.polygon = from.polygon;
    out.off = 0.0f;
    const Vec3 at = {x, m_height, z};
    if (from.off <= 0.0f)
    {
        if (std::fabs(x - from.x) + std::fabs(z - from.z) > 0.01f && ray(out.polygon, from.x, from.z, x, z) < 0.999f)
            return false;
    }
    else
    {
        NavmeshSpot spot;
        if (!nearest(at, from.off + 0.1f, 4.0f, 6.0f, spot))
            return false;
        out.polygon = spot.polygon;
        out.off = std::sqrt((spot.at.x - x) * (spot.at.x - x) + (spot.at.z - z) * (spot.at.z - z));
        if (out.off < 0.02f)
            out.off = 0.0f;
        else if (out.off > from.off - 0.1f)
            return false;
        out.excess = from.excess;
        if (out.off > 0.0f)
            return into(x, z, sin, cos) <= from.excess + kSlack;
    }
    dtPolyRef front = out.polygon, rear = out.polygon;
    out.excess = (1.0f - ray(front, x, z, x + sin * m_front, z + cos * m_front)) * m_front
               + (1.0f - ray(rear, x, z, x - sin * m_rear, z - cos * m_rear)) * m_rear;
    out.excess = std::max(out.excess < kSlack ? 0.0f : out.excess, into(x, z, sin, cos));
    return out.excess <= from.excess + kSlack;
}

bool NavmeshDriver::fits(const DriveHull& hull, const DrivePose& pose, const std::vector<DriveThing>& things, bool outside, float* excess)
{
    begin(hull, things, pose.at, outside);
    NavmeshSpot spot = NavmeshSpot();
    Node here = Node();
    here.x = pose.at.x;
    here.z = pose.at.z;
    here.excess = 1e6f;
    Check check;
    const bool on = nearest(pose.at, 0.05f, 2.0f, 4.0f, spot);
    here.polygon = spot.polygon;
    const bool known = on && this->check(here, here.x, here.z, std::atan2(pose.x, pose.z), check);
    if (excess)
        *excess = known ? check.excess : 1e6f;
    return known && check.excess <= 0.0f;
}

// What is left of the way from there, and by how much it would have to turn to go along it.
float NavmeshDriver::left(const DriveAsk& ask, Node& node, float& wrong) const
{
    const std::vector<Vec3>& way = m_way;
    float best = 1e9f, left = 0.0f, aside = 0.0f, angle = node.angle;
    short leg = node.leg;
    for (std::size_t i = std::max(0, node.leg - 1); i + 1 < way.size() && i < static_cast<std::size_t>(node.leg) + 4; ++i)
    {
        const float alongX = way[i + 1].x - way[i].x, alongZ = way[i + 1].z - way[i].z, length = m_lengths[i] - m_lengths[i + 1];
        if (length < 1e-3f)
            continue;
        const float far = std::max(0.0f, std::min(length, ((node.x - way[i].x) * alongX + (node.z - way[i].z) * alongZ) / length));
        const float dx = way[i].x + alongX * far / length - node.x, dz = way[i].z + alongZ * far / length - node.z;
        const float off = std::sqrt(dx * dx + dz * dz), rest = m_lengths[i] - far;
        if (off + rest * 0.2f >= best)
            continue;
        best = off + rest * 0.2f;
        left = rest;
        aside = off;
        leg = static_cast<short>(i);
        // Back to the way, not along it: from beside it he goes for a place some metres on.
        const float on = std::min(length, far + 3.0f + off), toX = way[i].x + alongX * on / length - node.x, toZ = way[i].z + alongZ * on / length - node.z;
        angle = toX * toX + toZ * toZ > 0.25f ? std::atan2(toX, toZ) : std::atan2(alongX, alongZ);
    }
    node.leg = leg;
    wrong = between(angle - node.angle);
    return std::sqrt(left * left + aside * aside);
}

// Seconds from there to the end, about. Never mind by which bends.
float NavmeshDriver::guess(const DriveAsk& ask, Node& node, bool& there) const
{
    float wrong;
    const float rest = left(ask, node, wrong), turned = std::fabs(wrong), each = m_tracked ? 1.0f / m_feel->pivots : m_turn / pace(1.0f / m_turn);
    const float dx = m_way.back().x - node.x, dz = m_way.back().z - node.z, far = std::sqrt(dx * dx + dz * dz);
    there = ask.ends ? far <= ask.near : rest < 2.5f && turned < kAligned;
    const float forwards = rest / kFast + turned * each;
    if (!ask.ends)
        return forwards;
    return std::max(0.0f, std::min(forwards, rest / kBack + (kPi - turned) * each) - ask.near / kFast);
}

// What is free beside it, up to kDriveRoom.
float NavmeshDriver::beside(const Node& node) const
{
    const float sin = std::sin(node.angle), cos = std::cos(node.angle);
    float room = kDriveRoom;
    for (std::size_t i = 0; i < m_lines.size(); ++i)
    {
        const Line& line = m_lines[i];
        room = std::min(room, apart(node.x + sin * m_front, node.z + cos * m_front, node.x - sin * m_rear, node.z - cos * m_rear,
                                    line.ax, line.az, line.bx, line.bz) - line.wide);
    }
    if (node.off > 0.0f)
        return 0.0f;
    for (int end = 0; end < 2; ++end)
        for (int side = -1; side < 2 && room > 0.0f; side += 2)
        {
            const float along = end ? -m_rear : m_front, x = node.x + sin * along, z = node.z + cos * along;
            dtPolyRef polygon = node.polygon;
            if (std::fabs(along) > 0.01f && ray(polygon, node.x, node.z, x, z) < 0.999f)
                return 0.0f;
            room = std::min(room, kDriveRoom * ray(polygon, x, z, x + cos * side * kDriveRoom, z - sin * side * kDriveRoom));
        }
    return std::max(0.0f, room);
}

bool NavmeshDriver::seen(const Node& node)
{
    const int x = static_cast<int>(std::floor(node.x / m_cell)), z = static_cast<int>(std::floor(node.z / m_cell));
    const int angle = static_cast<int>(std::floor((node.angle + kPi) * m_angles / (2.0f * kPi))) % m_angles;
    unsigned int key = (static_cast<unsigned int>(x) * 73856093u) ^ (static_cast<unsigned int>(z) * 19349663u)
        ^ (static_cast<unsigned int>(angle * 2 + (node.gear > 0)) * 83492791u);
    key = key ? key : 1;
    for (unsigned int i = key;; ++i)
    {
        unsigned int& place = m_seen[i & (m_seen.size() - 1)];
        if (place == key)
            return true;
        if (place)
            continue;
        place = key;
        return false;
    }
}

void NavmeshDriver::push(const DriveAsk& ask, const Node& node)
{
    Node next = node;
    bool there;
    const float guess = this->guess(ask, next, there);
    m_nodes.push_back(next);
    m_heap.push_back(std::make_pair(-(next.spent + guess * 1.1f), static_cast<int>(m_nodes.size()) - 1));
    std::push_heap(m_heap.begin(), m_heap.end());
}

// What passing so near to something is worth to it, in seconds. It never drives to the inch.
float NavmeshDriver::tight(const Node& node) const
{
    return m_shy * (node.bend != 0.0f ? 0.3f : 0.1f) * std::max(0.75f, node.length) * (1.0f - std::min(node.room, kKeeps) / kKeeps);
}

// The bend that brings it back onto its way some metres on. With that it gets there by one look where fixed bends would wriggle.
float NavmeshDriver::aims(const Node& node) const
{
    const float within = 9.0f;
    float ahead = within;
    Vec3 to = m_way.back();
    for (std::size_t i = node.leg; i + 1 < m_way.size(); ++i)
    {
        const float alongX = m_way[i + 1].x - m_way[i].x, alongZ = m_way[i + 1].z - m_way[i].z, length = m_lengths[i] - m_lengths[i + 1];
        if (length < 1e-3f)
            continue;
        const float far = i == static_cast<std::size_t>(node.leg)
            ? std::max(0.0f, std::min(length, ((node.x - m_way[i].x) * alongX + (node.z - m_way[i].z) * alongZ) / length)) : 0.0f;
        if (far + ahead <= length)
        {
            to.x = m_way[i].x + alongX * (far + ahead) / length;
            to.z = m_way[i].z + alongZ * (far + ahead) / length;
            break;
        }
        ahead -= length - far;
    }
    const float sin = std::sin(node.angle), cos = std::cos(node.angle), dx = to.x - node.x, dz = to.z - node.z, onwards = dx * sin + dz * cos;
    return onwards < 1.0f ? 0.0f : std::max(-1.0f, std::min(1.0f, 2.0f * (dx * cos - dz * sin) / (dx * dx + dz * dz) * m_turn));
}

// One bend and straight on to the end of the way, or a turn on the spot first.
bool NavmeshDriver::straight(const DriveAsk& ask, int from, int& last)
{
    const Node start = m_nodes[from];
    const Vec3& goal = m_way.back();
    const float sin = std::sin(start.angle), cos = std::cos(start.angle), dx = goal.x - start.x, dz = goal.z - start.z;
    const float ahead = dx * sin + dz * cos, right = dx * cos - dz * sin, side = right < 0.0f ? -1.0f : 1.0f;
    const Vec3& before = m_way[m_way.size() - 2];
    const float heading = std::atan2(goal.x - before.x, goal.z - before.z);
    for (int kind = 0; kind < (m_tracked ? 2 : 1); ++kind)
    {
        const float radius = kind ? 0.0f : m_turn;
        if (start.gear < 0 ? start.rolls > 1.0f : start.rolls > (kind ? 4.0f : m_feel->holds * radius))
            continue;
        const float a = right * side - radius, b = ahead, squared = a * a + b * b - radius * radius;
        if (squared < 0.01f)
            continue;                           // within the circle it turns on
        const float rest = std::sqrt(squared);
        float turned = std::atan2(b * radius + a * rest, b * rest - a * radius);
        if (turned < -0.01f)
            turned += 2.0f * kPi;
        turned = std::max(0.0f, turned);
        if (turned > kPi * 1.15f || (m_tracked && !kind && turned > 0.7f)
            || (!ask.ends && std::fabs(between(start.angle + turned * side - heading)) > kAligned))
            continue;
        const std::size_t count = m_nodes.size();
        Node node = start;
        node.before = from;
        const float bend = kind ? 0.0f : side / radius, arc = turned * radius, whole = kind ? 0.0f : arc;
        bool good = true;
        const int pieces = kind ? static_cast<int>(std::ceil(turned / 0.4f)) : static_cast<int>(std::ceil(whole / 1.5f));
        const int straights = static_cast<int>(std::ceil(std::max(0.0f, rest - (ask.ends ? ask.near * 0.5f : 0.0f)) / 1.5f));
        const float each = straights ? std::max(0.0f, rest - (ask.ends ? ask.near * 0.5f : 0.0f)) / straights : 0.0f;
        for (int i = 0; good && i < pieces + straights; ++i)
        {
            Node next = node;
            next.gear = 1;
            if (i < pieces && kind)
                next.angle = between(start.angle + side * turned * (i + 1) / pieces);
            else
                along(next.x, next.z, next.angle, i < pieces ? bend : 0.0f, i < pieces ? arc / pieces : each);
            next.rolls = 0.0f;
            next.bend = i >= pieces ? 0.0f : kind ? side * 1e3f : bend;
            next.length = i >= pieces ? each : kind ? 0.0f : arc / pieces;
            Check there;
            ++m_looked;
            good = check(node, next.x, next.z, next.angle, there);
            if (!good)
                break;
            next.polygon = there.polygon;
            next.excess = there.excess;
            next.off = there.off;
            next.room = beside(next);
            next.spent += (kind && i < pieces ? turned / pieces / m_feel->pivots : next.length / pace(next.bend))
                + (i || start.gear >= 0 ? 0.0f : m_feel->shifts) + tight(next);
            next.before = i ? static_cast<int>(m_nodes.size()) - 1 : from;
            m_nodes.push_back(next);
            node = next;
        }
        if (good)
        {
            last = static_cast<int>(m_nodes.size()) - 1;
            return true;
        }
        m_nodes.resize(count);
    }
    return false;
}

bool NavmeshDriver::plan(const DriveAsk& ask, DrivePlan& out)
{
    NavmeshSpot spot;
    out.steps.clear();
    out.whole = false;
    out.ends = ask.ends;
    const bool stands = this->stands(ask.from.at, spot, out.outside);
    begin(ask.hull, ask.things, ask.from.at, out.outside);
    if (!stands || ask.way.size() < 2)
        return false;
    around(ask);
    m_lengths.assign(m_way.size(), 0.0f);
    for (std::size_t i = m_way.size() - 1; i-- > 0;)
    {
        const float x = m_way[i + 1].x - m_way[i].x, z = m_way[i + 1].z - m_way[i].z;
        m_lengths[i] = m_lengths[i + 1] + std::sqrt(x * x + z * z);
    }

    Node start = Node();
    start.x = ask.from.at.x;
    start.z = ask.from.at.z;
    start.angle = std::atan2(ask.from.x, ask.from.z);
    start.polygon = spot.polygon;
    start.gear = static_cast<signed char>(ask.speed > 1.0f ? 1 : ask.speed < -1.0f ? -1 : ask.gear);
    start.rolls = std::fabs(ask.speed) > 1.0f ? ask.speed * ask.speed : 0.0f;
    start.before = -1;
    start.off = std::sqrt((spot.at.x - start.x) * (spot.at.x - start.x) + (spot.at.z - start.z) * (spot.at.z - start.z));
    start.off = start.off < 0.02f ? 0.0f : start.off;
    start.excess = 1e6f;
    if (start.off <= 0.0f)
    {
        Check here;
        check(start, start.x, start.z, start.angle, here);
        start.excess = here.excess;
    }

    // Where it comes out badly, once more and with a closer look: there are bends that leave no more than a hand's breadth.
    float spent = 1e9f, better = 1e9f;
    const bool found = search(ask, start, false, out, spent);
    int shifts = 0;
    for (std::size_t i = 1; i < out.steps.size(); ++i)
        shifts += out.steps[i].gear != out.steps[i - 1].gear;
    if (found && out.whole && shifts < 2)
        return true;
    DrivePlan fine;
    if (search(ask, start, true, fine, better) && (!found || fine.whole > out.whole || (fine.whole == out.whole && better < spent)))
    {
        out.steps.swap(fine.steps);
        out.whole = fine.whole;
        return true;
    }
    return found;
}

// `spent`: the seconds it takes, and what is left from where it ends.
bool NavmeshDriver::search(const DriveAsk& ask, const Node& start, bool fine, DrivePlan& out, float& spent)
{
    out.steps.clear();
    out.whole = false;
    m_nodes.clear();
    m_heap.clear();
    m_seen.assign(fine ? kSeenFine : kSeen, 0u);
    m_cell = fine ? 0.45f : 0.8f;
    m_angles = fine ? 72 : 36;
    m_turn = std::max(1.0f, ask.hull.turn * (fine || m_tracked ? 1.0f : 1.2f));         // something in hand to get back with
    m_shy = fine ? 0.3f : 1.0f;
    push(ask, start);
    const float length = std::max(1.5f, std::min(2.4f, m_turn * 0.26f)) * (fine ? 0.5f : 1.0f);
    const int most = m_looked + (fine ? kMostFine : kMost);
    m_nodes[0].room = beside(m_nodes[0]);
    int best = 0, last = -1, shot = -1;
    float nearest = 1e9f;
    for (int round = 0; !m_heap.empty() && m_looked < most; ++round)
    {
        if (shot >= 0 && -m_heap.front().first >= m_nodes[shot].spent)
            break;                              // nothing better to come
        std::pop_heap(m_heap.begin(), m_heap.end());
        const int rank = m_heap.back().second;
        m_heap.pop_back();
        Node node = m_nodes[rank];
        if (seen(node))
            continue;
        if (node.before >= 0)
        {
            Check there;
            ++m_looked;
            if (!check(m_nodes[node.before], node.x, node.z, node.angle, there))
                continue;
            node.polygon = there.polygon;
            node.excess = there.excess;
            node.off = there.off;
            unsigned short marks = 0;
            m_store.mesh()->getPolyFlags(there.polygon, &marks);
            node.room = beside(node);
            node.spent += (navmeshPrice(marks) - 1.0f) * length / kFast + tight(node);
            m_nodes[rank] = node;
        }
        bool there;
        const float rest = guess(ask, node, there);
        if (rest < nearest)
        {
            nearest = rest;
            best = rank;
        }
        if (there)
        {
            last = rank;
            break;
        }
        int end;
        if ((round < 3 || round % (fine ? 12 : 6) == 0) && straight(ask, rank, end) && (shot < 0 || m_nodes[end].spent < m_nodes[shot].spent))
            shot = end;
        const float kBends[] = {0.0f, -0.33f, 0.33f, -1.0f, 1.0f, aims(node)};
        for (int gear = 1; gear >= -1; gear -= 2)
            for (int i = 0; i < (gear > 0 && kBends[5] != 0.0f ? 6 : 5); ++i)
            {
                if (node.rolls > (gear != node.gear ? 1.0f : kBends[i] == 0.0f ? 1e6f : m_feel->holds * m_turn / std::fabs(kBends[i])))
                    continue;                   // it is too fast for that yet
                Node next = node;
                next.before = rank;
                next.rolls = std::max(0.0f, node.rolls - 2.0f * m_feel->brakes * length);
                next.gear = static_cast<signed char>(gear);
                next.bend = kBends[i] / m_turn;
                next.length = length;
                along(next.x, next.z, next.angle, next.bend, gear * length);
                // A bend costs it the speed it has to lose for it, and has to gather again.
                const float had = node.before < 0 ? std::max(2.0f, std::fabs(ask.speed)) : std::fabs(node.bend) > 1.0f ? 2.0f : pace(node.bend);
                next.spent += (gear > 0 ? length / pace(next.bend) : 1.4f * length / kBack) + (node.gear && node.gear != gear ? m_feel->shifts : 0.0f)
                    + (gear > 0 ? 0.12f * std::max(0.0f, had - pace(next.bend)) : 0.0f)
                    + 0.04f * std::fabs(next.bend - (std::fabs(node.bend) > 1.0f ? 0.0f : node.bend)) * m_turn;
                push(ask, next);
            }
        for (int side = -1; m_tracked && node.rolls < 4.0f && side < 2; side += 2)
        {
            Node next = node;
            next.before = rank;
            next.gear = node.gear ? node.gear : 1;
            next.bend = side * 1e3f;
            next.rolls = 0.0f;
            next.length = 0.0f;
            next.angle = between(node.angle + side * 0.35f);
            next.spent += 0.35f / m_feel->pivots + (node.bend == next.bend ? 0.0f : 0.6f);
            push(ask, next);
        }
    }
    last = last >= 0 ? last : shot;
    out.whole = last >= 0;
    last = last >= 0 ? last : best;
    spent = m_nodes[last].spent + (out.whole ? 0.0f : nearest);
    if (last <= 0)
        return false;
    for (int i = last; i >= 0; i = m_nodes[i].before)
    {
        const Node& node = m_nodes[i];
        DriveStep step;
        step.pose.at.x = node.x;
        step.pose.at.y = m_height;
        step.pose.at.z = node.z;
        step.pose.x = std::sin(node.angle);
        step.pose.z = std::cos(node.angle);
        step.gear = node.gear;
        step.bend = node.bend;
        step.length = node.length;
        step.room = node.room;
        Vec3 on;
        if (!dtStatusFailed(m_query.closestPointOnPoly(node.polygon, &step.pose.at.x, &on.x, 0)))
            step.pose.at.y = on.y;
        out.steps.push_back(step);
    }
    std::reverse(out.steps.begin(), out.steps.end());
    out.steps[0].gear = out.steps[1].gear;
    out.steps[0].bend = out.steps[1].bend;
    return true;
}

// ---- along it

float driveStop(const DriveFeel& feel, float speed)
{
    return std::fabs(speed) < feel.creeps ? 0.0f : std::max(-1.0f, std::min(1.0f, -speed * 0.5f));
}

void DriveFollower::take(const DrivePlan& plan)
{
    m_plan = plan;
    m_at = 0;
    m_left = 0.0f;
    m_off = 0.0f;
    m_gear = plan.steps.size() > 1 ? plan.steps[1].gear : 1;
    // How it turns over some six metres: what it may go at does not depend on a twitch.
    const std::vector<DriveStep>& steps = m_plan.steps;
    m_bends.assign(steps.size(), 0.0f);
    for (std::size_t i = 1; i < steps.size(); ++i)
    {
        std::size_t from = i, to = i;
        float turned = steps[i].bend * steps[i].length, length = steps[i].length;
        const bool spins = std::fabs(steps[i].bend) > 1.0f;
        while (!spins && length < 6.0f && (from > 1 || to + 1 < steps.size()))
        {
            const bool before = from > 1 && steps[from - 1].gear == steps[i].gear && std::fabs(steps[from - 1].bend) <= 1.0f;
            const bool after = to + 1 < steps.size() && steps[to + 1].gear == steps[i].gear && std::fabs(steps[to + 1].bend) <= 1.0f;
            if (!before && !after)
                break;
            if (before)
            {
                --from;
                turned += steps[from].bend * steps[from].length;
                length += steps[from].length;
            }
            if (after)
            {
                ++to;
                turned += steps[to].bend * steps[to].length;
                length += steps[to].length;
            }
        }
        m_bends[i] = spins || length < 0.1f ? steps[i].bend : turned / length;
    }
}

// Its tracks turn it only when they run, and the other way round when they run backwards. So it goes round a small circle; where
// there is no room for one it goes to and fro, which takes a second each time.
void DriveFollower::pivot(const DriveState& state, float wrong, std::size_t end, float& throttle, float& turn)
{
    const std::vector<DriveStep>& steps = m_plan.steps;
    float room = kDriveRoom;
    for (std::size_t i = m_at; i <= end; ++i)
        room = std::min(room, steps[i].room);
    const float x = state.pose.at.x - steps[m_at].pose.at.x, z = state.pose.at.z - steps[m_at].pose.at.z, far = std::sqrt(x * x + z * z);
    if (m_spins == 0.0f)
        m_spins = std::fabs(state.speed) > 0.3f ? (state.speed > 0.0f ? 1.0f : -1.0f) : end + 1 < steps.size() ? static_cast<float>(steps[end + 1].gear) : 1.0f;
    if (far > (room < kDriveRoom ? 0.4f + room : 2.6f) && (x * state.pose.x + z * state.pose.z) * m_spins > 0.3f * far)
        m_spins = -m_spins;
    throttle = m_spins;
    turn = (wrong > 0.0f ? 1.0f : -1.0f) * throttle;
}

// Goes on to the step it is at, and says how many metres past it.
float DriveFollower::pass(const DrivePose& pose, std::size_t end)
{
    const std::vector<DriveStep>& steps = m_plan.steps;
    for (;; ++m_at)
    {
        const DriveStep &from = steps[m_at], &to = steps[m_at + 1];
        const float alongX = to.pose.at.x - from.pose.at.x, alongZ = to.pose.at.z - from.pose.at.z, squared = alongX * alongX + alongZ * alongZ;
        const float share = squared > 1e-6f ? ((pose.at.x - from.pose.at.x) * alongX + (pose.at.z - from.pose.at.z) * alongZ) / squared : 1.0f;
        if (share < 1.0f || m_at + 1 >= end)
            return share * to.length;
    }
}

// The last step of those it takes without a shift of gear or a turn on the spot.
std::size_t DriveFollower::sameWay() const
{
    const std::vector<DriveStep>& steps = m_plan.steps;
    std::size_t end = m_at + 1;
    while (end + 1 < steps.size() && steps[end + 1].gear == steps[m_at + 1].gear
           && (std::fabs(steps[end + 1].bend) > 1.0f) == (std::fabs(steps[m_at + 1].bend) > 1.0f))
        ++end;
    return end;
}

bool DriveFollower::shifts() const { return m_at + 1 < m_plan.steps.size() && sameWay() + 1 < m_plan.steps.size(); }

bool DriveFollower::follow(const DriveHull& hull, const DriveState& state, float fastest, float seconds, float& throttle, float& turn)
{
    const std::vector<DriveStep>& steps = m_plan.steps;
    const DriveFeel& feel = hull.feel();
    throttle = turn = 0.0f;
    const float speed = std::fabs(state.speed), facing = std::atan2(state.pose.x, state.pose.z);
    while (m_at + 1 < steps.size())
    {
        const bool pivots = std::fabs(steps[m_at + 1].bend) > 1.0f;
        const std::size_t end = sameWay();
        m_gear = steps[end].gear;
        m_left = 0.0f;
        for (std::size_t i = end + 1; i < steps.size(); ++i)
            m_left += steps[i].length;
        if (pivots)
        {
            const float wrong = between(std::atan2(steps[end].pose.x, steps[end].pose.z) - facing), coming = state.yaw * feel.lags;
            m_off = 0.0f;
            if (std::fabs(wrong) < 0.12f || (std::fabs(wrong) < 0.5f && wrong * coming > 0.0f && std::fabs(coming) >= std::fabs(wrong)))
            {
                m_at = end;
                continue;
            }
            if (fastest < kStays)
                throttle = driveStop(feel, state.speed);
            else
                pivot(state, wrong, end, throttle, turn);
            return true;
        }
        m_spins = 0.0f;
        const float done = pass(state.pose, end);
        float left = steps[m_at + 1].length - done;
        for (std::size_t i = m_at + 2; i <= end; ++i)
            left += steps[i].length;
        m_left += left;
        if (left < 0.25f + 0.1f * speed)
        {
            m_at = end;
            continue;
        }
        // Where it should be, and by how much it is to the right of that and turned to the right.
        const DriveStep &from = steps[m_at], &to = steps[m_at + 1];
        const float gear = static_cast<float>(m_gear);
        float x = from.pose.at.x, z = from.pose.at.z, angle = std::atan2(from.pose.x, from.pose.z);
        along(x, z, angle, to.bend, gear * done);
        const float right = (state.pose.at.x - x) * std::cos(angle) - (state.pose.at.z - z) * std::sin(angle), turned = between(facing - angle);
        m_off = std::fabs(right);

        // The bend where it will be by the time its wheels have turned, and how fast it may go for those after that.
        const float ahead = speed * 0.45f, smooth = std::max(0.0f, std::min(1.0f, (speed - 4.0f) / 5.0f));
        float bend = 0.0f, far = -done, wanted = fastest;
        for (std::size_t i = m_at + 1; i <= end; ++i)
        {
            const DriveStep& step = steps[i];
            if (far <= ahead)
                bend = step.bend + (m_bends[i] - step.bend) * smooth;
            const float begins = std::max(0.0f, far - ahead);
            const float room = std::min(step.room, steps[i - 1].room) / kDriveRoom;
            const float turns = std::fabs(m_bends[i]);
            const float may = std::min(std::sqrt(feel.bends / std::max(turns, 1e-3f)),
                                       room >= 1.0f ? 1e3f : turns > 0.04f ? 1.5f + 8.5f * room : 3.0f + 9.0f * room);
            wanted = std::min(wanted, std::sqrt(may * may + 2.0f * feel.stops * begins));
            far += step.length;
        }
        // To its end it has to stand, or to be slow enough to know how it goes on by then.
        wanted = std::min(wanted, std::sqrt(2.0f * feel.stops * std::max(0.0f, left - 0.2f)) + 0.4f);
        // Beside it, or not facing as it should: that matters where something stands near.
        float spare = kDriveRoom, near = 0.0f;
        for (std::size_t i = m_at; i <= end && near < 8.0f; ++i)
        {
            spare = std::min(spare, steps[i].room);
            near += steps[i].length;
        }
        const bool open = spare >= kDriveRoom;
        wanted = std::min(wanted, m_off > (open ? 1.6f : 0.3f + 0.6f * spare) ? 4.0f : std::fabs(turned) > 0.4f ? (open ? 7.0f : 4.0f) : 1e3f);
        wanted = std::min(wanted, m_gear < 0 ? kBack + 1.0f : 1e3f);

        const float reach = std::max(2.0f, std::min(8.0f, 1.4f + 0.45f * speed));
        const float wheel = bend - right / (reach * reach) - 2.0f * gear * turned / reach;
        if (hull.tracked)
        {
            const float turning = std::max(-feel.pivots, std::min(feel.pivots, std::max(speed, 2.0f) * gear * wheel));
            turn = std::max(-1.0f, std::min(1.0f, (turning + feel.lags * (turning - state.yaw)) * gear));
            if (std::fabs(turned) > 0.9f)
                wanted = std::min(wanted, 1.5f);
        }
        else
        {
            // It turns some time after its wheels: what it lacks it gets on top.
            const float lacks = speed > 2.5f ? feel.lags * (wheel - state.yaw / state.speed) : 0.0f;
            turn = std::max(-1.0f, std::min(1.0f, (wheel + lacks) * hull.turn));
        }
        // What keeps it at that speed: tracks take most of the throttle only to run at all, and stop it when they get less. It
        // rolls out rather than brake for little.
        const float slow = wanted - state.speed * gear, holds = std::min(feel.idles, wanted * feel.rolls);
        throttle = std::max(-1.0f, std::min(1.0f, holds + slow * feel.gains));
        if (throttle < 0.0f && (slow > -0.8f || speed < feel.creeps))
            throttle = 0.0f;
        const float lifted = std::max(0.0f, std::min(seconds, 0.2f));
        const bool stays = throttle > 0.0f && state.speed * gear < 0.3f * wanted && speed < 1.0f;
        m_lifts = stays ? std::min(1.0f, m_lifts + lifted * 1.5f) : std::max(0.0f, m_lifts - lifted * 3.0f);
        if (throttle > 0.0f)
            throttle = std::min(1.0f, throttle + m_lifts);
        if (m_gear < 0 && throttle > 0.0f && state.speed > -0.5f)
            throttle = std::max(throttle, feel.reverses);
        throttle *= gear;
        // It does not set off before its wheels stand where they have to.
        const float most = std::max(0.0f, std::min(seconds, 0.2f)) / feel.steers;
        m_wheels += std::max(-most, std::min(most, turn - m_wheels));
        if (!hull.tracked && speed < 1.0f && std::fabs(turn - m_wheels) > 0.3f && throttle * gear > 0.0f)
            throttle = 0.0f;
        if (feel.runs > 0.0f && wanted > 1.0f && std::fabs(turn) > 0.5f && throttle * gear > -0.1f && throttle * gear < feel.runs && speed < 3.0f)
            throttle = feel.runs * gear;        // its tracks turn it only when they run
        return true;
    }
    return false;
}

} // namespace ai
} // namespace hfe
} // namespace dice
