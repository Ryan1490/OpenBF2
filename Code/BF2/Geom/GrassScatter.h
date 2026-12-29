// [CHOSEN, not recovered] docs/mod-functions.md, openbf2.image.grass. Where a plant of the undergrowth stands. In retail it stands in rows, a fifth of the way to the
// next one beside its place at most: from above one sees a grid. Here each has a square of its own and may stand anywhere in it. There are as many of them as before,
// and on every computer they stand in the same places. No engine.
#ifndef GEOM_GRASSSCATTER_H
#define GEOM_GRASSSCATTER_H

namespace dice {
namespace hfe {
namespace geom {
namespace grass {

struct Place
{
    float x, z;             // in the cell, 0 to 1
    float size;             // as a factor, 1 in the middle
    float edgeX, edgeZ;     // where the ground is asked whether it grows here, off its own place in texels: the edge of a field is no staircase then
};

// The next number of this plant, 0 to 1.
inline float next(unsigned int& state)
{
    state = state * 747796405u + 2891336453u;
    unsigned int word = ((state >> ((state >> 28) + 4u)) ^ state) * 277803737u;
    word = (word >> 22) ^ word;
    return static_cast<float>(word >> 8) * (1.0f / 16777216.0f);
}

// cell: its number on the level; kind: which plant of the material it is; `side`: so many rows of so many are in a cell.
inline Place placeOf(unsigned int cell, unsigned int kind, unsigned int row, unsigned int column, unsigned int side)
{
    unsigned int state = cell * 2654435761u ^ (kind + 1u) * 2246822519u ^ (row * 512u + column + 1u) * 3266489917u;
    next(state);
    Place place;
    const float across = static_cast<float>(column) + 0.5f * static_cast<float>(row & 1u) + next(state);
    const float along = static_cast<float>(row) + next(state);
    place.x = across / static_cast<float>(side);
    place.z = along / static_cast<float>(side);
    place.x -= place.x >= 1.0f ? 1.0f : 0.0f;
    place.size = 0.8f + 0.4f * next(state);
    place.edgeX = next(state) - 0.5f;
    place.edgeZ = next(state) - 0.5f;
    return place;
}

// Whether they stand so, or in their rows.
bool scatters();
void setScatters(bool on);

} // namespace grass
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_GRASSSCATTER_H
