// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.

#include "SmokeClouds.h"

#include <vector>

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../../../AI/AIInterface/AutoControllerTemplate.h"     // autoControllerLog
#include "../../../Core/System.h"
#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

namespace {

struct Cloud
{
    IObject* projectile;    // null once it is gone
    Vec3     at;
    Settings settings;
    double   launched;
};

std::vector<Cloud>& clouds()
{
    static std::vector<Cloud>* const all = new std::vector<Cloud>;  // projectiles may outlive statics
    return *all;
}

// The world time starts again with each map: a cloud launched later than now is from the last one.
bool gone(const Cloud& cloud, double now)
{
    return now < cloud.launched || now - cloud.launched >= cloud.settings.lifetime();
}

} // namespace

void follow(IObject* projectile, const Settings& settings)
{
    leave(projectile, 0);
    const Cloud cloud = { projectile, projectile->getAbsolutePosition(), settings, WorldPref::getWorldTime() };
    clouds().push_back(cloud);
}

void burst(const Vec3& at, const Settings& settings)
{
    const Cloud cloud = { 0, at, settings, WorldPref::getWorldTime() };
    clouds().push_back(cloud);
}

void leave(const IObject* projectile, const Vec3* at)
{
    std::vector<Cloud>& all = clouds();
    for (std::vector<Cloud>::iterator it = all.begin(); it != all.end(); ++it)
    {
        if (!it->projectile || it->projectile != projectile)
            continue;
        if (at)
            it->at = *at;
        it->projectile = 0;
    }
}

bool hides(const Vec3& from, const Vec3& to)
{
    std::vector<Cloud>& all = clouds();
    if (all.empty())
        return false;
    const double now = WorldPref::getWorldTime();
    float metres = 0.0f;
    for (std::vector<Cloud>::size_type i = 0; i < all.size();)
    {
        Cloud& cloud = all[i];
        if (gone(cloud, now))
        {
            all.erase(all.begin() + i);
            continue;
        }
        ++i;
        if (cloud.projectile)
            cloud.at = cloud.projectile->getAbsolutePosition();
        const float age = static_cast<float>(now - cloud.launched);
        metres += densityAt(cloud.settings, age)
                * smokeBetween(from.x, from.y, from.z, to.x, to.y, to.z, cloud.at.x, cloud.at.y, cloud.at.z,
                               radiusAt(cloud.settings, age));
    }
    return metres >= kClearMetres;
}

bool gasAt(const Vec3& at, Vec3& middle, float& radius)
{
    const std::vector<Cloud>& all = clouds();
    const double now = all.empty() ? 0.0 : WorldPref::getWorldTime();
    for (std::vector<Cloud>::size_type i = 0; i < all.size(); ++i)
    {
        const Cloud& cloud = all[i];
        if (!cloud.settings.gas || gone(cloud, now))
            continue;
        const Vec3 on = cloud.projectile ? cloud.projectile->getAbsolutePosition() : cloud.at;
        const float age = static_cast<float>(now - cloud.launched), reach = radiusAt(cloud.settings, age);
        const float x = at.x - on.x, y = at.y - on.y, z = at.z - on.z;
        if (!(reach > 0.0f) || !(densityAt(cloud.settings, age) > 0.25f) || x * x + y * y + z * z >= reach * reach)
            continue;
        middle = on;
        radius = reach;
        return true;
    }
    return false;
}

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice
