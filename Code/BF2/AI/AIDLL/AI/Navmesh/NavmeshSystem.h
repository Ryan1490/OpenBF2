// [CHOSEN, not recovered] docs/navmesh.md. The navigation mesh of the running level: read from disk or made when the level is
// loaded, cut to the running layer, kept in step with what stands in it. On under aiSettings.navigationSystem Advanced.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHSYSTEM_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHSYSTEM_H

#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "NavmeshBuilder.h"
#include "NavmeshJobs.h"
#include "NavmeshScene.h"
#include "NavmeshSettings.h"
#include "NavmeshStore.h"
#include "NavmeshView.h"
#include "NavmeshWays.h"

namespace dice {
namespace hfe {
namespace ai {

struct NavmeshPiece;

class NavmeshSystem
{
public:
    // The engine loads the AI library with each level, and this with it.
    static NavmeshSystem& instance();

    // Set by the mod's and the level's AI files, before the level is loaded.
    NavmeshSettings settings;
    void select(const std::string& name);           // Legacy or Advanced
    bool isAdvanced() const { return m_advanced; }
    void set(const std::string& name, const std::string& value);
    void shut(const Vec3& at, float radius);
    void addWay(const Vec3& from, const Vec3& to, const std::string& crossing, bool bothWays);
    // Has the server go through its rotation to make the mesh of every level.
    void prepareRotation();

    // Shows the mesh of one body this far around the player of this machine, 0 to stop.
    void show(float distance, const std::string& body);
    void draw();

    void levelLoaded();
    void update();
    // Before the library goes: no thread may outlive it.
    void stop();

    bool isReady() const { return m_ready; }
    const NavmeshStore& store(int body) const { return m_stores[body]; }
    const NavmeshScene& scene() const { return *m_scene; }
    // Those of the soldiers.
    NavmeshWays& ways() { return m_ways; }
    // Somebody gets onto that ladder (-1: it was not meant), or cannot. One that nobody gets onto leaves the ways.
    void climbs(int ladder, bool up, bool good);
    // Somebody asked for a way that does not exist. Who wants something there asks again and again: it is said once in a while.
    void noWay(unsigned int who, const Vec3& from, const Vec3& to);
    // A ledge, a roof, a pool nothing leads out of. Somebody has been in one too long.
    bool isTrap(const Vec3& at) const;
    void trapped(unsigned int who, const Vec3& at);
    // Goes up whenever a square changes.
    unsigned int version() const { return m_version; }
    // The zone of the level's own business: the one most flags touch. -1 for none.
    int mainZone(int body) const { return m_main[body]; }

private:
    NavmeshSystem();
    NavmeshSystem(const NavmeshSystem&);
    NavmeshSystem& operator=(const NavmeshSystem&);

    typedef std::shared_ptr<const NavmeshAdditions> Additions;
    struct Square
    {
        int layer, x, z;
        Additions additions;
        NavmeshTile tiles[kNavmeshBodies];
        bool good;

        Square() : layer(0), x(0), z(0), good(false) {}
    };
    typedef std::vector<std::shared_ptr<Square> > Squares;
    struct Order                        // a square that is made again while the game goes on
    {
        std::shared_ptr<Square> square;
        unsigned int job;
        double asked, due;              // it takes its place then, in every replay of the game: no sooner and no later
    };

    void load();
    // `whole`: not one square is missing.
    bool make(std::vector<NavmeshPiece>& pieces, int threads, bool& whole);
    void limit(Squares& cut);
    // What stands there now. True when it changed; `low` and `high` bound each change.
    bool look(std::vector<NavmeshBox>& changes);
    void touch(const std::vector<NavmeshBox>& changes, Squares& out) const;
    void build(Square& square) const;
    void take(const Squares& squares);
    void setWays();
    void layWays();
    void report();
    void note();
    void dump();
    void say(const char* format, ...);

    bool m_advanced, m_ready, m_tried, m_goesOn, m_prepares;
    INavmeshWorld* m_world;
    std::unique_ptr<NavmeshScene> m_scene;
    std::unique_ptr<NavmeshBuilder> m_builder;
    NavmeshStore m_stores[kNavmeshBodies];
    NavmeshWays m_ways;
    int m_main[kNavmeshBodies];
    unsigned int m_version;

    // What the running layer adds.
    std::vector<NavmeshClosure> m_closures;
    std::vector<NavmeshJoin> m_joins;
    std::vector<NavmeshLimit> m_limits;
    std::vector<NavmeshShape> m_shapes;
    std::vector<std::shared_ptr<const NavmeshShape> > m_shared;
    struct Thing
    {
        std::vector<NavmeshSolid> solids;
        NavmeshBox box;
        bool boxed;

        Thing() : boxed(false) {}
    };
    std::map<unsigned int, Thing> m_things;
    Additions m_additions;
    double m_nextLook, m_nextNote;

    NavmeshView m_view;
    float m_shown;                              // metres, 0 for not at all
    int m_shownBody;

    NavmeshWorker m_worker;
    std::deque<Order> m_orders;
    NavmeshLadderTries m_tries;
    int m_climbed, m_missed, m_brushed, m_trapped;
    std::vector<Vec3> m_homes;                  // the flags and the spawn points of the running layer
    Vec3 m_refused;                             // the last place nobody gets to, and when it was said
    double m_saidRefused;
    int m_looks, m_changes, m_remade;
    double m_lookTime, m_longestLook, m_waited; // milliseconds; the last for squares that were due
    void* m_log;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
