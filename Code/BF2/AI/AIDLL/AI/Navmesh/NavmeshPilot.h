// [CHOSEN, not recovered] docs/navmesh.md. Who sits at the wheel: takes a way over the mesh stretch by stretch, gives way to
// others, and backs off from what he runs into. Knows nothing of the engine: he is told where he is and says what to press.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHPILOT_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHPILOT_H

#include <vector>

#include "NavmeshContract.h"
#include "NavmeshDrive.h"

namespace dice {
namespace hfe {
namespace ai {

class NavmeshWays;

struct DriveOther                       // another vehicle near him
{
    DriveThing thing;
    float speedX, speedZ;
    unsigned int who;                   // drives it, 0 for nobody
};

struct PilotView
{
    unsigned int who;                   // he himself, as the others know him
    DriveHull hull;
    DriveState state;
    std::vector<DriveOther> others;
    float fastest;                      // metres a second
    float near;                         // metres from the end of the way that will do
    double time;                        // seconds
};

class NavmeshPilot
{
public:
    enum Answer
    {
        Goes,
        Waits,                          // for how he gets on from here, or for somebody to pass
        Blocked,                        // nothing leads on, for seconds already
        Arrived,
        Elsewhere,                      // he needs a new way: from now on his own lead round the place he does not get through
        Lost                            // he has tried all there is
    };

    NavmeshPilot();
    // `elsewhere`: to another place than the one before. Unless it leads through where he does not get on, he begins afresh.
    void take(const std::vector<WayPoint>& way, bool elsewhere = false);
    void drop();                        // somebody else has had the wheel
    bool has() const { return m_way.size() > 1; }
    // `key`: under which he asks `ways`, his own as long as he drives.
    Answer drive(NavmeshWays& ways, unsigned int key, const PilotView& view, float& throttle, float& turn);

    float left() const { return m_left; }               // metres of the way
    float off() const { return m_off; }                 // metres beside it
    std::size_t leg() const { return m_leg; }           // between this point of it and the next
    const DriveFollower& follower() const { return m_follower; }
    int bumps() const { return m_bumps; }               // how often he ran into something the mesh does not know

private:
    void ask(NavmeshWays& ways, unsigned int key, const PilotView& view);
    void question(const NavmeshWays& ways, const PilotView& view, DriveAsk& ask) const;
    void progress(const DrivePose& pose);
    float yield(const PilotView& view) const;
    void inTheWay(const PilotView& view, std::vector<DriveThing>& out) const;
    bool isOpen(const NavmeshWays& ways, const PilotView& view) const;
    void fails(const PilotView& view);
    Answer goOn(NavmeshWays& ways, unsigned int key, const PilotView& view, float& throttle, float& turn);
    Vec3 ahead(const DriveHull& hull) const;
    unsigned int before(const PilotView& view) const;
    void feel(const NavmeshWays& ways, const PilotView& view, float throttle, float seconds);
    float beside(const Vec3& at) const;

    struct Bump
    {
        DriveThing thing;
        double until;
    };

    std::vector<Vec3> m_way;
    std::size_t m_leg;                  // of the way he is on
    float m_left, m_off;
    DriveFollower m_follower;
    bool m_asks, m_last;                // a stretch is being looked for; the one he is on ends the way
    bool m_anew, m_stale;               // he needs one of a new way at once; the one being looked for is of the way before
    double m_looked, m_still;           // when he last looked ahead; since when he presses in vain
    double m_failed;                    // since when he does not get on, whatever he tries in vain
    Vec3 m_place;                       // where that was
    double m_held;                      // the same, wherever else he is sent meanwhile
    Vec3 m_heldAt;
    Vec3 m_closed;                      // what is in front of him on his way meanwhile
    double m_shunned;                   // when he last asked for a way round such a place
    int m_shuns;                        // how often, one soon after the other
    double m_next, m_delay;             // not before then he asks once more; how long he has waited for that the last time
    Vec3 m_asked;                       // where he was when he last asked in vain
    double m_drove;                     // when he last had the wheel
    double m_planned;                   // when he last had an answer
    DrivePose m_stood;                  // where he was when he began to press
    float m_pressed, m_pushed;          // which way, and for how many seconds
    double m_pushes;                    // when he last did
    double m_behind;                    // when somebody at the wheel last stood in front of him
    std::vector<Bump> m_hits;
    int m_bumps;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
