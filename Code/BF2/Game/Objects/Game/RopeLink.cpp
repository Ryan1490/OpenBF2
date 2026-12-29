// Path:     [INFERRED] - see RopeLink.h.
// Contents: RopeLink's complete object surface, recovered from bf2.i64 and checked against
// bf2_w32ded.exe.

#include "RopeLink.h"

#include "GrapplingHookRope.h"
#include "ZiplineCollisionArithmetic.h"
#include "ObjectMotionArithmetic.h"
#include "../TemplateLeaves.h"
#include "../../../Core/Ids.h"
#include "../../../Physics/MomentArithmetic.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace world {

// ELF C2 0x81A5010 / C1 0x81A5070, PE counterpart. The final +0x14C dword is not written by
// either constructor; initialize later stores the owning soldier's kit type on the server.
RopeLink::RopeLink(const RopeLinkTemplate* objectTemplate)
    : SimpleObject(objectTemplate)
    , m_refCount(1)
    , m_rope(0)
    , m_startParticle(0)
    , m_endParticle(0)
    , m_climbDirection(0)
{
}

// /0x81A5100/0x81A5130: no owned tail state.
// BF2.exe 0x005FFF40; dedicated PE 0x0059F0B0; ELF D0 0x081A5130.
RopeLink::~RopeLink()
{
}

// . Explicit components preserve the shipped subtraction, half-scale, then add.
Vec3 RopeLink::getMidpoint()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 081A519B..081A51EA: difference and half-step stay live to the final sum.
    return moment_arithmetic::ropeMidpoint(m_startParticle->m_position,m_endParticle->m_position);
#else
    Vec3 midpoint;
    midpoint.x = (m_endParticle->m_position.x - m_startParticle->m_position.x) * 0.5f
               + m_startParticle->m_position.x;
    midpoint.y = (m_endParticle->m_position.y - m_startParticle->m_position.y) * 0.5f
               + m_startParticle->m_position.y;
    midpoint.z = (m_endParticle->m_position.z - m_startParticle->m_position.z) * 0.5f
               + m_startParticle->m_position.z;
    return midpoint;
#endif
}

// . Hook links place their model 60 percent along the segment and retain its forward
// direction; ordinary links use the midpoint and reverse it. Both construct the same orthonormal
// frame, exchange its first/third rows with the shipped sign flip, and raise the model by 0.05.
void RopeLink::setTransformation(const Vec3& start, const Vec3& end)
{
    const Vec3 rawDirection = {
        end.x - start.x,
        end.y - start.y,
        end.z - start.z
    };
    Vec3 direction = rawDirection;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 081A521D..081A5280 computes a discarded root from live differences.
    (void)traversal_arithmetic::root(object_motion_arithmetic::squaredDifference(end,start)); // ELF SQRTF 081A5669
    direction=zipline_collision_arithmetic::normal(direction); // ELF SQRTF 081A564F
#else
    const float lengthSquared = direction.x * direction.x +
                                direction.y * direction.y +
                                direction.z * direction.z;
    const float epsilon = 1.1920929e-7f;
    if (std::fabs(lengthSquared - 1.0f) >= epsilon)
    {
        if (std::fabs(lengthSquared) >= epsilon)
        {
            const float inverseLength = 1.0f / std::sqrt(lengthSquared);
            direction.x *= inverseLength;
            direction.y *= inverseLength;
            direction.z *= inverseLength;
        }
        else
        {
            direction.x = direction.y = direction.z = 0.0f;
        }
    }
#endif

    Mat4 transformation = Mat4::getIdentity();
    if (getTemplate()->getClassID() == CID_HookLinkTemplate)
    {
        static const float percent = 0.6f; // ds:0x8987DA4
#if DEDICATED && !defined(_MSC_VER)
        using namespace bf2x87;
        transformation.m[12]=store(add(mul(wide(rawDirection.x),wide(percent)),wide(start.x)));
        transformation.m[13]=store(add(mul(wide(rawDirection.y),wide(percent)),wide(start.y)));
        transformation.m[14]=store(add(mul(wide(percent),wide(rawDirection.z)),wide(start.z)));
#else
        transformation.m[12] = start.x + rawDirection.x * percent;
        transformation.m[13] = start.y + rawDirection.y * percent;
        transformation.m[14] = start.z + rawDirection.z * percent;
#endif
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        using namespace bf2x87;
        transformation.m[12]=store(add(mul(wide(rawDirection.x),wide(0.5f)),wide(start.x)));
        transformation.m[13]=store(add(mul(wide(rawDirection.y),wide(0.5f)),wide(start.y)));
        transformation.m[14]=store(add(mul(wide(0.5f),wide(rawDirection.z)),wide(start.z)));
#else
        transformation.m[12] = start.x + rawDirection.x * 0.5f;
        transformation.m[13] = start.y + rawDirection.y * 0.5f;
        transformation.m[14] = start.z + rawDirection.z * 0.5f;
#endif
        direction.x *= -1.0f;
        direction.y *= -1.0f;
        direction.z *= -1.0f;
    }

    transformation.m[13] += 0.05f;
    Vec3 up = { 0.0f, 0.0f, 1.0f };
    if (std::fabs(direction.x) < 0.1f && std::fabs(direction.y) < 0.1f)
    {
        up.y = 1.0f;
        up.z = 0.0f;
    }
    transformation.m[8] = direction.x;
    transformation.m[9] = direction.y;
    transformation.m[10] = direction.z;
    transformation.m[4] = up.x;
    transformation.m[5] = up.y;
    transformation.m[6] = up.z;
#if DEDICATED
    reinterpret_cast<Vec3*>(&transformation.m[0])->makeOrthonormalBasis(
        *reinterpret_cast<Vec3*>(&transformation.m[4]),
        *reinterpret_cast<Vec3*>(&transformation.m[8]));
#else
    // [CHOSEN, not recovered] docs/retail-fixes.md, "The links of a rope lie along it": retail (0x0059EF8E of bf2_w32ded.exe) keeps the axis that points upwards and bends the one along the link.
    const Vec3 across = { up.y * direction.z - up.z * direction.y, up.z * direction.x - up.x * direction.z, up.x * direction.y - up.y * direction.x };
    const float wide = std::sqrt(across.x * across.x + across.y * across.y + across.z * across.z);
    const Vec3 right = { wide > 0.0f ? across.x / wide : 0.0f, wide > 0.0f ? across.y / wide : 0.0f, wide > 0.0f ? across.z / wide : 0.0f };
    transformation.m[0] = right.x;
    transformation.m[1] = right.y;
    transformation.m[2] = right.z;
    transformation.m[4] = direction.y * right.z - direction.z * right.y;
    transformation.m[5] = direction.z * right.x - direction.x * right.z;
    transformation.m[6] = direction.x * right.y - direction.y * right.x;
#endif

    const Vec3 firstRow = {
        transformation.m[0], transformation.m[1], transformation.m[2]
    };
    const Vec3 thirdRow = {
        transformation.m[8], transformation.m[9], transformation.m[10]
    };
    transformation.m[0] = -thirdRow.x;
    transformation.m[1] = -thirdRow.y;
    transformation.m[2] = -thirdRow.z;
    transformation.m[8] = firstRow.x;
    transformation.m[9] = firstRow.y;
    transformation.m[10] = firstRow.z;

    const float scale = getTemplate()->getClassID() == CID_HookLinkTemplate ? 2.5f : 1.0f;
#if DEDICATED
    const float along = scale;
#else
    // As long as the piece of the rope that it stands for: one that is pulled has no gaps.
    const float length = std::sqrt(rawDirection.x * rawDirection.x + rawDirection.y * rawDirection.y + rawDirection.z * rawDirection.z);
    const float along = scale != 1.0f || !m_rope || m_rope->_float174 <= 0.0f ? scale : std::min(3.0f, std::max(0.1f, length / m_rope->_float174));
#endif
    transformation.m[0] *= along;
    transformation.m[1] *= along;
    transformation.m[2] *= along;
    transformation.m[4] *= scale;
    transformation.m[5] *= scale;
    transformation.m[6] *= scale;
    transformation.m[8] *= scale;
    transformation.m[9] *= scale;
    transformation.m[10] *= scale;

    setAbsoluteTransformation(transformation);
}

// deliberately no null guard.
// BF2.exe 0x005FFEC0: tail forward through the Rope at +154.
void RopeLink::setAwake()
{
    m_rope->setAwake();
}

void RopeLink::addRef() { ++m_refCount; }
int RopeLink::getRef() { return m_refCount; }
int RopeLink::release()
{
    const int left = --m_refCount;
    if (left == 0)
        delete this;
    return left;
}

// exactly two answers; the ConsoleSaveable subobject is not exposed.
void* RopeLink::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == IID_IObject)
        return const_cast<RopeLink*>(this);
    return 0;
}

// is a genuine five-byte empty override.
void RopeLink::initNetworkableComp()
{
}

} // namespace world
} // namespace hfe
} // namespace dice
