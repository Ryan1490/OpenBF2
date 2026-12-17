// EntryPlaneAimAt (split out of BAPEntries.cpp by S0, bodies unchanged).

// static init: ELF 0x2C0B00 (__tcf_0 0x2C0B60, _GLOBAL__I 0x2C0B90): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "EntryPlaneAimAt.h"

#include "PlaneControl.h"
#include "VehicleControlInline.h"
#include "../AIUtils/TickArithmetic.h"
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAAimAtObject3d.h"
#include "../AIBotActionPlan/BAPCondition.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../Main/AIGuardLog.h"   // [CHOSEN, not recovered] crash-guard report line

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x2BFBD0 (C1; C2 0x2BFBB0).
EntryPlaneAimAt::EntryPlaneAimAt()
{
}

// ELF 0x2BFC10 (D1; D2 0x2BFBF0, D0 0x2BFC30).
EntryPlaneAimAt::~EntryPlaneAimAt()
{
}

// ELF 0x2C0BB0.
int EntryPlaneAimAt::getTargetId()
{
    return 6;
}

// ELF 0x2BFC70.
bool EntryPlaneAimAt::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace tick_arithmetic;
    const auto length3=[](const Vec3& v) {
        return bf2x87::rootFloat(forward(v,v));
    };
    const auto scale=[](Vec3& v,R inverse) {
        v={bf2x87::store(wide(v.x)*inverse),bf2x87::store(wide(v.y)*inverse),
           bf2x87::store(wide(v.z)*inverse)};
    };
    const auto horizontal=[](const Vec3& v) {
        return bf2x87::store(bf2x87::rootFloat(wide(v.x)*wide(v.x)+wide(v.z)*wide(v.z)));
    };
#endif
    BAPAAimAt3d* const aim = static_cast<BAPAAimAt3d*>(script);
    ok = true;
    done = false;
    if (aim->m_condition->evaluate(bot))
    {
        done = true;
        return true;
    }
    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
    if (!info)
    {
        done = true;
        ok = false;
        aim->m_floats1AC[0] = 3.1415927f;
        return true;
    }
    IPIArmament* const armament = info->getArmament();
    WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(
        armament->getWeapon(armament->getActiveWeapon()));
    IPIMobile* const mobile = info->getMobile();
    // [CHOSEN, not recovered] Crash guard (same pattern as the V022 AIDLL guards, not seen crashing):
    // retail uses the active weapon unchecked; without it the aim fails like a missing target.
    if (!weapon)
    {
        BF2_AI_GUARD("EntryPlaneAimAt::execute", "active weapon info missing", bot, armament->getActiveWeapon());
        done = true;
        ok = false;
        aim->m_floats1AC[0] = 3.1415927f;
        return true;
    }
    if (aim->getAimAtType() != 1)
    {
        done = true;
        ok = false;
        aim->m_floats1AC[0] = 3.1415927f;
        return true;
    }
    Information* const target = informationManager->getInformation(static_cast<BAPAAimAtObject3d*>(aim)->m_target);
    if (!target)
    {
        done = true;
        ok = false;
        aim->m_floats1AC[0] = 3.1415927f;
        return true;
    }
    Vec3 direction = {0.0f, 0.0f, 0.0f};
    Vec3 firingDirection = {0.0f, 0.0f, 0.0f};
    const Mat4& origin = weapon->getProjectileOrigin();
    const Mat4& targetTransform = target->getTransformation();
    float throttle = 1.0f;
    float distance;
    bool useForward = false;
    if (target->isOfType(ITAir))
    {
        const bool indirect = weapon->getIndirect();
        const float gravity = weapon->getGravityModifier();
        const float speed = weapon->getExitVelocity();
        const float drag = weapon->getDrag();
        bool solved = aim->getAimVec(origin, mobile->getSpeed(), direction, 0.5f, drag, speed, gravity, indirect);
        if (solved)
        {
            firingDirection = direction;
#if DEDICATED && !defined(_MSC_VER)
            distance=horizontal(direction);
#endif
        }
        else
        {
            if (!aim->getVectorToTarget(info->getPosition(), direction))
            {
                ok = false;
                done = true;
                return true;
            }
#if DEDICATED && !defined(_MSC_VER)
            const float length=bf2x87::store(length3(direction));
            R x=wide(direction.x),z=wide(direction.z);
            if (length>1) {
                solved=true;
                const R inverse=wide(1)/wide(length);
                x=x*inverse; z=z*inverse;
                scale(direction,inverse);
            }
            // ELF 002C0A80..002C09CF: normalized X/Z remain live into the horizontal root.
            distance=bf2x87::store(bf2x87::rootFloat(x*x+z*z));
#else
            const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
            if (length > 1.0f)
            {
                solved = true;
                const float inverse = 1.0f / length;
                direction.x *= inverse;
                direction.y *= inverse;
                direction.z *= inverse;
            }
#endif
        }
#if !(DEDICATED && !defined(_MSC_VER))
        distance = std::sqrt(direction.x * direction.x + direction.z * direction.z);
#endif
        useForward = !solved;
    }
    else
    {
        const bool indirect = weapon->getIndirect();
        const float gravity = weapon->getGravityModifier();
        const float speed = weapon->getExitVelocity();
        const float drag = weapon->getDrag();
        const bool solved = aim->getAimVec(origin, mobile->getSpeed(), direction, 0.75f, drag, speed, gravity, false);
        throttle = 0.5f;
        if (solved)
        {
            firingDirection = direction;
            if (indirect)
            {
#if DEDICATED && !defined(_MSC_VER)
                const Vec3 p={origin.m[12],origin.m[13],origin.m[14]},
                           q={targetTransform.m[12],targetTransform.m[13],targetTransform.m[14]};
                distance=bf2x87::store(distance3(p,q));
#else
                const float x = origin.m[12] - targetTransform.m[12];
                const float y = origin.m[13] - targetTransform.m[13];
                const float z = origin.m[14] - targetTransform.m[14];
                distance = std::sqrt(x * x + y * y + z * z);
#endif
                if (distance < 60.0f || distance > 300.0f)
                {
                    direction.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
                    if (length3(direction)>wide(1e-05f))
                        scale(direction,wide(1)/length3(direction));
#else
                    if (std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z) > 1e-05f)
                    {
                        const float inverse = 1.0f / std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
                        direction.x *= inverse;
                        direction.y *= inverse;
                        direction.z *= inverse;
                    }
#endif
                }
            }
            else
#if DEDICATED && !defined(_MSC_VER)
                distance=horizontal(direction);
#else
                distance = std::sqrt(direction.x * direction.x + direction.z * direction.z);
#endif
        }
        else
        {
            if (!aim->getVectorToTarget(info->getPosition(), direction))
            {
                ok = false;
                done = true;
                return true;
            }
#if DEDICATED && !defined(_MSC_VER)
            const R y=wide(20)+wide(direction.y);
            direction.y=bf2x87::store(y);
            distance=bf2x87::store(bf2x87::rootFloat(
                (wide(direction.x)*wide(direction.x)+y*y)+wide(direction.z)*wide(direction.z)));
            if (distance>1) scale(direction,wide(1)/wide(distance));
            else useForward=true;
#else
            direction.y = 20.0f + direction.y;
            distance = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
            if (distance > 1.0f)
            {
                const float inverse = 1.0f / distance;
                direction.x *= inverse;
                direction.y *= inverse;
                direction.z *= inverse;
            }
            else
                useForward = true;
#endif
        }
    }
    if (useForward || -0.7f > direction.y)
    {
        direction = info->getFaceing();
        direction.y = 0.0f;
        distance = 1.0f;
#if DEDICATED && !defined(_MSC_VER)
        normal3(direction);
#else
        vehiclecontrol::normalizeVec3(direction);
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    const float dt = bf2x87::store(wide(static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getTimeIncrease()));
#else
    const float dt = static_cast<float>(static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getTimeIncrease());
#endif
    const Vec3& speed = mobile->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 acceleration=tick_arithmetic::acceleration(speed,aim->m_vecA8,dt);
#else
    const float inverse = 1.0f / dt;
    const Vec3 acceleration = {(speed.x - aim->m_vecA8.x) * inverse,
                               (speed.y - aim->m_vecA8.y) * inverse,
                               (speed.z - aim->m_vecA8.z) * inverse};
#endif
    (void)acceleration;
    aim->m_vecA8 = speed;
    Mat4 inverseOrigin = {{1.0f, 0.0f, 0.0f, 0.0f,
                          0.0f, 1.0f, 0.0f, 0.0f,
                          0.0f, 0.0f, 1.0f, 0.0f,
                          0.0f, 0.0f, 0.0f, 1.0f}};
    inverseOrigin.setInverse(origin);
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 localDirection=tick_arithmetic::transform(direction,inverseOrigin.m);
    const Mat4& transform = info->getTransformation();
    const Vec3 steeringDirection=tick_arithmetic::transform(localDirection,transform.m);
#else
    const Vec3 localDirection = {
        direction.x * inverseOrigin.m[0] + direction.y * inverseOrigin.m[4] + direction.z * inverseOrigin.m[8],
        direction.x * inverseOrigin.m[1] + direction.y * inverseOrigin.m[5] + direction.z * inverseOrigin.m[9],
        direction.x * inverseOrigin.m[2] + direction.y * inverseOrigin.m[6] + direction.z * inverseOrigin.m[10]};
    const Mat4& transform = info->getTransformation();
    const Vec3 steeringDirection = {
        localDirection.x * transform.m[0] + localDirection.y * transform.m[4] + localDirection.z * transform.m[8],
        localDirection.x * transform.m[1] + localDirection.y * transform.m[5] + localDirection.z * transform.m[9],
        localDirection.x * transform.m[2] + localDirection.y * transform.m[6] + localDirection.z * transform.m[10]};
    const auto clamp = [](float value) {
        return -1.0f > value ? -1.0f : (value > 1.0f ? 1.0f : value);
    };
#endif
    if (aim->isAimVecValid())
    {
        const Mat4& weaponUp = weapon->getAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 upAxis={weaponUp.m[4],weaponUp.m[5],weaponUp.m[6]};
        const float pitch=tick_arithmetic::aimError(firingDirection,upAxis);
#else
        float dot = firingDirection.x * weaponUp.m[4] + firingDirection.y * weaponUp.m[5] + firingDirection.z * weaponUp.m[6];
        const float pitch =
std::acos(clamp(clamp(dot))) - 1.5707964f
;
#endif
        const Mat4& weaponRight = weapon->getAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 rightAxis={weaponRight.m[0],weaponRight.m[1],weaponRight.m[2]};
        float yaw=tick_arithmetic::aimError(firingDirection,rightAxis);
#else
        dot = firingDirection.x * weaponRight.m[0] + firingDirection.y * weaponRight.m[1] + firingDirection.z * weaponRight.m[2];
        float yaw =
std::acos(clamp(clamp(dot))) - 1.5707964f
;
#endif
        const Mat4& weaponForward = weapon->getAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 forwardAxis={weaponForward.m[8],weaponForward.m[9],weaponForward.m[10]};
        if (wide(0)>tick_arithmetic::forward(firingDirection,forwardAxis))
            yaw=bf2x87::store(wide(yaw<0 ? -3.1415927f : 3.1415927f)-wide(yaw));
#else
        dot = firingDirection.x * weaponForward.m[8] + firingDirection.y * weaponForward.m[9] + firingDirection.z * weaponForward.m[10];
        if (dot < 0.0f)
            yaw = (yaw < 0.0f ? -3.1415927f : 3.1415927f) - yaw;
#endif
        aim->m_floats1AC[1] = pitch;
        aim->m_floats1AC[0] = yaw;
    }
    else
    {
        aim->m_floats1AC[1] = 3.1415927f;
        aim->m_floats1AC[0] = 3.1415927f;
    }
    aim->m_vec24 = info->getFaceing();
    const Mat4& right = info->getTransformation();
    aim->m_vec30 = {right.m[0], right.m[1], right.m[2]};
    const Mat4& up = info->getTransformation();
    aim->m_vec3C = {up.m[4], up.m[5], up.m[6]};
    aim->m_floats1AC[3] = info->getPosition().y;
    ok = PlaneControl::aimAtDirection(bot, info, steeringDirection, distance, throttle, aim->m_float1A4,
                                     aim->m_vec24, aim->m_vec30, aim->m_vec3C, bot->getInput());
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
