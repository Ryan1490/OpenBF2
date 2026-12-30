// [CHOSEN, not recovered] docs/retail-fixes.md, "A round is tested against a target on its way".

#include "TargetMotion.h"

#include "IPhysicsNode.h"
#include "SweptTarget.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Math/Quat.h"
#include "../Scene/Object/ObjectUtil.h"

#include <cstdlib>

namespace dice {
namespace hfe {
namespace world {
namespace target_motion {

namespace {

IPhysicsNode* nodeOf(const IObject& object)
{
    return static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(const_cast<IObject*>(&object)));
}

Mat4 blended(const Mat4& older, const Mat4& newer, float share)
{
    Quat a, b, between;
    a.fromMat(older);
    b.fromMat(newer);
    between.x = between.y = between.z = 0.0f;
    between.w = 1.0f;
    between.slerp(a, b, share);
    Mat4 pose = Mat4::getIdentity();
    between.toMat(pose);
    for (int i = 12; i < 15; ++i)
        pose.m[i] = older.m[i] + (newer.m[i] - older.m[i]) * share;
    return pose;
}

// The history of a node counts from the end of the last step, and answers with the present for anything up to one step.
Mat4 remembered(IPhysicsNode& node, float steps)
{
    if (node.hasLatencyCompensation())
        return node.getLatencyCompensatedTransformation(steps * swept::kStep * 1.00001f, 0);
    return node.getPrevTransformation();
}

} // namespace

bool asRetail()
{
    static const bool s_asked = std::getenv("BF2_RETAIL_SHOTS") != 0;
    return s_asked;
}

bool canMove(const IObject& other)
{
    const IObject* const root = getRootParent(const_cast<IObject*>(&other));
    IPhysicsNode* const node = root ? nodeOf(*root) : 0;
    return node && node->getIsMobile();
}

Mat4 poseBefore(IObject& other, float steps)
{
    const Mat4 present = other.getAbsoluteTransformation();
    IObject* const root = getRootParent(&other);
    IPhysicsNode* const node = root ? nodeOf(*root) : 0;
    if (!node || !(steps > 0.0f))
        return present;
    const Mat4 now = root->getAbsoluteTransformation();
    const Mat4 before = remembered(*node, steps > 1.0f ? steps : 1.0f);
    if (!swept::isMovement(before, now, steps))
        return present;
    const Mat4 then = steps < 1.0f ? blended(before, now, 1.0f - steps) : before;
    return root == &other ? then : swept::carried(present, now, then);
}

} // namespace target_motion
} // namespace world
} // namespace hfe
} // namespace dice
