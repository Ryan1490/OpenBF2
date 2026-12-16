// [CHOSEN, not recovered] Bot fire log. See BotFireLog.h; the pure parts are in BotFireLogMath.h.

#include "BotFireLog.h"
#include "BotFireLogMath.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "../../Core/Ids.h"
#include "../../Core/System.h"   // WorldPref::getWorldTime
#include "../../Core/WeakPtr.h"
#include "../../Math/Vec3.h"
#include "../../Physics/IPhysicsNode.h"
#include "../GameLogic/Player.h"   // isAutoController
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IPlayerControlObjectTemplate.h"
#include "../Objects/ObjectLayoutAccess.h"

namespace dice {
namespace hfe {
namespace firelog {

namespace {

const double kMaxFlight = 15.0;            // a shot still flying after that is written as "timeout"
const std::size_t kMaxShots = 2048;        // shots followed at once; more are not logged
const float kSoldierCentre = 0.9f;         // [CHOSEN] a soldier's origin is at his feet
const double kAccelerationWindow = 0.1;    // the target's acceleration over at least this

int mask()
{
    static const int value = parseMask(std::getenv("BF2_FIRE_LOG"));
    return value;
}

std::FILE* file()
{
    static std::FILE* f = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        f = std::fopen("BotFire.log", "w");
        if (f)
            std::fprintf(f, "# BF2_FIRE_LOG %d: one line per bot shot (BotFireLog.cpp)\n", mask());
    }
    return f;
}

V3 v3(const Vec3& v)
{
    V3 r = {v.x, v.y, v.z};
    return r;
}

world::IPhysicsNode* nodeOf(world::IObject* object)
{
    return static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(object));
}

bool isSoldier(const world::IObject* object)
{
    return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_SoldierTemplate;
}

V3 aimPoint(world::IObject* target)
{
    V3 p = v3(target->getAbsolutePosition());
    if (isSoldier(target))
        p.y += kSoldierCentre;
    return p;
}

V3 velocityOf(world::IObject* object)
{
    world::IObject* const root = world::getRootParent(object);
    world::IPhysicsNode* const node = root ? nodeOf(root) : 0;
    if (!node)
    {
        V3 zero = {0.0f, 0.0f, 0.0f};
        return zero;
    }
    return v3(node->getAbsolutePositionalSpeed());
}

bool flying(world::IObject* projectile)
{
    if (!projectile || projectile->isObjectDestroyed() || projectile->getObjectInDestroyList()
        || projectile->getParent())
        return false;
    world::IPhysicsNode* const node = nodeOf(projectile);
    return node && node->getEnabled() && !node->getIsSleeping();
}

std::string nameOf(const world::IObject* object)
{
    return object && object->getTemplate() ? object->getTemplate()->getName() : std::string("-");
}

struct Aim
{
    WeakPtr<world::IObject> target;
    V3 velocity;
    double sampledAt;
    float acceleration;
    bool sampled;
};

struct Shot
{
    WeakPtr<world::IObject> projectile;
    world::IObject* projectileKey;   // only compared, never used
    WeakPtr<world::IObject> target;
    int playerId;
    int category;
    std::string weapon;
    std::string targetName;
    double firedAt;
    float range;
    float projectileSpeed;
    float deviation;
    float targetSpeed;
    float targetAcceleration;
    float radius;
    V3 fireVelocity;
    V3 start;
    V3 lastPosition;
    V3 lastRelative;
    double lastAt;
    float closest;
    double closestAt;
    V3 closestRelative;
    V3 closestTargetVelocity;
    bool hit;
};

std::map<int, Aim>& aims()
{
    static std::map<int, Aim> table;
    return table;
}

std::vector<Shot>& shots()
{
    static std::vector<Shot> table;
    return table;
}

void write(const Shot& s, const char* end)
{
    std::FILE* const f = file();
    if (!f)
        return;
    const Miss miss = missAxes(s.closestRelative, s.fireVelocity, s.closestTargetVelocity);
    const V3 travel = {s.lastPosition.x - s.start.x, s.lastPosition.y - s.start.y, s.lastPosition.z - s.start.z};
    std::fprintf(f,
                 "[%9.2f] bot %d %s %s -> %s | range %.0f m, projectile %.0f m/s, deviation %.2f | "
                 "target %.1f m/s, %.1f m/s2 | closest %.1f m after %.2f s (radius %.1f) | "
                 "miss up %.1f right %.1f lead %.1f | last %.0f m from target, %.0f m flown | hit %d | %s\n",
                 s.firedAt, s.playerId, categoryName(s.category), s.weapon.c_str(), s.targetName.c_str(),
                 s.range, s.projectileSpeed, s.deviation, s.targetSpeed, s.targetAcceleration, s.closest,
                 s.closestAt - s.firedAt, s.radius, miss.up, miss.right, miss.lead, length(s.lastRelative),
                 length(travel), s.hit ? 1 : 0, end);
    std::fflush(f);
}

} // namespace

bool enabled()
{
    return mask() != 0;
}

void setTarget(world::IPlayer* shooter, world::IObject* target)
{
    if (!enabled() || !shooter)
        return;
    const int id = shooter->getId();
    if (!target)
    {
        aims().erase(id);
        return;
    }
    Aim& aim = aims()[id];
    if (aim.target.get() == target)
        return;
    aim.target = target->getWeakPtr();
    aim.sampled = false;
    aim.acceleration = 0.0f;
}

void shot(world::IPlayer* shooter, world::IObject* firearm, world::IObject* projectile,
          const Vec3& velocity, float deviation)
{
    if (!enabled() || !shooter || !projectile)
        return;
    std::map<int, Aim>::iterator aim = aims().find(shooter->getId());
    if (aim == aims().end())
        return;
    world::IObject* const target = aim->second.target.get();
    world::IObject* const seat = shooter->getVehicle();
    if (!target || !seat || !aimedShot(length(v3(velocity))))
        return;

    int driverCategory = -1;
    world::IObject* const root = world::getRootParent(seat);
    if (root == seat && root->getTemplate())
    {
        const world::IPlayerControlObjectTemplate* const pco =
            static_cast<const world::IPlayerControlObjectTemplate*>(
                root->getTemplate()->queryInterface(world::IID_IPlayerControlObjectTemplate));
        if (pco)
            driverCategory = pco->getVehicleCategory();
    }
    const int cat = category(static_cast<Player*>(shooter)->isAutoController(), isSoldier(seat), driverCategory);
    if (!(mask() & cat))
        return;

    // A projectile taken back from the cache for a new shot ends the old one.
    for (std::size_t i = 0; i < shots().size(); ++i)
        if (shots()[i].projectileKey == projectile)
        {
            write(shots()[i], "projectile reused");
            shots().erase(shots().begin() + i);
            break;
        }
    if (shots().size() >= kMaxShots)
        return;

    const V3 at = v3(projectile->getAbsolutePosition());
    const V3 aimAt = aimPoint(target);
    Shot s;
    s.projectile = projectile->getWeakPtr();
    s.projectileKey = projectile;
    s.target = aim->second.target;
    s.playerId = shooter->getId();
    s.category = cat;
    s.weapon = nameOf(firearm);
    s.targetName = nameOf(world::getRootParent(target));
    s.firedAt = WorldPref::getWorldTime();
    s.lastRelative.x = at.x - aimAt.x;
    s.lastRelative.y = at.y - aimAt.y;
    s.lastRelative.z = at.z - aimAt.z;
    s.lastAt = s.firedAt;
    s.range = length(s.lastRelative);
    s.projectileSpeed = length(v3(velocity));
    s.deviation = deviation;
    s.targetSpeed = length(velocityOf(target));
    s.targetAcceleration = aim->second.acceleration;
    s.radius = world::getRootParent(target)->getPhysicBoundingRadius();
    s.closest = s.range;
    s.closestAt = s.firedAt;
    s.fireVelocity = v3(velocity);
    s.start = at;
    s.lastPosition = at;
    s.closestRelative = s.lastRelative;
    s.closestTargetVelocity = velocityOf(target);
    s.hit = false;
    shots().push_back(s);
}

void damage(world::IObject* owner, world::IObject* source)
{
    if (!source || !owner || shots().empty())
        return;
    for (std::size_t i = 0; i < shots().size(); ++i)
    {
        Shot& s = shots()[i];
        if (s.projectileKey != source)
            continue;
        world::IObject* const target = s.target.get();
        if (target && world::getRootParent(target) == world::getRootParent(owner))
            s.hit = true;
    }
}

void update()
{
    if (!enabled())
        return;
    const double now = WorldPref::getWorldTime();

    for (std::map<int, Aim>::iterator it = aims().begin(); it != aims().end();)
    {
        world::IObject* const target = it->second.target.get();
        if (!target)
        {
            aims().erase(it++);
            continue;
        }
        Aim& aim = it->second;
        if (!aim.sampled || now - aim.sampledAt >= kAccelerationWindow)
        {
            const V3 v = velocityOf(target);
            if (aim.sampled)
                aim.acceleration = acceleration(aim.velocity, v, static_cast<float>(now - aim.sampledAt));
            aim.velocity = v;
            aim.sampledAt = now;
            aim.sampled = true;
        }
        ++it;
    }

    for (std::size_t i = 0; i < shots().size();)
    {
        Shot& s = shots()[i];
        world::IObject* const projectile = s.projectile.get();
        world::IObject* const target = s.target.get();
        const char* end = 0;
        if (!target)
            end = "target gone";
        else if (!flying(projectile))
            end = "ended";
        else if (now - s.firedAt > kMaxFlight)
            end = "timeout";
        if (!end)
        {
            const V3 at = v3(projectile->getAbsolutePosition());
            const V3 aimAt = aimPoint(target);
            const V3 relative = {at.x - aimAt.x, at.y - aimAt.y, at.z - aimAt.z};
            float t = 0.0f;
            const float d = segmentClosest(s.lastRelative, relative, t);
            if (d < s.closest)
            {
                s.closest = d;
                s.closestAt = s.lastAt + (now - s.lastAt) * t;
                s.closestRelative.x = s.lastRelative.x + (relative.x - s.lastRelative.x) * t;
                s.closestRelative.y = s.lastRelative.y + (relative.y - s.lastRelative.y) * t;
                s.closestRelative.z = s.lastRelative.z + (relative.z - s.lastRelative.z) * t;
                s.closestTargetVelocity = velocityOf(target);
            }
            s.lastRelative = relative;
            s.lastPosition = at;
            s.lastAt = now;
            ++i;
            continue;
        }
        write(s, end);
        shots().erase(shots().begin() + i);
    }
}

void reset()
{
    for (std::size_t i = 0; i < shots().size(); ++i)
        write(shots()[i], "level unload");
    shots().clear();
    aims().clear();
}

} // namespace firelog
} // namespace hfe
} // namespace dice
