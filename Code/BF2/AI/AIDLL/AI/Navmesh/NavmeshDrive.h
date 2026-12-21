// [CHOSEN, not recovered] docs/navmesh.md. How a vehicle gets along its way: bends it can drive, backing up where there is no
// other way, round others that stand there. NavmeshDriver looks for that a stretch ahead, on any thread; DriveFollower keeps
// the vehicle on it, frame by frame.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHDRIVE_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHDRIVE_H

#include <vector>

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "NavmeshContract.h"
#include "NavmeshStore.h"

namespace dice {
namespace hfe {
namespace ai {

// How a vehicle answers to its controls, as measured in the game. Nothing else in this code depends on how the engines work: who
// changes those measures this again (docs/navmesh.md says how), and leaves the rest alone.
struct DriveFeel
{
    float bends, holds;                 // what a bend may pull, and what it can take: metres per square second
    float stops, brakes;                // what it loses when he brakes in time, and when he has to: metres per square second
    float shifts;                       // seconds to stop and go the other way
    float pivots;                       // radians a second on the spot, with tracks
    float steers;                       // seconds its wheels take from the middle to one side
    float lags;                         // seconds until it turns the way they stand
    float rolls;                        // the throttle that keeps it at a speed, for each metre a second of it
    float idles;                        // but no more than that
    float gains;                        // the throttle on top for each metre a second it lacks
    float runs;                         // the throttle its tracks need to turn it at all
    float reverses;                     // the throttle that puts it into its reverse gear
    float creeps;                       // metres a second: slower than that its brakes hold it only without any throttle
    float presses;                      // seconds it may take to get under way
};
extern const DriveFeel kWheels, kTracks;

// What turns is the point over its rear axle, or the middle of its tracks: every place here is that of this point.
struct DriveHull
{
    float front, rear, half;            // metres from it to the ends and to the sides
    float turn;                         // radius of its tightest bend
    bool tracked;                       // turns on the spot, with the throttle open

    const DriveFeel& feel() const { return tracked ? kTracks : kWheels; }
};

struct DrivePose
{
    Vec3 at;
    float x, z;                         // the way it faces, level, of length 1
};

struct DriveThing                       // another vehicle that stands there
{
    DrivePose pose;
    float front, rear, half;
};

struct DriveStep
{
    DrivePose pose;
    int gear;                           // how it got there from the one before: 1 forwards, -1 backwards
    float bend;                         // by which bend, 1 / metres, to the right for who faces that way; over 1 on the spot
    float length;                       // and how many metres
    float room;                         // what is free beside it there, metres, no more than kDriveRoom
};

const float kDriveRoom = 1.2f;
const float kDriveReach = 12.0f;        // metres beside the mesh it still gets back onto it from

struct DriveAsk
{
    DriveHull hull;
    DrivePose from;
    float speed;                        // metres a second the way it faces: it takes no bend and no shift before it has slowed down
    int gear;                           // it is in, 0 for standing there: the other one costs it time
    std::vector<Vec3> way;              // on from where it is
    bool ends;                          // at its last point, or so near to it. Else the way goes on from there
    float near;
    std::vector<DriveThing> things;
    bool waits = false;                 // it has found nothing just before and stands there: the answer takes longer, and may
};

struct DrivePlan
{
    std::vector<DriveStep> steps;       // the first one is where it started
    bool whole = false;                 // it gets to the end of what was asked for
    bool ends = false;                  // and that is the end of the way
    bool outside = false;               // it starts outside the combat area, and may lead through what lies there
};

class NavmeshDriver
{
public:
    // `radius`: what that mesh keeps from everything.
    NavmeshDriver(const NavmeshStore& store, const dtNavMeshQuery& query, float radius);

    // False when it cannot move at all.
    bool plan(const DriveAsk& ask, DrivePlan& out);
    int looked() const { return m_looked; }             // how many poses it took
    // Whether it stands outside the combat area. What lies there is closed to everybody else.
    bool isOutside(const Vec3& at) const;
    // Whether it fits there as it stands, `outside`: be it outside the combat area. `excess`: the metres of it that do not.
    bool fits(const DriveHull& hull, const DrivePose& pose, const std::vector<DriveThing>& things, bool outside, float* excess = 0);

private:
    struct Node
    {
        float x, z, angle;
        dtPolyRef polygon;
        float spent;                    // seconds
        float excess, off;              // metres of it that stick out of the mesh or into others; its middle beside the mesh
        float bend, length;
        float rolls;                    // metres a second it still has there at least, squared, from before it was asked
        float room;                     // free beside it
        int before;
        short leg;                      // of the way it is on
        signed char gear;
    };
    struct Check
    {
        dtPolyRef polygon;
        float excess, off;
    };
    struct Line { float ax, az, bx, bz, wide, height; };        // a thing, from end to end

    struct Place { Vec3 at; dtPolyRef polygon; float spent; int before; bool done; };

    bool stands(const Vec3& at, NavmeshSpot& spot, bool& outside) const;
    void begin(const DriveHull& hull, const std::vector<DriveThing>& things, const Vec3& at, bool outside);
    bool nearest(const Vec3& at, float reach, float up, float down, NavmeshSpot& spot) const;
    void around(const DriveAsk& ask);
    bool sees(const Place& from, const Place& to, unsigned int within) const;
    bool check(const Node& from, float x, float z, float angle, Check& out) const;
    float ray(dtPolyRef& polygon, float ax, float az, float bx, float bz) const;       // how much of it lies on the mesh
    float into(float x, float z, float sin, float cos) const;
    float left(const DriveAsk& ask, Node& node, float& wrong) const;    // metres of the way, and how far off its heading is
    float guess(const DriveAsk& ask, Node& node, bool& there) const;
    float pace(float bend) const;       // metres a second through it
    float beside(const Node& node) const;
    float tight(const Node& node) const;
    float aims(const Node& node) const;
    bool straight(const DriveAsk& ask, int from, int& last);
    void push(const DriveAsk& ask, const Node& node);
    bool seen(const Node& node);
    bool search(const DriveAsk& ask, const Node& start, bool fine, DrivePlan& out, float& spent);

    const NavmeshStore& m_store;
    const dtNavMeshQuery& m_query;
    const float m_radius;
    dtQueryFilter m_ground;
    bool m_outside;                     // the combat area: what lies there is open to it
    float m_height;
    float m_front, m_rear, m_turn;      // of the line along its middle
    float m_shy;                        // of passing near to something
    bool m_tracked;
    const DriveFeel* m_feel;
    std::vector<Line> m_lines;
    std::vector<Vec3> m_way;            // what was asked for, round the things that stand on it
    std::vector<float> m_lengths;       // of the way from each of its points on
    std::vector<Node> m_nodes;
    std::vector<std::pair<float, int> > m_heap;
    std::vector<unsigned int> m_seen;
    float m_cell;                       // metres: two poses in the same one, facing the same way, are one to it
    int m_angles;
    int m_looked;
};

struct DriveState
{
    DrivePose pose;
    float speed;                        // metres a second the way it faces
    float yaw;                          // radians a second, to the right
};

// The throttle that stops it. Its brakes grip while it is told to go the other way, and once it is slow only when it is told
// nothing at all (CarEngine::applyBrakes): with a little of the other way it rolls on for good.
float driveStop(const DriveFeel& feel, float speed);

class DriveFollower
{
public:
    DriveFollower() : m_at(0), m_left(0.0f), m_off(0.0f), m_gear(1), m_spins(0.0f), m_wheels(0.0f), m_lifts(0.0f) {}
    void take(const DrivePlan& plan);
    void drop() { m_plan.steps.clear(); m_at = 0; }
    bool has() const { return m_plan.steps.size() > 1; }
    const DrivePlan& plan() const { return m_plan; }
    std::size_t at() const { return m_at; }

    // What to press. `fastest`: metres a second; `seconds`: since the last time. False once it is at the end.
    bool follow(const DriveHull& hull, const DriveState& state, float fastest, float seconds, float& throttle, float& turn);
    float left() const { return m_left; }               // metres to the end
    bool shifts() const;                                // it goes the other way, or turns on the spot, before that
    float off() const { return m_off; }                 // beside it
    int gear() const { return m_gear; }

private:
    void pivot(const DriveState& state, float wrong, std::size_t end, float& throttle, float& turn);
    float pass(const DrivePose& pose, std::size_t end);
    std::size_t sameWay() const;

    DrivePlan m_plan;
    std::vector<float> m_bends;         // around each step, without its little corrections
    std::size_t m_at;                   // the step it has passed
    float m_left, m_off;
    int m_gear;
    float m_spins;                      // which way its tracks run while it turns on the spot, 0 before
    float m_wheels;                     // where they should be by now, -1 to 1
    float m_lifts;                      // the throttle it takes on top to get under way, uphill or off a wall
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
