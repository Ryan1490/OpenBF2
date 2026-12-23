// [CHOSEN, not recovered] docs/grid-search.md. The frustum searches of a frame, without a visit to the objects that it has nothing to do
// for. The shipped overgrowth puts one object per tree in ObjectManager's static trees, for bullets and vehicles to meet, and draws the
// trees itself. Nothing else about the grid changes: same trees, same order, same answers to every other search.

#ifndef SCENE_OBJECT_GRIDSEARCH_H
#define SCENE_OBJECT_GRIDSEARCH_H

#include <vector>

namespace dice {
namespace hfe {

class Frustum;

namespace world {

class IObject;
class ObjectPredicator;

// What a search is after: one of these. An object has any number of them, a node of a static tree those of all the objects below it.
enum GridContent
{
    kGridMoves = 1,                 // it has mobile physics
    kGridMesh  = 2,                 // it has a geometry of its own, whatever its children have
    kGridDraws = 4                  // a frame may have something to do for it. An object without this one is still
};

struct GridMark
{
    unsigned int  still;            // 1 for a still object that a search for visible objects returns, 0 for any other
    unsigned char content;          // GridContent
};

// What ObjectDrawer, the renderer and the decals ask of the host. A simple singleton; a host that registers none (the editor, a
// retail executable) gets the shipped searches.
struct GridSearch
{
    // getObjectsFromGrid(frustum) if `collision`, else getNoCollisionObjectsFromGrid, for the visible objects. A still object may leave
    // a null in its place: ObjectDrawer's sort depends on where the objects without geometry are. False: use the shipped search.
    bool (*drawn)(bool collision, const Frustum& frustum, std::vector<IObject*>& out, float fadeStep);
    // getObjectsFromGridNoCullConst without a filter, less objects that have no geometry. False: the same.
    bool (*ahead)(const Frustum& frustum, std::vector<IObject*>& out);
    // The object has its first decal. It is never still again.
    void (*marked)(IObject* object);
    // BF2_GRID_CHECK: whether ObjectDrawer compares what it draws with the shipped searches, and what it found.
    bool (*checking)();
    void (*checked)(unsigned int compared, unsigned int different);
};

const char* const kGridSearchName = "GridSearch";

namespace gridsearch {

void registerHost();
void unregisterHost();

// game.gridSearch. False: every search as shipped, from the next one on. BF2_GRID_MARKS=0 has the last word.
bool isEnabled();
void setEnabled(bool enabled);

// getObjectsFromGrid(frustum) for a filter that requires mobile physics.
void moving(const Frustum& frustum, std::vector<IObject*>& out, ObjectPredicator& predicator);

} // namespace gridsearch
} // namespace world
} // namespace hfe
} // namespace dice

#endif
