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
    Flag() : id(-1), team(0), x(0.0), z(0.0), base(false), radius(1.0), toGet(10.0), toLose(10.0), least(1), loss(0), only(0),
             centreX(0.0), centreZ(0.0), turn(0.0), radiusVehicle(-1.0) { value[0] = value[1] = 0; box[0] = box[1] = 0.0; }     // as ControlPointTemplate

    std::string name;                       // "CPNAME_DP_64_reactors", a key of the game's texts
    int         id, team;                   // 0: nobody's
    double      x, z;                       // metres; x to the east, z to the north, 0 0 in the middle
    bool        base;                       // the other side can never take it
    double      radius;                     // metres around it where a soldier takes it
    double      toGet, toLose;              // seconds that one soldier more than the enemy needs: from nobody's, and to nobody's
    int         value[2];                   // for each side: what holding it counts in the enemy's loss of tickets
    int         least;                      // soldiers that taking it needs
    int         loss;                       // tickets that the enemy loses at once
    int         only;                       // the one side that can take it; 0: both
    double      centreX, centreZ;           // of the place where it is taken, from the flag (radiusOffset)
    double      box[2];                     // metres across and along, in place of the circle, when not 0 (docs/capture-zones.md)
    double      turn;                       // degrees that the flag is turned by, and the box with it, clockwise from above
    double      radiusVehicle;              // of a vehicle, where it is another one; negative: not told
};

struct Place { double x, z; };

// A thing that a spawner puts into the level: vehicles, and also guns and crates.
struct Placed
{
    std::string vehicle;                    // its template
    int         team;                       // who gets it; 0: it stands at a flag of nobody
    double      x, z;
    double      soonest, latest;            // seconds until the next one, once it is lost; negative: not told
    int         flag;                       // of Plan::flags; -1: none
    bool        later;                      // only once that side has taken the flag
    int         spawner;                    // those of the same one follow each other here, in the same place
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
    bool               ranges;              // it sets the reach of the bots' weapons
    std::string        team[3];             // of gameLogic.setTeamName; [0] is empty
};

// `objects` is the GamePlayObjects.con of the layout, `terrain` Heightdata.con and `init` Init.con. Any may be empty.
Plan planOf(const std::string& objects, const std::string& terrain, const std::string& init);

// The text of a script with the files that it runs in their place; `read` takes a path from the root of the level, "Init_64.con".
// A file outside of the level stays a line.
std::string withRuns(const std::string& path, const std::function<std::string(const std::string&)>& read, int deep = 3);

// The files of the mod that these scripts run, "run ../../../../../Objects/mapsettings/bots_64.con", one after the other; `read` takes
// "Objects/mapsettings/bots_64.con".
std::string outsideRuns(const std::string& scripts, const std::function<std::string(const std::string&)>& read);

// The lines of a script that count when it runs with these arguments, which stand in them for v_arg1 and the others.
std::string runWith(const std::string& script, const std::vector<std::string>& arguments);
// The levels of some mods give a side its army by a script of the mod: run ../../Objects/faction_init.con 1 "ch". What gameLogic.setTeamName is told
// there, for a side that these scripts have not named themselves; `read` takes "Objects/faction_init.con".
void armiesOf(Plan& plan, const std::string& scripts, const std::function<std::string(const std::string&)>& read);

// The tickets that gameLogic gives a side for `size` players, before the server's percentage: `scripts` is all that sets
// them, in the order in which it runs. Co-operative always takes those of 16 players. Negative: not told.
int ticketsOf(const std::string& scripts, const std::string& mode, int size, int team);

// Each line of a script as it stands there: the command, and its words without their quotes. Comments are left out.
void eachWords(const std::string& text, const std::function<void(const std::string& what, const std::vector<std::string>& with)>& line);

// What a mod calls its things; contents.con of the pages says it, and a mod changes it there (docs/pages.md): "tnk=tank", a part of the name of a
// vehicle and its kind, the first that fits counts; "crate=" is none. A dedicated server has no pages: it knows a vehicle by the type in its own files.
void callThem(const std::vector<std::string>& vehicles);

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
    // What the commander uses has a StrategicObject: "artillery", "radar" or "uav" of the message that tells its end, else "asset".
    std::string asset, assetIcon;
    // A weapon that stays where it is: "mg", "aaGun", "atGun" or "mortar" of ObjectTemplate.setVehicleType. Empty: none.
    std::string gun;
};
Look lookOf(const std::string& tweak);

} // namespace mapinfo
} // namespace hfe
} // namespace dice

#endif // GAME_MAPPLAN_H
