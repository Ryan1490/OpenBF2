// Package C (ai-w1-c-actions): recovered from libaidll.so 1.5.3153 (ia-32); ELF addresses on every body.

// static init: ELF 0x1EC520 (__tcf_0 0x1EC580, _GLOBAL__I 0x1EC5B0): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "BAPCConPrecision.h"

#include "BAPAAimAt.h"
#include "BAPActionInline.h"
#include "WeatherSight.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIBot/AutoControllerLog.h"   // [CHOSEN] AIX diagnostics

#include <cfloat>
#include <cmath>

namespace dice {
namespace hfe {
namespace ai {

namespace {

// The function-static `negativeYLimitFactor` of BAPCConPrecision::evaluate (ELF .data 0x4B95A4).
const float negativeYLimitFactor = 0.1f;

} // namespace

// ELF 0x1EBAF0 (C1; C2 0x1EBA40): against an aim action.
BAPCConPrecision::BAPCConPrecision(unsigned int target, BAPAAimAt* aim, float precision, bool waitForBest,
                                   bool limitPositiveY, bool noAngleCheck)
{
    m_target = target;
    m_precisionSqr = 0.01f <= precision * precision ? precision * precision : 0.01f;
    m_precision = 0.1f <= precision ? precision : 0.1f;
    m_aim = aim;
    m_bestDistanceSqr = FLT_MAX;
    m_aimValid = 0;
    m_aimDirection = 0;
    m_waitForBest = waitForBest;
    m_noAngleCheck = noAngleCheck;
    m_limitPositiveY = limitPositiveY;
    if (!noAngleCheck)
        m_angleLimit =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libAtanfStored // ELF 001EBADA / 001EBB8A
#else
std::atan
#endif
(m_precision / 50.0f);
}

// ELF 0x1EBC50 (C1; C2 0x1EBBA0): against BAPWrapperAiming's output variables.
BAPCConPrecision::BAPCConPrecision(unsigned int target, BAPVariable<bool>* aimValid, BAPVariable<Vec3>* aimDirection,
                                   BAPVariable<Vec3>* aimPoint, float precision, bool waitForBest,
                                   bool limitPositiveY, bool noAngleCheck)
{
    m_target = target;
    m_precisionSqr = 0.01f <= precision * precision ? precision * precision : 0.01f;
    m_aim = 0;
    m_bestDistanceSqr = FLT_MAX;
    m_precision = 0.1f <= precision ? precision : 0.1f;
    m_waitForBest = waitForBest;
    m_aimValid = aimValid;
    m_aimDirection = aimDirection;
    m_aimPoint = aimPoint;
    m_noAngleCheck = noAngleCheck;
    m_limitPositiveY = limitPositiveY;
    if (!noAngleCheck)
        m_angleLimit =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libAtanfStored // ELF 001EBC3F / 001EBCEF
#else
std::atan
#endif
(m_precision / 50.0f);
}

// ELF 0x1EBD20 (D1; D0 0x1EBD40): base only.
BAPCConPrecision::~BAPCConPrecision()
{
}

// ELF 0x1EBD80. True when the shot would hit within the precision. Without the target
// information: false.
// Aim action: needs a valid aim; an "aimer only" weapon pointing exactly along the last aim vector
// (dot >= 1 with the aimer transform's row 2) fires at once. Otherwise the miss is the distance
// between the predicted target position and the Aimer's impact position at the impact time; with
// m_waitForBest the condition waits while the miss still shrinks and fires on the first shot that
// is no better than the best so far (when that best was within the precision). Every positive
// answer stamps BotMain::setHadPrecisionTimeStamp(now); the "still improving" path stamps when
// within the precision but answers false (0x1EC41A..0x1EC43D).
// Variables: needs the valid flag; the miss is the angle between the weapon's projectile-origin
// row 2 and the aim direction (unless m_noAngleCheck), then the offset of that row from the aim
// direction scaled by the distance to the aim point: horizontally within the precision and
// vertically (signed square) within +-20% of it (the lower bound times negativeYLimitFactor, the
// upper one too when m_limitPositiveY). Vehicles close to a non-soldier target (|dy| < 5, < 15 m)
// and vehicles using static attacks skip the angle and vertical checks.
bool BAPCConPrecision::evaluate(Bot* bot)
{
    Information* target = bapinline::info(m_target);
    if (!target)
        return false;
    if (!weatherShows(bot, target)) {
        m_bestDistanceSqr = FLT_MAX;
        return false;
    }
    Information* self = bapinline::info(bot->getCurrentEquipment());

    if (!m_aimValid) {
        if (!m_aim->isAimingValid())
            return false;
        double impactTime;
        m_aim->getImpactTime(impactTime);
        Vec3 lastAim = bapinline::vec3(0.0f, 0.0f, 0.0f);
        m_aim->getLastAimVec(lastAim);
        IPIArmament* armament = self->getArmament();
        WeaponInfo* weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
        if (weapon && weapon->useAimerOnly()) {
            const Mat4* t = m_aim->getAimerTransform();
            if (1.0f <= t->m[10] * lastAim.z + t->m[8] * lastAim.x + t->m[9] * lastAim.y) {
                static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
                return true;
            }
        }
        Vec3 predicted = bapinline::vec3(0.0f, 0.0f, 0.0f);
        m_aim->getPredictedPosition(predicted);
        Vec3 impact = bapinline::vec3(0.0f, 0.0f, 0.0f);
        if (!m_aim->getImpactPosition(impact, impactTime - bapinline::gameTime()))
            return false;
        const Vec3 miss = bapinline::sub(predicted, impact);
        const float d = miss.z * miss.z + miss.x * miss.x + miss.y * miss.y;
        if (bot->isAutoController() && autoControllerLogDue(0x80000u + bot->getBotId(), 0.25))   // [CHOSEN] AIX diagnostics (temporary)
            autoControllerAiLog("bot %u precision(aim): miss %.1f m allowed %.1f m impact in %.2f s waitForBest %d",
                bot->getBotId(), std::sqrt(d), m_precision, impactTime - bapinline::gameTime(), m_waitForBest ? 1 : 0);
        if (!m_waitForBest) {
            if (m_precisionSqr <= d)
                return false;
            static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
            return true;
        }
        const float best = m_bestDistanceSqr;
        if (best <= 0.01f || best <= d) {
            m_bestDistanceSqr = FLT_MAX;
            if (m_precisionSqr < best)
                return false;
            static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
            return true;
        }
        m_bestDistanceSqr = d;
        if (d <= m_precisionSqr)
            static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
        return false;
    }

    if (!m_aimValid->m_value)
        return false;
    Information* own = bapinline::info(bot->getCurrentEquipment());   // re-read; not null-checked
    IPIArmament* armament = own->getArmament();
    WeaponInfo* weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
    if (!weapon)
        return false;
    const Vec3& point = m_aimPoint->m_value;
    const Vec3& from = own->getPosition();
    const Vec3 toPoint = bapinline::sub(point, from);
    float distance = std::sqrt(toPoint.x * toPoint.x + toPoint.y * toPoint.y + toPoint.z * toPoint.z);
    bool closeVehicle = false;
    if (5.0f <= std::fabs(point.y - from.y)) {
    } else if (!target->isOfType(ITSoldier)) {
        if (!own->isOfType(ITSoldier) && distance < 15.0f)
            closeVehicle = true;
    }
    bool staticAttack = false;
    if (!own->isOfType(ITSoldier))
        staticAttack = static_cast<BotMain*>(bot)->getUseStaticAttack();

    const Vec3 aim = m_aimDirection->m_value;
    const Mat4& origin = weapon->getProjectileOrigin();
    const Vec3 forward = bapinline::vec3(origin.m[8], origin.m[9], origin.m[10]);
    if (bot->isAutoController() && autoControllerLogDue(0x80000u + bot->getBotId(), 0.25))   // [CHOSEN] AIX diagnostics (temporary)
    {
        float c = forward.x * aim.x + forward.y * aim.y + forward.z * aim.z;
        c = c < -1.0f ? -1.0f : (1.0f < c ? 1.0f : c);
        const float hx = (forward.x - aim.x) * distance;
        const float hz = (forward.z - aim.z) * distance;
        const float vy = (forward.y - aim.y) * distance;
        autoControllerAiLog("bot %u precision(var): dist %.0f angle %.2f/%.2f deg horiz %.1f/%.1f m vert %.1f m"
            " (allowed +%.1f/-%.1f) close %d static %d", bot->getBotId(), distance, std::acos(c) * 57.29578f,
            m_angleLimit * 57.29578f, std::sqrt(hx * hx + hz * hz), m_precision, vy,
            std::sqrt(m_precisionSqr * 0.2f * (m_limitPositiveY ? negativeYLimitFactor : 1.0f)),
            std::sqrt(m_precisionSqr * 0.2f * negativeYLimitFactor), closeVehicle ? 1 : 0, staticAttack ? 1 : 0);
    }
    // [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, indirect fire gate): the tests
    // below take the lateral error from the horizontal parts of the barrel and aim directions,
    // which a high arc shrinks by its cosine (about 1/7 at 82 deg), and a static seat skips the
    // elevation test, so artillery fired 1 to 2 deg off. An indirect weapon is judged on where
    // the round lands: lateral = azimuth error x horizontal distance, range = elevation error x
    // the range's sensitivity to elevation (2 R / |tan 2e| on flat ground, capped at 40 R).
    if (weapon->getIndirect()) {
        const float fh = std::sqrt(forward.x * forward.x + forward.z * forward.z);
        const float ah = std::sqrt(aim.x * aim.x + aim.z * aim.z);
        if (!(fh > 0.0001f) || !(ah > 0.0001f))
            return false;
        float cy = (forward.x * aim.x + forward.z * aim.z) / (fh * ah);
        cy = cy < -1.0f ? -1.0f : (1.0f < cy ? 1.0f : cy);
        const float azimuthError = std::acos(cy);
        const float aimElevation = std::atan2(aim.y, ah);
        const float elevationError = std::fabs(std::atan2(forward.y, fh) - aimElevation);
        const float horizontal = std::sqrt(toPoint.x * toPoint.x + toPoint.z * toPoint.z);
        const float t2 = std::fabs(std::tan(aimElevation * 2.0f));
        const float sensitivity = t2 > 0.05f ? 2.0f / t2 : 40.0f;
        const float lateral = horizontal * azimuthError;
        const float range = horizontal * sensitivity * elevationError;
        const bool pass = lateral < m_precision && range < m_precision;
        if (autoControllerLogDue(0xA0000u + bot->getBotId(), 1.0))   // [CHOSEN] AIX diagnostics (temporary)
            autoControllerAiLog("bot %u indirect gate: dist %.0f elev %.1f deg az err %.2f deg el err %.2f deg"
                " -> lateral %.1f m range %.1f m (allowed %.1f) %s", bot->getBotId(), horizontal,
                aimElevation * 57.29578f, azimuthError * 57.29578f, elevationError * 57.29578f,
                lateral, range, m_precision, pass ? "FIRE" : "hold");
        return pass;
    }
    // [CHOSEN, not recovered] AIX: an aircraft within 200 m crosses the sky faster than a turret
    // slews (head-on passes failed 13 of 16 checks): angle limit at least 15 deg there.
    const bool airTarget = target->isOfType(ITAir);
    float angleLimit = m_angleLimit;
    if (airTarget && distance < 200.0f && angleLimit < 0.2618f)
        angleLimit = 0.2618f;
    if (!m_noAngleCheck && !closeVehicle && !staticAttack) {
        float c = forward.x * aim.x + forward.y * aim.y + forward.z * aim.z;
        if (c < -1.0f)
            c = -1.0f;
        else if (1.0f < c)
            c = 1.0f;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 001EC07F..001EC096: only ordered limit > angle proceeds.
        if (!bf2x87::quietGreater(bf2x87::wide(angleLimit), bf2x87::libAcosf(c))) // ELF 001EC07F
#else
        if (angleLimit <= std::acos(c))
#endif
            return false;
    }
    const float ox = (forward.x - aim.x) * distance;
    const float oz = (forward.z - aim.z) * distance;
    const float oy = (forward.y - aim.y) * distance;
    const float sign = oy <= 0.0f ? (0.0f <= oy ? 0.0f : -1.0f) : 1.0f;
    const float verticalSqr = oy * oy * sign;
    // [CHOSEN, not recovered] AIX: against an aircraft the allowed miss grows with range (4 % of
    // it): a turret tracking a jet lags its lead point by more than a fixed 8 m at 400 m and the
    // AA held its fire most of the time (test 15/12: 20 % of the checks passed, median lag 18 m).
    float precisionSqr = m_precisionSqr;
    if (airTarget && 0.04f * distance > m_precision)
        precisionSqr = 0.0016f * distance * distance;
    if (airTarget && distance < 200.0f && precisionSqr < 144.0f)
        precisionSqr = 144.0f;   // 12 m within 200 m
    float upper = precisionSqr * 0.2f;
    const float lower = -upper;
    // [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, air-target vertical tolerance): the
    // lower bound (a tenth of the upper) keeps a soldier from firing into the ground; against an
    // aircraft there is no ground behind the target, so the tolerance is the same both ways.
    const float lowerLimit = airTarget ? lower : lower * negativeYLimitFactor;
    if (m_limitPositiveY && !airTarget)
        upper = upper * negativeYLimitFactor;
    if (precisionSqr < ox * ox + oz * oz)
        return false;
    if (!closeVehicle && !staticAttack) {
        if (upper < verticalSqr)
            return false;
        if (verticalSqr < lowerLimit)
            return false;
    }
    return true;
}

// ELF 0x1EC510
BAPConditionType BAPCConPrecision::getConditionType() const
{
    return BAPCTPrecision;   // 1
}

} // namespace ai
} // namespace hfe
} // namespace dice
