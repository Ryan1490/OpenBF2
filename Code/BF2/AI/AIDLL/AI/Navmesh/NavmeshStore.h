// [CHOSEN, not recovered] docs/navmesh.md. The mesh of one body: its squares in Detour, and above them the rooms they hold
// and the doors between, which say at once what is joined to what and which way round.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHSTORE_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHSTORE_H

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMesh.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "../../../AIInterface/BFKnowledge/BFNavmeshWorld.h"
#include "NavmeshBuilder.h"

namespace dice {
namespace hfe {
namespace ai {

// The polygons of one square that touch each other.
struct NavmeshRoom
{
    struct Door
    {
        unsigned int room;
        Vec3 at, to;                    // where he leaves this one, where he comes out in the other
        float cost;                     // of what lies between, in metres walked
        bool wet;                       // it leads into the water
        bool back, walkedBack;          // another leads back, and one without a ladder or a jump
        short far = -1;                 // the way it is, by its number, when that is too long for the mesh itself
    };
    Vec3 middle;
    float area;                         // square metres
    float pace;                         // what a metre costs there, against one walked upright
    int zone;                           // rooms joined both ways share it, the widest zone first; -1 in the water
    int floor;                          // the same for who keeps to his feet: no ladder, no jump
    int coast;                          // the same for who swims as well
    bool wet;                           // it is water
    std::vector<Door> doors;
};

const unsigned int kNoRoom = 0xFFFFFFFFu;
const float kSwum = 4.0f;               // what a metre costs swum, at 1.8 m/s and with no hand free

// How he gets from one room of a group to the others.
enum NavmeshGroup
{
    GroupZone,                          // on foot and by ladders
    GroupFloor,                         // on foot alone
    GroupCoast                          // on foot, by ladders, and swimming
};

// A way over what cannot be walked. Its ends are where it is wanted: the store looks for the mesh there.
struct NavmeshJoin
{
    Vec3 from, to;                      // a ladder goes up
    unsigned char crossing;             // Crossing
    bool bothWays;
    short ladder;                       // its number in the level, -1 for none
    float fall;                         // how far below `to` its floor may be, when that is more than a metre
    bool out = false;                   // not laid: nobody gets over it for now. The others keep their numbers
};

// The ladder as a way: from where the engine puts who leaves it at its foot to where it puts who leaves it at its top.
NavmeshJoin joinOf(const NavmeshScene& scene, int ladder);

// What such a way costs, in metres walked: he climbs at a quarter of his pace, and everyone can see him.
float crossingCost(int crossing, const Vec3& from, const Vec3& to);

// Which ladders nobody gets onto, which edges nobody gets off. So many times running in vain, from the foot or from the top, and
// that end is left out for a minute, the next time for two: whatever stands in the way may be gone by then.
class NavmeshTries
{
public:
    explicit NavmeshTries(int most) : m_most(most) {}

    // Somebody got onto it, or did not. True when that changes whether it is left out.
    bool tried(int number, bool up, bool good, double time);
    // True when one of those left out is to be tried again.
    bool update(double time);
    bool isOut(int number, bool up) const;

private:
    struct Way
    {
        int failed;
        double wait, back;                              // how long it was left out last; until when it is now, else 0

        Way() : failed(0), wait(0.0), back(0.0) {}
    };
    std::map<std::pair<int, bool>, Way> m_ways;
    int m_most;
};

// A place on the mesh.
struct NavmeshSpot
{
    dtPolyRef polygon;
    Vec3 at;
};

class NavmeshStore
{
public:
    NavmeshStore();
    ~NavmeshStore();

    bool open(const NavmeshGrid& grid, float climb);
    void close();
    bool isOpen() const { return m_mesh != 0; }
    // Puts a square in place of the one that was there. An empty tile takes it away.
    bool put(int x, int z, const NavmeshTile& tile);
    // The bytes of a square, with the ways that start there. Empty without one.
    void get(int x, int z, NavmeshTile& out) const;
    // From the next join() on.
    void setJoins(const std::vector<NavmeshJoin>& joins);
    const std::vector<NavmeshJoin>& joins() const { return m_joins; }
    // How a way lies: 0 not at all (no floor at one of its ends, or they are more than a square apart), 1 from its start
    // alone, 2 both ways.
    int laid(std::size_t join) const { return m_laid[join].ways; }
    // Detour joins a square to the ones around it. A line spans more: the rooms alone know it, and a search goes over the
    // polygons before it and after it. Where such a way starts and ends; false for one that Detour knows.
    bool isFar(std::size_t join, NavmeshSpot& from, NavmeshSpot& to) const;
    // Whether they lie in the same square or in two side by side: no way is longer.
    bool areNeighbours(const Vec3& a, const Vec3& b) const;
    // Lays the ways over the squares that changed, makes their rooms and those of their neighbours, then the zones.
    void join();
    // Marks every polygon of a square as outside the combat area, or as inside.
    void setOutside(int x, int z, bool outside);

    const dtNavMesh* mesh() const { return m_mesh; }
    const NavmeshGrid& grid() const { return m_grid; }
    int tiles() const { return m_tiles; }
    int polygons() const;
    unsigned int roomOf(dtPolyRef polygon) const;       // kNoRoom outside the combat area
    const NavmeshRoom* room(unsigned int number) const;
    int roomsOf(int square) const { return static_cast<int>(m_squares[square].rooms.size()); }
    int zoneOf(dtPolyRef polygon) const;                // -1 for none
    int floorOf(dtPolyRef polygon) const;
    int coastOf(dtPolyRef polygon) const;               // of the water as well
    // The nearest place in use, never one in the water: `reach` metres around, `up` above and `down` under, in this zone (or
    // floor, or coast), or in any (-1). A metre up or down counts for half a metre aside. `sure`: not along a drop.
    bool find(const Vec3& at, float reach, float up, float down, int number, NavmeshSpot& out, NavmeshGroup group = GroupZone,
              bool sure = false) const;
    // The same with what lies outside the combat area, for who is out there.
    bool findFloor(const Vec3& at, float reach, float up, float down, NavmeshSpot& out) const;
    // The nearest water: on this coast, or on any (-1).
    bool findWater(const Vec3& at, float reach, float up, float down, int coast, NavmeshSpot& out) const;
    // Where a wall ends or turns away: beside each such corner a place on either side of it, half a metre from it along the wall.
    void corners(const Vec3& at, float reach, float up, float down, std::vector<Vec3>& out) const;
    // The zones somebody gets to from that one by ways nobody comes back, never through the water.
    std::vector<int> beyond(int zone) const;
    // The zones within reach of a place, the nearest first.
    std::vector<int> around(const Vec3& at, float reach, float up, float down) const;
    // The nearest place on a zone that leads to that one. Not on `but`, where he stands.
    bool findLeading(const Vec3& at, float reach, float up, float down, int to, int but, NavmeshSpot& out) const;
    bool leads(int zone, int to) const;                 // the same for one of them, or for itself
    int coastOfZone(int zone) const { return zone < 0 || zone >= static_cast<int>(m_coasts.size()) ? -1 : m_coasts[zone]; }
    // By zone: marks every one that leads to one already marked, swimming too.
    void spread(std::vector<char>& marked) const;
    float areaOfZone(int zone) const;
    int zones() const { return static_cast<int>(m_zones.size()); }

private:
    NavmeshStore(const NavmeshStore&);
    NavmeshStore& operator=(const NavmeshStore&);

    struct Square
    {
        std::vector<unsigned short> roomOf;             // by polygon
        std::vector<NavmeshRoom> rooms;
    };
    struct Laid
    {
        int ways;
        Vec3 from, to;                                  // on the mesh
        bool far;
        dtPolyRef starts, ends;                         // of a far one
    };
    const dtMeshTile* tileAt(int square) const;
    int squareAt(const Vec3& at) const;                 // -1 beyond the map
    void touch(int x, int z);
    Laid place(const NavmeshJoin& join) const;
    void layJoins();
    void lay(int square);
    void findRooms(int square);
    void findDoors(int square);
    void findWaysBack(int square);
    bool isAsBefore(const std::vector<unsigned int>& squares, const std::vector<std::vector<NavmeshRoom> >& before);
    void findGroups();
    std::vector<float> findGroups(NavmeshGroup group);

    dtNavMesh* m_mesh;
    dtNavMeshQuery m_query;                             // for places, not for ways
    NavmeshGrid m_grid;
    int m_tiles;
    std::vector<Square> m_squares;
    std::vector<unsigned int> m_farFrom;                // the squares with a door to somewhere far off
    std::vector<unsigned int> m_changed;
    std::vector<NavmeshJoin> m_joins;
    std::vector<Laid> m_laid;                           // one to a join
    std::vector<int> m_old;                             // squares that still have ways of the joins before
    std::vector<float> m_zones;                         // their areas
    std::vector<int> m_coasts;                          // and which coast each lies on
    std::vector<std::pair<int, int> > m_down;           // from which zone to which nobody comes back, sorted
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
