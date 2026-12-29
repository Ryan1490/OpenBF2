// [CHOSEN, not recovered] docs/effects.md, fx.groundColor. What colour the ground of the level has at a place: from the colour maps of its patches, eight metres a step on a map of 2 km.
#ifndef GEOM_GROUNDCOLOUR_H
#define GEOM_GROUNDCOLOUR_H

#include <string>

namespace dice {
namespace hfe {
namespace geom {
namespace groundcolour {

void patch(const std::string& colourMap, float x, float z, float wide, float deep);     // QuadPatch::load: where it begins, and its size
void prepare();                                         // reads them now, and not when the first effect asks
bool at(float x, float z, float* colour);               // red, green, blue, 0 to 1. False: no ground there, or its map cannot be read
void forget();

} // namespace groundcolour
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_GROUNDCOLOUR_H
