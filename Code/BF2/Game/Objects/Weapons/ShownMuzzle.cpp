// [CHOSEN, not recovered] See ShownMuzzle.h. Client images only; the dedicated server compiles this file empty.

#include "../../../Core/BuildConfig.h"
#include "ShownMuzzle.h"

#if !DEDICATED

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../Projectiles/GenericProjectile.h"
#include "../Projectiles/GenericProjectileTemplate.h"
#include "../../../Core/Ids.h"

namespace dice {
namespace hfe {
namespace world {
namespace shown_muzzle {

void give(GenericProjectile& round, IObject& part, const Mat4& origin)
{
    const IObject* const root = getRootParent(&part);
    if (!root || !root->getTemplate() || root->getTemplate()->getClassID() == CID_SoldierTemplate)
        return;                         // the weapon in the hands of a soldier is drawn somewhere else than it is
    // Its flash; of several, a launcher has one behind it as well, the one that is farthest ahead.
    Vec3 muzzle = part.getAbsolutePosition();
    float farthest = -kFarthest;
    for (IObject* child = part.getChild(); child; child = child->getSibling())
        if (child->getTemplate() && child->getTemplate()->getClassID() == CID_EffectBundleTemplate)
        {
            const Vec3 at = child->getAbsolutePosition();
            const float ahead = (at.x - origin.m[12]) * origin.m[8] + (at.y - origin.m[13]) * origin.m[9] + (at.z - origin.m[14]) * origin.m[10];
            if (ahead > farthest)
            {
                farthest = ahead;
                muzzle = at;
            }
        }
    round.leavesFrom(wayOf(origin, muzzle, static_cast<const GenericProjectileTemplate*>(round.getTemplate())->m_tracerConvergeDistance));
}

} // namespace shown_muzzle
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
