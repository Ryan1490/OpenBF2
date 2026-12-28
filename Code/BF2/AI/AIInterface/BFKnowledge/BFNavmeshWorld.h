// [CHOSEN, not recovered] docs/navmesh.md. The level as the bots' navigation mesh needs it: what stops a soldier and what
// stops a vehicle, by the engine's own collision rules. The engine owns all of it, so this half lives in the executable and
// hands plain data to the AI library. Main thread only.

#ifndef AI_AIINTERFACE_BFKNOWLEDGE_BFNAVMESHWORLD_H
#define AI_AIINTERFACE_BFKNOWLEDGE_BFNAVMESHWORLD_H

#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world { class IObject; }
namespace ai {

// Triangles in an object's own frame. A face a, b, c looks along (c - b) x (b - a) and stops what comes from that side.
struct NavmeshShape
{
    std::vector<Vec3> points;
    std::vector<unsigned short> corners;        // three to a face
    std::vector<unsigned short> materials;      // one to a face
};

// What an object is to the mesh.
enum NavmeshKind
{
    KindScenery,                                // the level's own
    KindFlag,
    KindGun,                                    // artillery, turrets, every weapon that stays where it is
    KindDestructible,
    KindThing,                                  // whatever else the running layer puts there
    KindVehicle,
    KindWreck,
    kNavmeshKinds
};

// One solid part of an object, where it stands.
struct NavmeshSolid
{
    unsigned int object;                        // its root's number
    unsigned int part;                          // rank within the object
    int soldier, vehicle;                       // the shapes that stop each, -1 for none
    float place[16];                            // rows: x, y, z axes, then the position
    std::string name;                           // the root's template
    unsigned char kind;                         // NavmeshKind
    bool driven;                                // a vehicle with somebody at the wheel

    NavmeshSolid() : object(0), part(0), soldier(-1), vehicle(-1), place(), kind(KindScenery), driven(false) {}
};

// A vehicle, a boat or a wreck, as it stands or moves at that moment.
struct NavmeshVehicle
{
    unsigned int object;
    Vec3 at, right, forward;                    // its origin and its axes
    Vec3 speed;                                 // metres a second
    float yaw;                                  // radians a second, to the right
    Vec3 low, high;                             // the box of what it runs into the level with, in its own frame
    float axle;                                 // the point along it that turns on a circle
    float turn;                                 // radius of the tightest one by its wheels, 0 when none of them steers
    bool wheels, tracked, sails;                // how it gets on: wheels, tracks, the screw of a boat
    bool wreck;
    int driver;                                 // the number of the player at its wheel, -1 for nobody
    bool byHand;                                // and no bot
    std::string name;                           // its template
    std::string navmesh;                        // aiTemplatePlugIn.navmesh in its .ai file, empty for nothing said
    float mass;                                 // kilograms
};

// Something that gives ammunition, or heals.
struct NavmeshSupply
{
    unsigned int object;
    std::string name;                           // of what it belongs to
    Vec3 at;
    float radius, speed;                        // metres; metres a second
    int side;                                   // 0 for both
    bool ammo, heal, soldiers;                  // it still has some; it works for men on foot
};

struct NavmeshLadder
{
    Vec3 foot, top;
    Vec3 facing;
};

struct NavmeshGround
{
    int width, depth;                           // samples along x and z
    float step;                                 // metres between them
    float originX, originZ;                     // of the first one
    std::vector<float> heights;                 // width * depth, rows along x
    std::vector<unsigned short> materials;      // (width - 1) * (depth - 1) squares
    std::vector<float> water;                   // the same squares, or one value for all of them

    NavmeshGround() : width(0), depth(0), step(1.0f), originX(0.0f), originZ(0.0f) {}
};

struct NavmeshLevel
{
    std::string map;                            // folder name, lower case
    NavmeshGround ground;
    std::vector<NavmeshShape> shapes;
    std::vector<NavmeshSolid> solids;
    std::vector<NavmeshLadder> ladders;
    std::vector<float> friction;                // by material
};

// A place of the running layer that bots must reach or come from.
struct NavmeshMark
{
    enum Kind { Flag, Spawn, Vehicle, Craft };  // a vehicle that drives on land; one that flies or sails
    Kind kind;
    std::string name;
    Vec3 at;
    int group;                                  // a flag's own number, the flag of a spawn point or of a vehicle
    // Flags only: the sphere they are taken from, its upper half alone, on foot alone.
    float radius;
    bool above, onFoot;
    // Spawn points only: the level keeps it for bots; who comes up there does so in a vehicle or at a gun.
    bool forBots, boards;
};

// A combat area of the running layer.
struct NavmeshLimit
{
    std::vector<Vec2> corners;
    bool excludes;
    bool ground;                                // applies to soldiers and land vehicles of both teams
};

// What came of making a level's own mesh.
struct NavmeshPrepared
{
    enum State { Written, Kept, Failed };       // it had one
    State state;
    double seconds;                             // making it
    unsigned int bytes;                         // of the file
    std::vector<std::string> flags, vehicles;   // that nobody gets to
    std::string note;                           // why it failed, or what else there is to say

    NavmeshPrepared() : state(Failed), seconds(0.0), bytes(0) {}
};

class INavmeshWorld
{
public:
    virtual ~INavmeshWorld() {}
    // The level itself: its ground, its scenery and trees. Remembers them, so that posed() leaves them out.
    virtual void level(NavmeshLevel& out) = 0;
    // What the running layer adds: flag poles, weapons on the ground, what can be destroyed, vehicles and their wrecks, which
    // may be on the move. `shapes` is the list of the call before; new ones go at its end.
    virtual void posed(std::vector<NavmeshShape>& shapes, std::vector<NavmeshSolid>& out) = 0;
    // Every vehicle there is, parts of others left out. Good until the next call.
    virtual const std::vector<NavmeshVehicle>& vehicles() = 0;
    virtual void marks(std::vector<NavmeshMark>& out) = 0;
    virtual void limits(std::vector<NavmeshLimit>& out) = 0;
    // Files of this mod's cache. `folder` empty: @HOME@/mods/<mod>/cache/navmesh.
    virtual bool readFile(const std::string& folder, const std::string& name, std::vector<unsigned char>& out) = 0;
    virtual bool writeFile(const std::string& folder, const std::string& name, const void* data, unsigned int size) = 0;
    // Runs the level's AI/Navmesh.ai. False without one.
    virtual bool runLevelFile() = 0;
    // The level's own mesh, AIPathFinding/Navmesh.bin: made in the editor, or by the server that prepares a mod; no game writes one. False
    // without one, nothing in `out` when it cannot be read.
    virtual bool readLevelMesh(std::vector<unsigned char>& out) = 0;
    // Keeps the connected clients and the loading screen alive while the main thread waits.
    virtual void breathe() = 0;
    // Loads each level of the server's rotation in turn, to give those that have none a mesh of their own, then the first.
    // `named`: these alone, whether they have one or not; empty for all. The AI library goes with each level: it is this side
    // that remembers. `goOn` once a level is ready, says whether there is another. How many levels: those this server has not
    // looked at yet, -1 when the rotation has none for co-operative play.
    // A process that was started for one level alone (NavmeshPreparation.h) is preparing from the start.
    virtual int prepareRotation(const std::vector<std::string>& named) = 0;
    virtual bool isPreparing() const = 0;
    virtual bool goOn() = 0;
    // What supplies soldiers, as vehicles().
    virtual const std::vector<NavmeshSupply>& supplies()
    {
        static const std::vector<NavmeshSupply> none;
        return none;
    }
    // Whether the player of this machine has chosen to have a mesh made for levels that have none.
    virtual bool makesMeshes() const { return false; }
    // While it is preparing: this level was asked for by its name, and gets another even if it has one.
    virtual bool isNamed() const { return false; }
    // Puts AIPathFinding/Navmesh.bin beside the level's archives; the one that lies there is kept under another name. `note`: what is wrong,
    // or what whoever publishes the level should know.
    virtual bool writeLevelMesh(const std::vector<unsigned char>& bytes, std::string& note)
    {
        (void)bytes;
        note = "this world has no level to write to";
        return false;
    }
    // How far the making of a mesh is, for the loading screen and for whoever prepares levels; 0 of 0 once it is over.
    virtual void progress(int done, int count) { (void)done; (void)count; }
    // While it is preparing: what came of it.
    virtual void prepared(const NavmeshPrepared& result) { (void)result; }
};

class BFNavmeshWorld : public INavmeshWorld
{
public:
    BFNavmeshWorld() : without(0), m_seen(0), m_preparing(false), m_endDelay(0), m_endOfRoundDelay(0), m_roundsPerMap(0) {}

    unsigned int without;                       // an object that is none of the level's: what the editor shows beside it
    virtual void level(NavmeshLevel& out);
    virtual void posed(std::vector<NavmeshShape>& shapes, std::vector<NavmeshSolid>& out);
    virtual const std::vector<NavmeshVehicle>& vehicles();
    virtual const std::vector<NavmeshSupply>& supplies();
    virtual void marks(std::vector<NavmeshMark>& out);
    virtual void limits(std::vector<NavmeshLimit>& out);
    virtual bool readFile(const std::string& folder, const std::string& name, std::vector<unsigned char>& out);
    virtual bool writeFile(const std::string& folder, const std::string& name, const void* data, unsigned int size);
    virtual bool runLevelFile();
    virtual bool readLevelMesh(std::vector<unsigned char>& out);
    virtual void breathe();
    virtual int prepareRotation(const std::vector<std::string>& named);
    virtual bool isPreparing() const;
    virtual bool goOn();
    virtual bool makesMeshes() const;
    virtual bool isNamed() const;
    virtual bool writeLevelMesh(const std::vector<unsigned char>& bytes, std::string& note);
    virtual void progress(int done, int count);
    virtual void prepared(const NavmeshPrepared& result);

private:
    typedef std::map<const void*, int> Shapes;  // by the engine's face array

    void newcomers();
    // What the .ai file of a vehicle says about its mesh.
    static std::string saidOf(world::IObject* object);

    std::vector<unsigned int> m_scenery;        // numbers of the level's own objects, sorted
    std::vector<unsigned int> m_others;         // of those that came with the layer or since
    unsigned int m_seen;                        // the last number looked at
    std::vector<NavmeshVehicle> m_vehicles;
    std::vector<unsigned int> m_suppliers;      // numbers
    std::vector<NavmeshSupply> m_supplies;
    Shapes m_shapes;                            // of what posed() gave
    std::string m_map;                          // the level there is
    std::set<std::string> m_owns;               // the levels seen with a mesh of their own
    std::set<std::string> m_prepared;           // those that have had their turn, whatever came of it
    std::set<std::string> m_named;              // to be made whatever there is
    bool m_preparing;
    std::vector<int> m_left;                    // places in the rotation
    int m_endDelay, m_endOfRoundDelay, m_roundsPerMap;      // the server's own, put back afterwards
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
