// [CHOSEN, not recovered] docs/navmesh.md. The navigation mesh of one level, as the game and the editor both have it: read or made,
// changed by hand, cut to the running layer, kept in step with what stands there. Knows nothing of the rest of the AI.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHMODEL_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHMODEL_H

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "NavmeshBuilder.h"
#include "NavmeshEdits.h"
#include "NavmeshOwn.h"
#include "NavmeshScene.h"
#include "NavmeshSettings.h"
#include "NavmeshStore.h"

namespace dice {
namespace hfe {
namespace ai {

// Something about a mesh that whoever makes the level should look at.
struct NavmeshProblem
{
    int body;
    Vec3 at;
    std::string text;
};

class NavmeshModel
{
public:
    NavmeshModel();
    virtual ~NavmeshModel() {}

    NavmeshSettings settings;

    const NavmeshStore& store(int body) const { return m_stores[body]; }
    const NavmeshScene& scene() const { return *m_scene; }
    const NavmeshEdits& edits() const { return *m_edits; }
    // Goes up whenever a square changes.
    unsigned int version() const { return m_version; }
    // The zone of the level's own business: the one most flags touch. -1 for none. As report() found it.
    int mainZone(int body) const { return m_main[body]; }
    // Its number now: they are counted anew with every square that changes. The widest one when there is none.
    int zoneOfFlags(int body) const;
    // Whether the mesh goes round that object of the running layer, or will in a moment.
    bool goesRound(unsigned int object) const { return m_things.count(object) != 0; }
    // What the last report() found.
    const std::vector<NavmeshProblem>& problems() const { return m_problems; }
    // The flags no soldier gets to, and the vehicles that stand on none of the meshes for vehicles, one line to each.
    void unreached(std::vector<std::string>& flags, std::vector<std::string>& vehicles) const;

    static const char* nameOf(int body);
    static int bodyNamed(const std::string& name);      // of a vehicle or a boat, -1 for none of them

protected:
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

    // ---- of whoever has it

    virtual void write(const std::string& line) = 0;    // of the log
    virtual void pause() {}                             // nobody may read the stores from here
    virtual void resume() {}                            // to here
    virtual bool keepsPieces() const { return false; }  // place() leaves them to it

    // ---- a level, in this order

    // Its ground and its objects. False when there is nothing to walk on.
    bool readLevel(INavmeshWorld& world);
    // Once the settings are known. `slope`: what its makers let vehicles take, as rise over run, 0 for nothing said.
    void prepare(float slope);
    // The same for the mesh a level has of its own, with the settings that one was made with. False when it lies on another
    // ground than this: prepare() without it then.
    bool prepare(float slope, const NavmeshOwn& own);
    // Whether there is one to each body, and they lie on this ground.
    bool fits(const std::vector<NavmeshPiece>& pieces) const;
    unsigned long long key() const { return m_key; }
    // Every square, on that many threads. `goesOn` is asked on this one meanwhile, with how many are done and of how many;
    // false stops it. `whole`: not one is missing, else m_missing says which. False when there are too few to be of use.
    bool make(std::vector<NavmeshPiece>& pieces, int threads, const std::function<bool(int, int)>& goesOn, bool& whole);
    // The same squares with what was changed by hand in them, setEdits(): how a level's own mesh has it. False when one of them
    // could not be made again.
    bool layEdits(std::vector<NavmeshPiece>& pieces, const std::vector<NavmeshBox>& changes, int threads, const std::function<void()>& breathe);
    // The file AIPathFinding/Navmesh.bin of these, `edits` laid in them, read back and opened the way the game does it. False with what is
    // wrong about it. `compares`: they are what the stores hold.
    bool pack(std::vector<NavmeshPiece>& pieces, const NavmeshEdits& edits, bool compares, std::vector<unsigned char>& file,
              std::string& wrong) const;
    // Puts them in the stores. False when one of them does not go in, most likely for want of memory.
    bool place(std::vector<NavmeshPiece>& pieces);
    // What was changed by hand, from now on. `changes`: where that makes a difference.
    void setEdits(const NavmeshEdits& edits, std::vector<NavmeshBox>& changes);
    void readLimits();
    // What stands there now. True when it changed; `changes` bound each change.
    bool look(double time, std::vector<NavmeshBox>& changes);
    // Whether the running layer has had the time to put everything in its place, and whether any of it is in the mesh.
    bool isSettled(double time) const;
    bool hasThings() const { return !m_things.empty(); }
    // Squares on the limit of the combat area have to be cut again along it, those beyond are marked.
    void limit(Squares& cut);
    void touch(const std::vector<NavmeshBox>& changes, Squares& out) const;
    // Any thread.
    void build(Square& square) const;
    void take(const Squares& squares);
    // The ways over what cannot be walked. `ladders`: which of them are left out, and which way round.
    void setWays(const std::function<bool(int, bool)>& isOut, const std::function<bool(int)>& holds = std::function<bool(int)>());
    void join();
    // Whom the way added by hand of that rank serves, a bit to a body; `back`: who can go back over it as well.
    int servedBy(std::size_t way, int& back) const;
    // Says what is joined to what, body by body.
    void report(bool withLayer);
    // Ways down by parachute from every place that leads to none of what report() has found.
    void leapOff(int threads, const std::function<void()>& breathe);
    void layLeaps();

    void say(const char* format, ...);

    INavmeshWorld* m_world;
    std::unique_ptr<NavmeshScene> m_scene;
    std::unique_ptr<NavmeshBuilder> m_builder;
    NavmeshStore m_stores[kNavmeshBodies];
    int m_main[kNavmeshBodies];
    Vec3 m_mainAt[kNavmeshBodies];              // a place on it
    std::vector<NavmeshBox> m_missing;          // the middles of those squares
    unsigned int m_version;
    unsigned long long m_key;

    std::shared_ptr<const NavmeshEdits> m_edits;
    std::vector<NavmeshLimit> m_limits;
    Additions m_additions;
    struct Home { Vec3 at; float reach; };      // metres around it: what is parked there leaves a hole in the mesh
    std::vector<Home> m_homes;                  // the flags, the spawn points and the craft of the running layer
    std::vector<Vec3> m_apart;                  // but not the spawn points on a place no way leads away from, when their flag has others
    std::vector<NavmeshJoin> m_leaps;
    std::vector<NavmeshJoin> m_hung;            // the ropes and lines somebody has thrown, docs/bot-soldiers.md
    std::vector<NavmeshProblem> m_problems;

    struct Count { int there, came, went; };
    Count m_counts[kNavmeshKinds];              // of what the running layer puts there, by kind

private:
    NavmeshModel(const NavmeshModel&);
    NavmeshModel& operator=(const NavmeshModel&);

    struct Thing
    {
        std::vector<NavmeshSolid> solids;
        NavmeshBox box;
        Thing() : box() {}
    };
    typedef std::map<unsigned int, Thing> Things;
    struct Stay                                 // of a vehicle or a wreck
    {
        float place[16];
        double since;
    };

    int followed(int kind) const;               // 0 not at all, 1 as it stood when the game began, 2 kept in step
    void bound(Thing& thing) const;
    void hold(Things& now, double time, bool begins);       // leaves out vehicles that have not stood still for long
    void add();

    Things m_things;
    std::map<unsigned int, Stay> m_stays;
    bool m_looked;
    double m_began;                             // when that was first looked at
    std::vector<NavmeshShape> m_shapes;
    std::vector<std::shared_ptr<const NavmeshShape> > m_shared;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
