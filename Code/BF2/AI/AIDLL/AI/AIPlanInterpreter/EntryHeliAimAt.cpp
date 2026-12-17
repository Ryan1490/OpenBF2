// Helicopter aiming plan entry.

// static init: ELF 0x2B6400 (__tcf_0 0x2B6460, _GLOBAL__I 0x2B6490): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "EntryHeliAimAt.h"

#include "HeliControl.h"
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
#include "../AIUtils/AixHeli.h"   // [CHOSEN] AIX: advanced helicopter flight

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x2B5380 (C1; C2 0x2B5360).
EntryHeliAimAt::EntryHeliAimAt()
{
}

// ELF 0x2B53C0 (D1; D2 0x2B53A0, D0 0x2B53E0).
EntryHeliAimAt::~EntryHeliAimAt()
{
}

// ELF 0x2B64B0.
int EntryHeliAimAt::getTargetId()
{
    return 6;
}

// ELF 0x2B5420.
bool EntryHeliAimAt::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using R=bf2x87::Real;
#endif
    BAPAAimAt3d* const aim = static_cast<BAPAAimAt3d*>(script);
    ok = true;
    done = false;
    if (aim->m_condition->evaluate(bot))
        done = true;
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
        BF2_AI_GUARD("EntryHeliAimAt::execute", "active weapon info missing", bot, armament->getActiveWeapon());
        done = true;
        ok = false;
        aim->m_floats1AC[0] = 3.1415927f;
        return true;
    }
    Information* target = 0;
    if (aim->getAimAtType() == 1)
    {
        target = informationManager->getInformation(static_cast<BAPAAimAtObject3d*>(aim)->m_target);
        if (!target)
        {
            done = true;
            ok = false;
            aim->m_floats1AC[0] = 3.1415927f;
            return true;
        }
    }
    Vec3 direction = {0.0f, 0.0f, 1.0f};
    Vec3 firingDirection = {0.0f, 0.0f, 0.0f};
    const Mat4& origin = weapon->getProjectileOrigin();
    const Vec3& velocity = mobile->getSpeed();
    const Vec3& position = info->getPosition();
    // shipped defect: point-aim statements leave target null, yet it is read here.
    // [CHOSEN, not recovered] Crash guard for that defect: a point aim (no target object) fails
    // instead of reading through null.
    if (!target)
    {
        BF2_AI_GUARD("EntryHeliAimAt::execute", "point aim has no target object", bot, aim->getAimAtType());
        done = true;
        ok = false;
        aim->m_floats1AC[0] = 3.1415927f;
        return true;
    }
    const Vec3& targetPosition = target->getPosition();
#if DEDICATED && !defined(_MSC_VER)
    const float distance=bf2x87::store(tick_arithmetic::distance3(position,targetPosition));
#else
    const float x = position.x - targetPosition.x;
    const float y = position.y - targetPosition.y;
    const float z = position.z - targetPosition.z;
    const float distance = std::sqrt(x * x + y * y + z * z);
#endif
    const bool airborne = target->isOfType(ITAir);
    bool solved;
    if (airborne)
    {
        const bool indirect = weapon->getIndirect();
        const float gravity = weapon->getGravityModifier();
        const float speed = weapon->getExitVelocity();
        const float drag = weapon->getDrag();
        solved = aim->getAimVec(origin, mobile->getSpeed(), direction, 0.5f, drag, speed, gravity, indirect);
        if (solved)
        {
            firingDirection = direction;
#if DEDICATED && !defined(_MSC_VER)
            tick_arithmetic::normal3(direction);
#else
            vehiclecontrol::normalizeVec3(direction);
#endif
        }
    }
    else
    {
        const bool indirect = weapon->getIndirect();
        const float gravity = weapon->getGravityModifier();
        const float speed = weapon->getExitVelocity();
        const float drag = weapon->getDrag();
        if (indirect)
        {
            const Vec3 stationary = {0.0f, 0.0f, 0.0f};
            solved = aim->getAimVec(origin, stationary, direction, 0.75f, drag, speed, gravity, false);
        }
        else
            solved = aim->getAimVec(origin, velocity, direction, 0.5f, drag, speed, gravity, false);
        if (solved)
        {
            firingDirection = direction;
            if (indirect)
                direction.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
            tick_arithmetic::normal3(direction);
#else
            vehiclecontrol::normalizeVec3(direction);
#endif
        }
    }
    if (!solved)
    {
        const bool found = aim->getVectorToTarget(info->getPosition(), direction);
        if (!found && !airborne)
        {
            ok = false;
            done = true;
        }
#if DEDICATED && !defined(_MSC_VER)
        tick_arithmetic::normal3(direction);
#else
        vehiclecontrol::normalizeVec3(direction);
#endif
        if (!found)
        {
            if (airborne)
            {
                ok = false;
                done = true;
            }
            return true;
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    const float dt = bf2x87::store(wide(static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getTimeIncrease())); // ELF 002B5969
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
    aim->m_vecA8 = speed;
    Mat4 inverseOrigin = {{1.0f, 0.0f, 0.0f, 0.0f,
                          0.0f, 1.0f, 0.0f, 0.0f,
                          0.0f, 0.0f, 1.0f, 0.0f,
                          0.0f, 0.0f, 0.0f, 1.0f}};
    inverseOrigin.setInverse(origin);
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 localDirection=tick_arithmetic::transform(direction,inverseOrigin.m);
    const Mat4& transform=info->getTransformation();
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
#endif
    // [INFERRED] inline clamp expansion; unordered input passes through these two tests.
    const auto clamp = [](float value, float low, float high) {
        return low > value ? low : (value > high ? high : value);
    };
    if (aim->isAimVecValid())
    {
#if DEDICATED && !defined(_MSC_VER)
        const Mat4& weaponUp=weapon->getAbsoluteTransformation();
        const Vec3 upAxis={weaponUp.m[4],weaponUp.m[5],weaponUp.m[6]};
        const float pitchArg=bf2x87::store(tick_arithmetic::clamp(tick_arithmetic::clamp(
            tick_arithmetic::forward(firingDirection,upAxis))));
        const float pitch=bf2x87::store(bf2x87::libAcosf(pitchArg)-wide(1.5707964f)); // ELF 002B5D7E
        const Mat4& weaponRight=weapon->getAbsoluteTransformation();
        const Vec3 rightAxis={weaponRight.m[0],weaponRight.m[1],weaponRight.m[2]};
        const float yawArg=bf2x87::store(tick_arithmetic::clamp(tick_arithmetic::clamp(
            tick_arithmetic::forward(firingDirection,rightAxis))));
        float yaw=bf2x87::store(bf2x87::libAcosf(yawArg)-wide(1.5707964f)); // ELF 002B5DFC
        const Mat4& weaponForward=weapon->getAbsoluteTransformation();
        const Vec3 forwardAxis={weaponForward.m[8],weaponForward.m[9],weaponForward.m[10]};
        if (wide(0)>tick_arithmetic::forward(firingDirection,forwardAxis))
            yaw=bf2x87::store(wide(yaw<0 ? -3.1415927f : 3.1415927f)-wide(yaw));
        aim->m_floats1AC[1]=pitch;
        aim->m_floats1AC[0]=yaw;
#else
        const Mat4& weaponUp = weapon->getAbsoluteTransformation();
        float dot = firingDirection.x * weaponUp.m[4] + firingDirection.y * weaponUp.m[5] + firingDirection.z * weaponUp.m[6];
        const float pitch = std::acos(clamp(clamp(dot, -1.0f, 1.0f), -1.0f, 1.0f)) - 1.5707964f;
        const Mat4& weaponRight = weapon->getAbsoluteTransformation();
        dot = firingDirection.x * weaponRight.m[0] + firingDirection.y * weaponRight.m[1] + firingDirection.z * weaponRight.m[2];
        float yaw = std::acos(clamp(clamp(dot, -1.0f, 1.0f), -1.0f, 1.0f)) - 1.5707964f;
        const Mat4& weaponForward = weapon->getAbsoluteTransformation();
        dot = firingDirection.x * weaponForward.m[8] + firingDirection.y * weaponForward.m[9] + firingDirection.z * weaponForward.m[10];
        if (dot < 0.0f)
            yaw = (yaw < 0.0f ? -3.1415927f : 3.1415927f) - yaw;
        aim->m_floats1AC[1] = pitch;
        aim->m_floats1AC[0] = yaw;
#endif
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
#if DEDICATED && !defined(_MSC_VER)
    const float asinInput=tick_arithmetic::pitchArgument(direction.y,aim->m_vec1C8.y);
    const float pitchRate=tick_arithmetic::pitchRate(bf2x87::libAsinf(asinInput),dt); // ELF 002B5C5E
#else
    const float difference = direction.y - aim->m_vec1C8.y;
    // 0x2B5C45..0x2B5C59: ja then fcmovnbe, so a NaN difference passes through to asin.
    const float asinInput = clamp(difference, -1.0f, 1.0f);
    const float pitchRate = clamp(std::asin(asinInput) / dt, -0.1f, 0.1f);
#endif
    aim->m_vec1C8 = direction;
    // [CHOSEN, not recovered] AIX: the advanced flight attacks from a standoff point (AixHeli.h).
    if (Information* const heli = aixheli::pilotedHelicopter(bot))
    {
        ok = aixheli::attack(bot, heli, target, weapon, steeringDirection, pitchRate) != 0;
        return true;
    }
    ok = HeliControl::aimAtDirection(bot, steeringDirection, distance, aim->m_float1A4, acceleration, pitchRate) != 0;
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
