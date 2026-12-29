// [CHOSEN, not recovered] docs/smoke-volume.md. What smoke does not go through, taken from the level that is running.
#ifndef GAME_SMOKE_SMOKEWALLS_H
#define GAME_SMOKE_SMOKEWALLS_H

#include "SmokeVolume.h"
#include "../../Core/WeakPtr.h"

#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace world {
class IObject;
namespace smoke {

// Adds the ground, the water and every face about `middle` that a round does not fly through, three corners to a face, in the world. Not what moves, and not a material that one sees through
// (Material.isSeeThrough: leaves, wire). As far as a volume about that place reaches, or so many metres. The main thread alone. False: nothing but the ground and the water is there.
bool wallsAbout(const Vec3& middle, std::vector<Vec3>& corners, float metres = 1000.0f);

// What stood there, and in what shape: a wall that has been blown down has other faces, or is gone.
struct Stood
{
    WeakPtr<IObject> object;
    const void*      faces;
    Vec3             at;
};
// The same with the vehicles that stand still there, but for one that the smoke comes out of; and which things they all were.
bool wallsAbout(const Vec3& middle, std::vector<Vec3>& corners, std::vector<Stood>& stood);
bool haveChanged(const std::vector<Stood>& stood);

// The same of one object, for who wants more of a level than a volume has room for (Game/Lamps/LevelFaces.cpp): three corners and a material for each face.
bool standsStill(IObject* object);
void facesOfObject(IObject* object, std::map<unsigned int, bool>& known, std::vector<Vec3>& corners, std::vector<unsigned int>& materials);

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_SMOKE_SMOKEWALLS_H
