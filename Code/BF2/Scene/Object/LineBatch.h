// [CHOSEN, not recovered] docs/jobs.md. Lines that a pass knows it will need, worked out side by side before it starts. The pass then
// asks for each one where the shipped code computes it; a line that was not foreseen is computed there as shipped. Registered as a
// simple singleton; a host that registers none computes every line where it is needed.

#ifndef SCENE_OBJECT_LINEBATCH_H
#define SCENE_OBJECT_LINEBATCH_H

#include "LineReader.h"

namespace dice {
namespace hfe {
namespace world {

enum LineAnswer
{
    kLineUnknown,                   // the caller computes it
    kLineUnknownTell,               // the same, then passes the result to `tell`
    kLineKnown
};

struct LineBatch
{
    // The start of a pass. False: lines are computed where they are needed, and `ask` and `run` are not called.
    bool (*begin)();
    void (*ask)(const LineQuery& query);
    // Answers what was asked. Until `end`, nothing a line can meet may move.
    void (*run)();
    // The result of intersectLine with these arguments; the three hit values are left alone where it leaves them alone.
    LineAnswer (*answer)(const LineQuery& query, bool includeTerrain, bool terrainTwoSided, bool& hit, IObject*& hitObject,
                         Vec3& hitPoint, Vec3& hitNormal);
    void (*tell)(const LineQuery& query, bool hit, const IObject* hitObject, const Vec3& hitPoint, const Vec3& hitNormal);
    void (*end)();
};

const char* const kLineBatchName = "LineBatch";

namespace linebatch {

void registerHost();
void unregisterHost();

} // namespace linebatch
} // namespace world
} // namespace hfe
} // namespace dice

#endif
