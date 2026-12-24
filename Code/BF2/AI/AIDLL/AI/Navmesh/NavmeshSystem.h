// [CHOSEN, not recovered] docs/navmesh.md. The navigation mesh of the running level: read from disk or made when the level is
// loaded, cut to the running layer, kept in step with what stands in it. On under aiSettings.navigationSystem Advanced.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHSYSTEM_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHSYSTEM_H

#include <deque>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "NavmeshEdits.h"
#include "NavmeshJobs.h"
#include "NavmeshModel.h"
#include "NavmeshView.h"
#include "NavmeshWays.h"

namespace dice {
namespace hfe {
namespace ai {

class NavmeshSystem : public NavmeshModel
{
public:
    // The engine loads the AI library with each level, and this with it.
    static NavmeshSystem& instance();

    // Set by the mod's and the level's AI files, before the level is loaded; a change by hand also while it runs.
    void select(const std::string& name);           // Legacy or Advanced
    bool isAdvanced() const { return m_advanced; }
    void set(const std::string& name, const std::string& value);
    void edit(const std::string& command, const std::vector<std::string>& values);
    // Has the server go through its rotation to give every level without one a mesh of its own; those named, one more.
    void prepareRotation(const std::vector<std::string>& named);
    // Shows the mesh of one body this far around the player of this machine, 0 to stop.
    void show(float distance, const std::string& body);
    void draw();

    void levelLoaded();
    void update();
    // Before the library goes: no thread may outlive it.
    void stop();

    bool isReady() const { return m_ready; }
    NavmeshWays& ways(int body = BodySoldier) { return m_ways[body]; }
    // Every vehicle there is, as it is in this frame; one of them by its object's number, 0 without it.
    const std::vector<NavmeshVehicle>& vehicles();
    const NavmeshVehicle* vehicle(unsigned int object);
    const std::vector<NavmeshSupply>& supplies();
    // Whose mesh it goes by, after its width: -1 for what neither rolls nor sails, and when the level has none for it.
    int bodyOf(const NavmeshVehicle& vehicle) const;
    // Somebody gets onto that ladder (-1: it was not meant), or cannot. One that nobody gets onto leaves the ways.
    void climbs(int ladder, bool up, bool good);
    // Somebody jumps off the edge there that brings him down here, or does not get off it. One that holds two running leaves the
    // ways for a while.
    void leaps(const Vec3& from, const Vec3& down, bool good);
    // The ropes and lines that hang now, in place of those before: each a way for a soldier, from where he takes hold of it to where
    // it takes him (CrossRope, CrossZipline). How many of them could be laid.
    int hang(const std::vector<NavmeshJoin>& ways);
    // What he has to jump over on that way off a roof, NavmeshLeaps.h.
    float leapsOver(const Vec3& at, const Vec3& along, float& metres) const;
    // Somebody asked for a way that does not exist. Who wants something there asks again and again: it is said once in a while.
    void noWay(unsigned int who, const Vec3& from, const Vec3& to);
    // A ledge, a roof, a pool nothing leads out of. Somebody has been in one too long.
    bool isTrap(const Vec3& at) const;
    void trapped(unsigned int who, const Vec3& at);
    // A spawn point in such a place, whose flag has others: bots leave it to humans.
    bool isShut(const Vec3& spawnPoint) const;

protected:
    virtual void write(const std::string& line);
    virtual void pause();
    virtual void resume();

private:
    NavmeshSystem();

    struct Order                        // a square that is made again while the game goes on
    {
        std::shared_ptr<Square> square;
        unsigned int job;
        double asked, due;              // it takes its place then, in every replay of the game: no sooner and no later
    };

    void load();
    void step();                        // of each frame
    bool readOwnMesh(float slope, NavmeshOwn& own, double& size);
    // Makes the level's own mesh and puts it beside its archives. Nothing in `pieces` when that fails.
    // Every square, telling how far that is.
    bool makeAll(std::vector<NavmeshPiece>& pieces, int threads, bool& whole);
    bool makeOwnMesh(std::vector<NavmeshPiece>& pieces, int threads);
    void fail(const std::string& why);
    void close();
    void put(const std::string& line);
    void sayThings(const char* when);
    void order(const std::vector<NavmeshBox>& changes, double now);
    void layWays();
    void shutSpawns();
    int threadsFor(int body) const;     // to look for its ways
    void note();
    void dump();

    bool m_advanced, m_ready, m_tried, m_goesOn, m_prepares;
    std::vector<std::string> m_named;           // the levels to prepare whatever they have
    NavmeshPrepared m_result;                   // of this one, while preparing
    bool m_talks;                               // to the log: who keeps the shipped mesh has none
    bool m_saidMaking;                          // its AI files say Generate or Keep: what the player has chosen no longer counts
    std::vector<std::string> m_early;           // what there was to say before that is known
    NavmeshEdits m_lines;                       // of the level's file, and of the console since
    bool m_edited;
    NavmeshWays m_ways[kNavmeshBodies];
    const std::vector<NavmeshVehicle>* m_vehicles;          // of this frame, once somebody has asked
    double m_nextLook, m_nextNote;
    bool m_saidThings;                          // all that the running layer has put there
    NavmeshView m_view;
    float m_shown;                              // metres, 0 for not at all
    int m_shownBody;
    NavmeshWorker m_worker;
    std::deque<Order> m_orders;
    NavmeshTries m_tries, m_edges;              // ladders by their number, leaps by their place in m_leaps
    int m_climbed, m_missed, m_brushed, m_trapped, m_leapt, m_held;
    std::vector<Vec3> m_shut;                   // of m_apart, what no edge leads down from either
    Vec3 m_refused;                             // the last place nobody gets to, and when it was said
    double m_saidRefused;
    int m_looks, m_changes, m_remade;
    double m_lookTime, m_longestLook, m_waited; // milliseconds; the last for squares that were due
    void* m_log;
    std::set<std::string> m_said;               // vehicles whose .ai file names a mesh: said once
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
