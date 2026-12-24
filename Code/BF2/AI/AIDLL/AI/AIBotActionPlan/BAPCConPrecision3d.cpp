// Recovered from libaidll.so (Linux 1.5.3153, ia-32, symbols); every body carries its ELF address.
// [PLATFORM] precision: the x87 build compares the squared miss distance in extended precision.

// static init: ELF 0x1ECA30 (__tcf_0 0x1ECA90, _GLOBAL__I 0x1ECAC0): <iostream>'s Init object only.
#include "../AIBot/AutoControllerLog.h"   // [CHOSEN] AIX diagnostics
#include "../AIKnowledge/Information.h"   // [CHOSEN] AIX
#include <map>
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "BAPCConPrecision3d.h"

#include <cfloat>
#include <cmath>

#include "../AIBot/BotMain.h"
#include "BAPAAimAt3d.h"
#include "BAPActionInline.h"
#include "WeatherSight.h"
#include "../AIUtils/AixSettings.h"   // [CHOSEN] AIX: aiSettings.flightSystem

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x1EC650 (C1; C2 0x1EC5D0)
BAPCConPrecision3d::BAPCConPrecision3d(unsigned int object, BAPAAimAt3d* aim, float precision, bool waitForClosest)
{
    m_precision = precision;
    m_object = object;
    m_precisionSq = precision * precision;
    m_aim = aim;
    m_waitForClosest = waitForClosest;
    m_bestDistanceSq = FLT_MAX;
    m_maxAngle =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libAtanfStored // ELF 001EC631 / 001EC6B1
#else
std::atan
#endif
(precision / 80.0f);
}

// ELF 0x1EC6F0 (D1 0x1EC6D0, D0 0x1EC710): base only.
BAPCConPrecision3d::~BAPCConPrecision3d()
{
}

// ELF 0x1EC750. The bot's own information is looked up and not used, as compiled.
bool BAPCConPrecision3d::evaluate(Bot* bot)
{
    if (!m_aim->isAimVecValid())
        return false;
    Information* const target = bapinline::info(m_object);
    if (!target)
        return false;
    if (!weatherShows(bot, target))
    {
        m_bestDistanceSq = FLT_MAX;
        return false;
    }
    bot->getCurrentEquipment();
    double impactTime;
    m_aim->getImpactTime(impactTime);
    Vec3 aimVec = bapinline::vec3(0.0f, 0.0f, 0.0f);
    m_aim->getLastAimVec(aimVec);
    const Mat4& transform = m_aim->getAimerTransform();
    float cosine = transform.m[8] * aimVec.x + transform.m[9] * aimVec.y + transform.m[10] * aimVec.z;
    if (cosine < -1.0f)
        cosine = -1.0f;
    else if (cosine > 1.0f)
        cosine = 1.0f;
    const float maxAngle = m_maxAngle;   // retail cone (the distance-dependent one was too tight)
    // [CHOSEN, not recovered] AIX: the allowed miss grows with range (3 % of it), so a gun firing
    // from 700 m in a dive is not held for a 15 m miss its own dispersion already exceeds.
    float precisionSq = m_precisionSq;
    Information* const self = aixsettings::advancedFlight() || static_cast<BotMain*>(bot)->isAutoController() ? bapinline::info(bot->getCurrentEquipment()) : 0;
    if (self)
    {
        const float range = std::sqrt(bapinline::lengthSqr(bapinline::sub(bapinline::info(m_object)->getPosition(),
                                                                          self->getPosition())));
        const float scaled = 0.03f * range;
        if (scaled * scaled > precisionSq)
            precisionSq = scaled * scaled;
    }
    {   // [CHOSEN] AIX diagnostics (temporary): the nose-angle gate, once per second per bot
        static std::map<int, double> s_angleLast;
        double& last = s_angleLast[bot->getBotId()];
        if (std::acos(cosine) > maxAngle && bapinline::gameTime() - last >= 1.0)
        {
            last = bapinline::gameTime();
            autoControllerAiLog("precision3d bot %d: angle %.1f > %.1f deg (blocked)", bot->getBotId(),
                std::acos(cosine) * 57.2958f, maxAngle * 57.2958f);
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    // FUCOMI: an unordered angle is not greater.
    if (bf2x87::quietGreater(bf2x87::libAcosf(cosine), bf2x87::wide(m_maxAngle))) // ELF 001EC84E
#else
    if (std::acos(cosine) > maxAngle)
#endif
        return false;

    Vec3 predicted = bapinline::vec3(0.0f, 0.0f, 0.0f);
    m_aim->getPredictedPosition(predicted);
    {   // [CHOSEN] AIX diagnostics (temporary), once per second per bot
        static std::map<int, double> s_last;
        double& last = s_last[bot->getBotId()];
        if (bapinline::gameTime() - last >= 1.0)
        {
            last = bapinline::gameTime();
            Vec3 impactNow;
            const bool haveImpact = m_aim->getImpactPosition(impactNow, impactTime - bapinline::gameTime());
            const float missSq = haveImpact ? bapinline::lengthSqr(bapinline::sub(predicted, impactNow)) : -1.0f;
            autoControllerAiLog("precision3d bot %d: angle %.1f/%.1f deg miss %.1f/%.1f m impact %d",
                bot->getBotId(), std::acos(cosine) * 57.2958f, maxAngle * 57.2958f,
                missSq >= 0.0f ? std::sqrt(missSq) : -1.0f, m_precision, haveImpact ? 1 : 0);
        }
    }
    Vec3 impact = bapinline::vec3(0.0f, 0.0f, 0.0f);
    if (!m_aim->getImpactPosition(impact, impactTime - bapinline::gameTime()))
        return false;
    const float distanceSq = bapinline::lengthSqr(bapinline::sub(predicted, impact));

    if (!m_waitForClosest)
    {
        const bool hit = distanceSq <= precisionSq;
        if (hit)
            static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
        return hit;
    }
    const float best = m_bestDistanceSq;
    if (best > 0.01f && best >= distanceSq)
    {
        m_bestDistanceSq = distanceSq;   // still closing in
        if (distanceSq <= precisionSq)
            static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
        return false;
    }
    const bool hit = best <= precisionSq;
    if (hit)
        static_cast<BotMain*>(bot)->setHadPrecisionTimeStamp(bapinline::gameTime());
    m_bestDistanceSq = FLT_MAX;
    return hit;
}

// ELF 0x1ECA20
BAPConditionType BAPCConPrecision3d::getConditionType() const
{
    return BAPCTPrecision3d;
}

} // namespace ai
} // namespace hfe
} // namespace dice
