// [CHOSEN, not recovered] docs/navmesh.md. Ways over the mesh of one body. The searches run on threads of their own. Whoever
// asks is answered a fixed number of frames later, never sooner, so that the same game can be played over again.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHWAYS_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHWAYS_H

#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "NavmeshContract.h"
#include "NavmeshStore.h"

namespace dice {
namespace hfe {
namespace ai {

struct NavmeshWaysStats
{
    int asked, found, none;
    int repeated;                       // of the latter those refused just before
    int polygons;                       // looked at by all of them
    double microseconds, worst;         // on the threads
    double waited;                      // microseconds the game has waited for an answer that was due
};

class NavmeshWays
{
public:
    enum Answer { Searching, Found, None };

    NavmeshWays();
    ~NavmeshWays();

    // `threads` 0: on the calling one. The store must not change while this is open, except between rest() and changed().
    void open(const NavmeshStore& store, int threads, int perFrame);
    void close();
    bool isOpen() const { return m_store != 0; }

    // The way from one place to another, both within reach of the mesh. Ask again with the same `who` until it is not
    // Searching; another goal begins anew. The first point is the one he starts from.
    Answer ask(unsigned int who, const Vec3& from, const Vec3& to, std::vector<WayPoint>& way);
    void forget(unsigned int who);
    // Once a frame.
    void update();
    // Waits until nobody reads the store; changed() afterwards.
    void rest();
    void changed();

    // ---- answered at once, for the thread of the game

    // The floor somebody stands on whose feet are at `at`.
    bool under(const Vec3& at, NavmeshSpot& out) const;
    // The coast of that floor, or of the water he swims in: -1 for none. `outside`: of the combat area.
    int coastUnder(const Vec3& at, bool& outside) const;
    // Straight on along the floors from a place on the mesh: where that ends, and whether it is `to`. `upright`: not where he
    // would have to duck, nor along a drop.
    bool straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end) const;
    // Whether he gets to that zone by stepping off what he stands on.
    bool steps(const Vec3& from, int zone) const;

    NavmeshWaysStats stats;             // since the caller last cleared them

private:
    NavmeshWays(const NavmeshWays&);
    NavmeshWays& operator=(const NavmeshWays&);

    struct Refusal
    {
        Vec3 from, to;
        unsigned int frame;
    };
    struct Search
    {
        Vec3 from, to;
        std::vector<WayPoint> way;
        bool found, done;               // `done` under the lock
        bool repeated;                  // refused just before, and not looked for again
        int polygons;
        double microseconds;
        unsigned int due;               // the frame it is answered in, 0 while it waits for its turn
        unsigned int asked;             // the frame somebody last asked for it
    };
    class Walker;
    typedef std::shared_ptr<Search> Task;

    void hand(const Task& search);
    void solve(Walker& walker, Search& search) const;
    bool help();
    void wait(const Search& search);
    void run();

    const NavmeshStore* m_store;
    std::vector<unsigned int> m_first;          // by square, the rank of its first room
    unsigned int m_rooms;
    unsigned int m_frame;
    int m_perFrame, m_handed;
    std::map<unsigned int, Task> m_searches;    // by who
    std::map<unsigned int, Refusal> m_refusals;
    std::deque<Task> m_waiting;                 // for their turn
    std::unique_ptr<Walker> m_own;

    std::vector<std::thread> m_threads;
    std::mutex m_lock;
    std::condition_variable m_wake, m_ready;
    std::deque<Task> m_jobs;
    int m_busy;
    bool m_ends;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
