// [CHOSEN, not recovered] docs/command-assets.md, "The scan". What the mod has made of the satellite: a line that goes over the level, there and back or over a strip, faster or
// slower, to the east or to the south, for the commander, for a squad or for all of his side. The server measures whom it goes over (AbilityRadar.h), as it does for a drone.
//
// One pass to the east at the usual pace for the commander alone is the scan of the original, and stays what it was: his own client goes over it.
#ifndef GAME_COMMAND_SCANS_H
#define GAME_COMMAND_SCANS_H

#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {

namespace world { class IPlayer; }

namespace command {

struct AssetSheet;
struct Sighting;
struct State;

// Whether that is another one than the scan of the original, and how many seconds it takes then.
bool scanDiffers(const AssetSheet& sheet, const std::vector<int>& notches);
float scanTakes(const AssetSheet& sheet, const std::vector<int>& notches);
// What it cannot do without: "place" for a strip, "nobody" for a squad that has not been named. 0: it has all of it.
const char* scanMisses(const AssetSheet& sheet, const std::vector<int>& notches, bool hasPlace, int squad);
bool scanTellsHim(int player);                              // he gets measurements of the server now: he is alive, and his game is one of ours
// It sets out. `at`: the middle of a strip; `squad`: for whom, when it is for a squad.
void beginScan(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int squad);
// The original goes over the map of the commander alone. A squad that has asked for it is told what it finds, when it finds it; so it is with one that has just set out.
void scanFor(int team, int squad);

void followScans(double time);
void scansAnew();                                           // another round, or the post is lost

// The server measures the one of that side: nobody needs the enemies themselves for it.
bool scanMeasured(int team);
void scanSees(int team, std::vector<Sighting>& all);        // whom it has found, for a commander without a player's eyes

void tellScans(world::IPlayer& player, State& state);       // his part of it

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_SCANS_H
