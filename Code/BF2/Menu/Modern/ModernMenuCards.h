// [CHOSEN, not recovered] docs/modern-menu.md. The card of a level: the ground from above with its combat area and flags, and
// what each side has. Made of the files of the level, so that it is right for every mode and size without a picture for each.
// No engine: Code/Tests/ModernMenu makes the same cards.
#ifndef MENU_MODERN_CARDS_H
#define MENU_MODERN_CARDS_H

#include "../../Game/Command/DropList.h"
#include "../../Game/MapDescription.h"
#include "../../Game/MapHatching.h"
#include "../../Game/MatchRules.h"
#include "../../Game/FlagWords.h"

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

// What is written below a zone on the map, a drone, a jammer or a drop: its upper left corner and its size in pixels of the frame. `seen`: the zone is in the frame, at
// least a part of it. settle() brings each into the frame, below what lies over its upper `top` pixels, and below or above the ones that are there already, whichever is
// nearer. `fixed`: the flags and their names. A label goes beside them too, where that does not take it far from its zone.
struct MapLabel { double x = 0.0, y = 0.0, wide = 0.0, high = 0.0; bool seen = true; };
void settle(std::vector<MapLabel>& labels, double wide, double high, double top = 0.0, const std::vector<MapLabel>& fixed = std::vector<MapLabel>());

// The number of a squad stands where its leader is: the middle of the disc and how wide it is, in pixels. Those that would lie on each other make way, no further than it
// takes to read them, and those in one place stand side by side in their order. `fixed`: the flags, which are not to be hidden by who stands there. `boxes`: what is written
// beside them.
struct MapDisc { double x = 0.0, y = 0.0, size = 0.0; };
void spread(std::vector<MapDisc>& discs, const std::vector<MapDisc>& fixed = std::vector<MapDisc>(), const std::vector<MapLabel>& boxes = std::vector<MapLabel>());

// The same from one picture to the next. `asides`: by how much each is moved from its place, which comes from the picture before. It stays on the side of a flag where it is
// and goes round it as he does; only where that is much further from him than the other side, it crosses over. Without that a step of his can take it to the other side.
struct MapAside { double x = 0.0, y = 0.0; };
void keepRoom(const std::vector<MapDisc>& discs, std::vector<MapAside>& asides, double seconds, const std::vector<MapDisc>& fixed = std::vector<MapDisc>(),
              const std::vector<MapLabel>& boxes = std::vector<MapLabel>());

// How a mark goes to where the one that it stands for is now: across, down, size, turn in degrees. heads(): that has changed; `far`: from there on it is another place, and no
// way. goes(): with every picture. Some are looked at with every picture and others once in a second, so it takes as long as the time between the last two changes.
struct MapMotion
{
    double now[4] = { 0.0, 0.0, 0.0, 0.0 }, from[4] = { 0.0, 0.0, 0.0, 0.0 }, to[4] = { 0.0, 0.0, 0.0, 0.0 };
    double at = 0.0, lasts = 0.2;           // when it set out, and how long it takes
    double drawn = 0.0;                     // the clock of the picture before
    void heads(const double* where, double clock, double far, double most = 1.5);        // `most`: seconds that it may take, little for whom is looked at with every picture
    void goes(double clock);
};

struct CardFlag
{
    std::string name, icon;
    int         team;                       // 1, 2, or 0 for nobody's
    bool        base;                       // the other side can never take it
    double      x, y;                       // 0 to 1 from the left upper corner of the frame, as all places here
    double      reach[4];                   // where a soldier takes it: left, top, width and height in sizes of the frame, a circle or told.box
    dice::hfe::mapinfo::Flag told;          // what taking it asks for and brings
    int         weight = 1;                 // 0: less than the others of this map, 2: more (weigh)
    enum { Quiet, Lost, Won };              // in a match. Lost: his own side's, and the enemy is taking it; Won: his side is taking it
    int         state = Quiet;
    double      share = 0.0;                // of all that the flags of the map count in the loss of tickets
};

enum CardSort { Driven, Asset, Gun };       // a vehicle, what the commander uses, a weapon that stays where it is

struct CardVehicle                          // those of a side that are alike, also in the time until the next one
{
    std::string name, icon, kind;           // kind: "tank", "apc", ... of mapinfo::kindOf; mapinfo::Look::asset; mapinfo::Look::gun
    int         team, count;
    double      soonest, latest;            // seconds; negative: not told
    bool        later;                      // only once that side has taken the flag
    std::vector<int> flags;                 // of MapCard::flags, each once
    CardSort    sort;
    bool        held;                       // there at the start, at a flag that the enemy can take: it is his then
};

struct CardSpot                             // where a vehicle stands
{
    std::string icon;
    int         team;
    double      x, y;
    int         vehicle;                    // of MapCard::vehicles
    bool        heavy;                      // the others are on the map only while they are pointed at
    bool        later;                      // nothing stands there at the start; team 0: it is for whoever takes the flag
    bool        quiet;                      // another one has this place at the start
    int         flag;                       // of MapCard::flags; -1: none
    CardSort    sort;
    bool        held;                       // as CardVehicle::held
};

struct CardRide                             // a vehicle that could fall for a commander
{
    std::string vehicle, name, icon, kind;  // vehicle: as the scripts call it
    int         team = 0;                   // the side that has it on this map; 0: neither
};

struct MapCard
{
    std::string level, title, mode;         // `mode` is the name of a text
    int         size = 0;
    std::string ground;                     // an image, of the whole level when `zoom` is not 0
    double      zoom = 0.0, left = 0.0, top = 0.0;      // how large it is and where it begins, in sizes of the frame
    double      metres = 0.0;               // from one side of the frame to the other
    std::string hatching;                   // an image as large as the frame, "game:@hatching/..."; "game:@outside/..." is the same without stripes
    std::vector<CardFlag>    flags;
    std::vector<CardVehicle> vehicles;      // those of the start first, and the heaviest
    std::vector<CardSpot>    spots;
    std::string team[2], banner[2];         // "US", and its flag
    bool        ranges = false;             // mapinfo::Plan::ranges
    dice::hfe::matchrules::Defaults defaults;           // its bots where the player chooses nothing
    int         tickets[2] = { -1, -1 };    // before the percentage of the server; negative: not told
    std::vector<std::string> photos;        // the pictures of its loading screen
    dice::hfe::command::drops::List drops;  // what its scripts let fall for the commanders
    std::vector<CardRide> rides;            // each vehicle that one drives on it, and those of `drops`, once

    // Where a place of the world is, in sizes of the frame.
    double across(double x) const { return metres > 0.0 ? (x + left * metres + zoom * metres / 2.0) / metres : 0.0; }
    double down(double z) const { return metres > 0.0 ? (top * metres + zoom * metres / 2.0 - z) / metres : 0.0; }
    // And back.
    double eastOf(double across_) const { return across_ * metres - left * metres - zoom * metres / 2.0; }
    double northOf(double down_) const { return top * metres + zoom * metres / 2.0 - down_ * metres; }
};

struct CardFiles
{
    std::function<std::string(const std::string& path)> level;          // the text of a file of the level's server.zip
    std::function<std::string(const std::string& path)> game;           // the text of a file of the mod
    std::function<std::string(const std::string& vehicle)> tweak;       // the text of its .tweak
    std::function<std::string(const std::string& path)> picture;        // of Menu/HUD/Texture, whatever its ending; empty: none, or allBlack
    std::function<std::string(const std::string& key, const std::string& otherwise)> text;
};

// `plan` and `legs` are for mapinfo::hatchingOf. The caller fills level, title, mode, ground, hatching and photos.
MapCard cardOf(const std::string& mode, int size, const CardFiles& files, const dice::hfe::mapinfo::Description& map,
               dice::hfe::mapinfo::Plan& plan, std::vector<dice::hfe::mapinfo::Leg>& legs);

// What each flag of a map weighs beside the others: the tickets that holding it costs the enemy, the tanks and aircraft that come with it, and whether it is somebody's base. On
// many maps all of them count the same tickets, so these alone say nothing there.
void weigh(MapCard& card);

// How a vehicle is called and drawn; without a kind: nobody drives it.
CardRide rideOf(const std::string& vehicle, const CardFiles& files);

// How a flag is called: the words of the game for its key, else those for the same flag in another layout of the level, else the part of the key that is its own.
using dice::hfe::mapinfo::flagName;

// How a vehicle is called in the language of the player: `told` is the hudName of its files, `text` finds the words of the game. Empty: it has none.
std::string vehicleName(const std::string& told, const std::function<std::string(const std::string& key, const std::string& otherwise)>& text);

// What is written beside a flag: whole words, some forty letters at most. The levels of some mods tell the goals of the match as the name of one.
std::string shortName(const std::string& name);

// An icon that says nothing on the page: a compressed .dds without any colour.
bool allBlack(const std::string& dds);

// The card under the rules of a match: without the vehicles that are left out, and with the time until the next one.
MapCard underRules(const MapCard& card, const dice::hfe::matchrules::Rules& rules);
dice::hfe::matchrules::Ground groundOf(const MapCard& card);

} // namespace modernmenu

#endif // MENU_MODERN_CARDS_H
