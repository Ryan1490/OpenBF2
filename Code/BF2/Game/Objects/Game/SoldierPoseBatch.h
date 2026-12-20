// [CHOSEN, not recovered] docs/jobs.md. The poses of third-person soldiers that follow one another in ObjectDrawer's visual update
// are computed side by side. A soldier hands over the last two things Soldier::applyAnimationsOnSkeleton does: the skeleton's
// transform, which reads and writes that skeleton only, and the item and weapon bones taken from it. The transforms of a run of
// soldiers go to Core/Jobs; what follows them is then done soldier by soldier in the order of the set. Whatever could read a pose
// that is still waiting brings the run to its end first, so each soldier ends up as it would one by one.

#ifndef GAME_OBJECTS_GAME_SOLDIERPOSEBATCH_H
#define GAME_OBJECTS_GAME_SOLDIERPOSEBATCH_H

#if !DEDICATED

#include <chrono>
#include <vector>

namespace dice {
namespace anim { class Skeleton; }
namespace hfe {
struct Mat4;
namespace world {

class IObject;
class Soldier;

namespace posebatch {

// Publishes world::VisualUpdateBatch for the renderer, and withdraws it.
void registerHost();
void unregisterHost();

// Soldier::applyAnimationsOnSkeleton calls it first. `thirdPersonVisual`: the call is the visual update of a living soldier in
// third person, the only one that may hand its pose over; any other call, and a soldier whose pose already waits, ends the run.
void beforeApply(const Soldier* soldier, bool thirdPersonVisual);

// In place of skeleton->transformUsedBones(&root, usedBones). True: the pose waits and `usedBones` was taken. False: the caller
// transforms now, as shipped.
bool defer(Soldier* soldier, anim::Skeleton* skeleton, const Mat4& root, std::vector<int>& usedBones);

// True right after defer() took `soldier`'s pose; the caller then hands over what it would do next with these.
bool deferred(const Soldier* soldier);
void setTail(void* geometry, IObject* item);

// Ends the run: every waiting pose is computed and followed up.
void flush();

// Around a soldier's visual update: only the pose it asks for itself may wait. With BF2_POSE_LOG, its time is counted too.
class VisualUpdate
{
public:
    explicit VisualUpdate(const Soldier* soldier);
    ~VisualUpdate();

private:
    VisualUpdate(const VisualUpdate&);
    VisualUpdate& operator=(const VisualUpdate&);

    const Soldier* m_outer;
    bool m_counts;
    std::chrono::steady_clock::time_point m_start;
};

// BF2_POSE_LOG: this skeleton holds a finished pose.
void posed(const anim::Skeleton* skeleton);

} // namespace posebatch
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif
