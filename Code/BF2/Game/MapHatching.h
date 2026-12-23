// [CHOSEN, not recovered] The picture that lies over a level seen from above: what is outside the combat area is dark, with a thin line at its
// edge, or hatched and red there, as on the infomaps of BF2; and the order of the flags, where a level tells one. docs/maps.md
//
// Plain data in, no engine: Code/Tests/map_plan.cpp

#ifndef GAME_MAPHATCHING_H
#define GAME_MAPHATCHING_H

#include "MapPlan.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace mapinfo {

struct Leg                                  // from one flag to the next
{
    Place from, to;
    int   team;                             // who has both; 0: a line of its own
};

// A square .tga of `pixels`, of the part of the level that Plan::middle and Plan::side tell; with the middle moved by one side it is the square
// beside it, and the stripes go on. Empty: nothing to draw.
std::string hatchingOf(const Plan& plan, const std::vector<Leg>& legs, int pixels, bool stripes = true);

// The pictures of a card are "<card>.tga" and "<card>.<east>.<south>.tga" of the squares beside it, to which this moves `plan`. How many pixels that
// one gets; 0: it is of another card.
int squareOf(const std::string& path, const std::string& card, Plan& plan);

} // namespace mapinfo
} // namespace hfe
} // namespace dice

#endif // GAME_MAPHATCHING_H
