// [CHOSEN, not recovered] docs/jobs.md. ObjectManager::intersectLine for several threads at once: what a line asks, what one thread
// works with, and what it finds. Reading the world stores into it (cached transforms, radii, root parents, the cullers' query
// members); ObjectManager::readLine works the same values out without storing them and notes whose are still to be stored.

#ifndef SCENE_OBJECT_LINEREADER_H
#define SCENE_OBJECT_LINEREADER_H

#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {
namespace world {

class IObject;

// The arguments of intersectLine, with a filter that two queries can be compared by. The filter accepts every surface
// (ObjectPredicator::predicateSurface).
struct LineQuery
{
    // ObjectPredicator::predicate, reading only: any thread calls it. `root` is the root parent of `object`.
    typedef bool (*Accepts)(const LineQuery& query, const IObject* object, const IObject* root);

    Vec3         from;
    Vec3         direction;         // to the other end of the line, not normalised
    Accepts      accepts;           // 0 accepts every object
    const void*  subject[3];        // what `accepts` compares with
    unsigned int flags;             // ObjectPredicator::getFlags
    bool         includeDynamic;
    bool         firstHit;          // of each object, its first face met rather than its nearest
                                    // No template class is excluded, as none of the callers does.
};

// What the shipped accessors would have stored in an object on the way.
struct StaleRead
{
    enum { kTransform = 1, kPosition = 2, kRadius = 4, kInverse = 8, kRoot = 16 };

    IObject*     object;
    unsigned int reads;
};

// Whether reading the transform of this object stores something even when it is up to date: LightSource::getAbsoluteTransformation
// marks a light that has moved.
bool readingMarks(IObject* object);

// One thread's own.
struct LineScratch
{
    std::vector<IObject*>  candidates;
    std::vector<IObject*>  objects;
    std::vector<StaleRead> stale;
};

struct LineStop
{
    bool     settled;               // false: only the shipped query can answer, for example because a soldier is to be posed
    bool     met;                   // anything on the way; the shipped query leaves its result alone when there is nothing
    IObject* object;                // the nearest one met, or 0
    Vec3     point;
    Vec3     normal;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif
