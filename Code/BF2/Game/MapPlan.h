// [CHOSEN, not recovered] What the scripts of a level tell about a layout before the level is loaded: flags, combat area,
// vehicles and tickets of each side. For the map card of Menu/Modern. docs/maps.md
//
// Plain text in, no engine: Code/Tests/map_plan.cpp

#ifndef GAME_MAPPLAN_H
#define GAME_MAPPLAN_H

#include <functional>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace mapinfo {

struct Flag
{
    std::string name;                       // "CPNAME_DP_64_reactors", a key of the game's texts
    int         id, team;                   // 0: nobody's
    double      x, z;                       // metres; x to the east, z to the north, 0 0 in the middle
    bool        base;                       // the other side can never take it
};

struct Place { double x, z; };

// A thing that a spawner puts into the level: vehicles, and also guns and crates.
struct Placed
{
    std::string vehicle;                    // its template
    int         team;                       // whose flag it belongs to when the match starts; 0: nobody's
    double      x, z;
    double      soonest, latest;            // seconds until the next one, once it is lost; negative: not told
};

struct Plan
{
    Plan() : size(0.0), side(0.0), ranges(false) { middle.x = middle.z = 0.0; }

    double             size;                // metres from one edge of the terrain to the other; 0: not known
    std::vector<Flag>  flags;
    std::vector<Place> area;                // the corners of the combat area of those on the ground
    Place              middle;              // a square around the area, or around the flags, inside the terrain
    double             side;
    std::vector<Placed> placed;
    bool               ranges;              // the layout runs a script of its own for the ranges of the bots' weapons
    std::string        team[3];             // of gameLogic.setTeamName; [0] is empty
};

// `objects` is the GamePlayObjects.con of the layout, `terrain` Heightdata.con and `init` Init.con. Any may be empty.
Plan planOf(const std::string& objects, const std::string& terrain, const std::string& init);

// The text of a script with the files that it runs in their place; `read` takes a path from the root of the level, "Init_64.con".
// A file outside of the level stays a line.
std::string withRuns(const std::string& path, const std::function<std::string(const std::string&)>& read, int deep = 3);

// The tickets that gameLogic gives a side for `size` players, before the server's percentage: `scripts` is all that sets
// them, in the order in which it runs. Co-operative always takes those of 16 players. Negative: not told.
int ticketsOf(const std::string& scripts, const std::string& mode, int size, int team);

// Out of the name of a vehicle, for those whose .tweak says nothing. Empty: a gun, a kit, a crate.
std::string kindOf(const std::string& vehicle);
std::string kindOfType(int vehicleHudType);                         // empty: none of those that one drives
// Of both: the type tells what the name cannot, except that the two sorts of helicopter have the same one.
std::string kindOf(const std::string& vehicle, const std::string& byType);

// How the game shows a vehicle: the first of each in its .tweak.
struct Look
{
    std::string name, icon;                 // vehicleHud.hudName, a text or the key of one; vehicleHud.miniMapIcon
    std::string kind;                       // of vehicleHud.vehicleType; empty: not a vehicle that one drives, or not told
};
Look lookOf(const std::string& tweak);

} // namespace mapinfo
} // namespace hfe
} // namespace dice

#endif // GAME_MAPPLAN_H
