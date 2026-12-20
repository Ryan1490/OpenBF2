// [CHOSEN, not recovered] docs/jobs.md. What a host may lend ObjectDrawer's visual update, so that work the objects of one set hand
// over (the poses of soldiers) is done side by side before anything reads it. Registered as a simple singleton; without one, and in
// every host that registers none, the visual update runs as shipped.

#ifndef SCENE_OBJECT_VISUALUPDATEBATCH_H
#define SCENE_OBJECT_VISUALUPDATEBATCH_H

namespace dice {
namespace hfe {
namespace world {

class IObject;

struct VisualUpdateBatch
{
    void (*begin)();                    // before the first object of a set
    void (*before)(IObject* object);    // before `object` is read and updated
    void (*end)();                      // after the last one: nothing is left to do
};

const char* const kVisualUpdateBatchName = "VisualUpdateBatch";

} // namespace world
} // namespace hfe
} // namespace dice

#endif
