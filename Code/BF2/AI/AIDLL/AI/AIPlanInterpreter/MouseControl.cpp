// MouseControl (attested TU `AI/AIDLL/AI/AIPlanInterpreter/MouseControl.cpp`, FILE symbol and
// static initialiser beside 0x2CCEE0). Recovered from libaidll.so (Linux 1.5.3153, ia-32), read in
// Intel syntax and checked against the Ghidra decompilation. Parameter names are [INFERRED].

// static init: ELF 0x2CDA50 (__tcf_0 0x2CDAB0, _GLOBAL__I 0x2CDAE0): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "MouseControl.h"
#include "../AIUtils/LibraryArgumentArithmetic.h"
#include "../AIUtils/MouseArithmetic.h"

#include <cmath>

#include "../Main/AISettingsInterfaces.h"
#include "../Main/CommonSingletonServer.h"
#include "../AIBot/BotMain.h"
#include "../../../AIInterface/AutoControllerTemplate.h"   // [CHOSEN] AIX autoControllers
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "InfanteryControl.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Vec3.h"
#include "../../../../Math/Mat4.h"
#include "../AIBot/AutoControllerLog.h"   // [CHOSEN] AIX diagnostics (temporary)
#include "../AIKnowledge/IPIArmament.h"     // [CHOSEN] AIX indirect weapons' elevation
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Brain/SoldierBrain.h"   // [CHOSEN, not recovered]

namespace dice {
namespace hfe {
namespace ai {

namespace {

// The image's inline clamp (`fld -1; fucomi; ... fcmov`); NaN gives -1. The image clamps the
// direction cosines twice, which is the same value.
inline float clampUnit(float v)
{
    if (!(-1.0f <= v))
        return -1.0f;
    if (1.0f < v)
        return 1.0f;
    return v;
}

inline float signOf(float v)
{
    if (v <= 0.0f)
        return (v < 0.0f) ? -1.0f : 0.0f;
    return 1.0f;
}

// sign of the target speed: NaN counts as positive here (`fld 1; ... p <= 0`), as in the image
inline float speedSign(float v)
{
    if (v <= 0.0f)
        return (v < 0.0f) ? -1.0f : 0.0f;
    return 1.0f;
}

} // namespace

// ELF 0x2CCEE0. Drives the mouse-look inputs so that the camera `camera` turns towards the unit
// direction `dir`. The pitch and yaw errors (radians, from the camera's up and right rows) are
// returned through pitchError/yawError; the previous frame's errors give the derivative term, and
// the target's own angular speeds (targetYawSpeed, targetPitchSpeed) add a feed-forward term that is
// halved when the target moves the same way as the error. With useAllowedDeviation (never set in
// this build) errors below allowedDeviation give no input. The vertical output is damped by bot
// skill; both are kept above minInput and inside the per-axis limits, which grow with bot skill.
// Soldiers (object flag 0x200000) look at full speed vertically and, while idle without a firing
// target, use a softer horizontal gain (newP) and limit (1.5).
void mouseControlLookAtDirection(Bot* bot, const Vec3& dir, const Mat4& camera, float& pitchError, float lastPitchError,
                                 float& yawError, float lastYawError, float allowedDeviation,
                                 IPIControlInfo* controlInfo, io::PlayerInput* input,
                                 float pitchBias, float targetYawSpeed, float targetPitchSpeed)
{
    // function-local tuning statics (.data, never written in this build)
    static float maxYInputNew = 2.0f;           // ELF 0x4BDD14
    static float tweak = 0.05f;                 // ELF 0x4BDD18
    static float minInput = 0.01f;              // ELF 0x4BDD1C
    static bool useAllowedDeviation = false;    // ELF 0x4CE5E5 (.bss)

    const float x = dir.x;
    const float y = dir.y;
    const float z = dir.z;
#if DEDICATED && !defined(_MSC_VER)
    const float upCos = library_argument_arithmetic::clampedDotArgument(dir, {camera.m[4], camera.m[5], camera.m[6]});
    const float rightCos = library_argument_arithmetic::clampedDotArgument(dir, {camera.m[0], camera.m[1], camera.m[2]});
    const float forwardCos = library_argument_arithmetic::clampedDotArgument(dir, {camera.m[8], camera.m[9], camera.m[10]});
#else
    const float upCos = clampUnit(camera.m[6] * z + camera.m[5] * y + camera.m[4] * x);
    const float rightCos = clampUnit(camera.m[2] * z + camera.m[1] * y + camera.m[0] * x);
    const float forwardCos = clampUnit(z * camera.m[10] + camera.m[8] * x + y * camera.m[9]);
#endif

#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CCFFF..002CD018 / 002CD06E..002CD099: the first angle
    // is negated live; the yaw scratch store does not pop the second angle.
    using namespace bf2x87;
    pitchError = store(-sub(libAcosf(upCos), wide(1.57079637f))); // ELF 002CCFFF
    const Real rightAngle = libAcosf(rightCos); // ELF 002CD06E
    yawError = store(rightAngle);
    if (!(forwardCos >= 0.0f)) // 002CD08B: JB includes unordered.
    {
        if (!(rightCos >= 0.0f)) // 002CD9DA: JB includes unordered.
            yawError = store(sub(wide(4.71238899f), rightAngle));
        else
            yawError = store(-add(rightAngle, wide(1.57079637f)));
    }
    else
        yawError = store(sub(rightAngle, wide(1.57079637f)));
#else
    pitchError = -(
std::acos
(clampUnit(upCos)) - 1.57079637f);
    const float rightAngle =
std::acos
(clampUnit(rightCos));
    yawError = rightAngle;
    if (forwardCos < 0.0f)
    {
        if (rightCos < 0.0f)
            yawError = 4.71238899f - rightAngle;
        else
            yawError = -(rightAngle + 1.57079637f);
    }
    else
    {
        yawError = rightAngle - 1.57079637f;
    }
#endif

    const float proportional = controlInfo->getProportionalConstant();
    float horizontalP = proportional;
    const float derivative = controlInfo->getDerivativeConstant();
    const float angleSpeed = controlInfo->getAngleSpeedConstant();

    float maxY = 4.0f;
    float maxX;
    Information* info = informationManager->getInformation(bot->getCurrentEquipment());
    const float skill = brain::turnSkill(        // [CHOSEN, not recovered] docs/bot-brain.md
        bot, static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getBotSkill());
    if (info == 0 || !info->isOfType(ITSoldier))
    {
        static float maxXInputNew = 1.0f;        // ELF 0x4BDD10
#if DEDICATED && !defined(_MSC_VER)
        maxY = mouse_arithmetic::skillLimit(maxYInputNew, skill);
        maxX = mouse_arithmetic::skillLimit(maxXInputNew, skill);
#else
        maxY = (4.0f - maxYInputNew) * skill + maxYInputNew;
        maxX = (4.0f - maxXInputNew) * skill + maxXInputNew;
#endif
    }
    else if (bot->getFiringTarget() == static_cast<unsigned int>(-1)
             && infantry_detail::inputValue(input, io::PIThrottle) == 0.0f
             && infantry_detail::inputValue(input, io::PISprint) == 0.0f
             && infantry_detail::inputValue(input, io::PIYaw) == 0.0f)
    {
        static float newP = -3.0f;               // ELF 0x4BDD04
        static float maxXInputNew = 1.5f;        // ELF 0x4BDD08
        horizontalP = newP;
        maxX = maxXInputNew;
    }
    else if (infantry_detail::inputValue(input, io::PISprint) != 0.0f)
    {
        maxX = maxY;
    }
    else
    {
        static float maxXInputNew = 1.0f;        // ELF 0x4BDD0C
#if DEDICATED && !defined(_MSC_VER)
        maxX = mouse_arithmetic::skillLimit(maxXInputNew, skill);
#else
        maxX = (4.0f - maxXInputNew) * skill + maxXInputNew;
#endif
    }
    // [CHOSEN, not recovered] AIX build: BF2142's aim (0x100e5820) caps an autoController's input
    // at maxTrackingInput (template +0x24) while it has a target, and scales the horizontal input
    // by scanningInputScale (+0x34) while it has none.
    if (bot->isAutoController() && bot->getAutoControllerTemplate())
    {
        const world::AutoControllerTemplate* const ac = bot->getAutoControllerTemplate();
        // [CHOSEN] AIX: the projectile defence tracks like a target (BotProjectileDefense.cpp).
        if (bot->getFiringTarget() != static_cast<unsigned int>(-1) || bot->isAutoControllerEngagingProjectile())
        {
            maxX = ac->maxTrackingInput;
            maxY = ac->maxTrackingInput;
        }
        else
            maxX *= ac->scanningInputScale;
    }

#if DEDICATED && !defined(_MSC_VER)
    Real vertical = add(mouse_arithmetic::response(pitchError, lastPitchError, proportional,
        derivative, angleSpeed, targetPitchSpeed), mouse_arithmetic::pitchBias(pitchBias, tweak));
    if (useAllowedDeviation && quietGreater(wide(allowedDeviation), bf2x87::abs(wide(pitchError))))
        vertical = wide(0);
    else vertical = mouse_arithmetic::saturate(vertical);
    vertical = mul(mul(vertical, wide(.5f)), sub(wide(1), mul(wide(skill), wide(.5f))));
    const float verticalInput = mouse_arithmetic::bounded(vertical, minInput, maxY);
    input->setInput(controlInfo->getLookVerticalControl(), verticalInput);
    Real horizontal = mouse_arithmetic::response(yawError, lastYawError, horizontalP,
        derivative, angleSpeed, targetYawSpeed);
    if (useAllowedDeviation && quietGreater(wide(allowedDeviation), bf2x87::abs(wide(yawError))))
        horizontal = wide(0);
    else horizontal = mouse_arithmetic::saturate(horizontal);
    const float horizontalInput = mouse_arithmetic::bounded(horizontal, minInput, maxX);
    input->setInput(controlInfo->getLookHorizontalControl(), horizontalInput);
#else
    // vertical
    // [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, aim lead): retail halved the
    // target's angular speed term when the error and the target's motion point the same way, i.e.
    // while the aim trails the target, so a turret kept a steady lag (1.4 to 11 deg measured on
    // the WASP, the UH-60 gunner and the Type 98). The term is halved when the aim is ahead instead.
    float feedForward = angleSpeed * targetPitchSpeed;
    if (signOf(pitchError) != speedSign(targetPitchSpeed))
        feedForward = feedForward * 0.5f;
    float bias = 0.0f;
    if (pitchBias < -0.0001f)
    {
        const float t = pitchBias / -tweak;
        bias = 0.75f;
        if (t < 0.75f)
            bias = t;
    }
    float vertical = proportional * pitchError + (pitchError - lastPitchError) * derivative + feedForward + bias;
    if (!useAllowedDeviation || allowedDeviation <= std::fabs(pitchError))
    {
        if (4.0f < std::fabs(vertical))
            vertical = 4.0f * signOf(vertical);
    }
    else
    {
        vertical = 0.0f;
    }
    // [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, indirect fire gate): the skill
    // damping left artillery 1 to 1.4 deg short in elevation for good (input about 0.02, too small
    // to turn the barrel), and elevation sets an indirect round's range. An indirect weapon is not
    // damped. Nor is an automatic gun: it followed a drone 7 m beside it for twelve seconds, and never fired.
    bool undamped = bot->isAutoController();
    if (!undamped)
    {
        Information* const own = informationManager->getInformation(bot->getCurrentEquipment());
        IPIArmament* const armament = own ? own->getArmament() : 0;
        if (armament && armament->getActiveWeapon() != -1)
        {
            WeaponInfo* const active = WeaponInfoManager::m_instance->getInformation(
                armament->getWeapon(armament->getActiveWeapon()));
            undamped = active && active->getIndirect();
        }
    }
    if (!undamped)
        vertical = vertical * (1.0f - skill * 0.5f) * 0.5f;
    if (std::fabs(vertical) < minInput && vertical != 0.0f)
        vertical = signOf(vertical) * minInput;
    float verticalInput = -maxY;
    if (-maxY <= vertical)
    {
        if (maxY < vertical)
            vertical = maxY;
        verticalInput = vertical;
    }
    // inlined setInput in the image (range diagnostic, then the mapped-bit store)
    input->setInput(controlInfo->getLookVerticalControl(), verticalInput);

    // horizontal
    float yawFeedForward = angleSpeed * targetYawSpeed;   // [CHOSEN] aim lead: see the pitch term
    if (signOf(yawError) != speedSign(targetYawSpeed))
        yawFeedForward = yawFeedForward * 0.5f;
    const float horizontalRaw = horizontalP * yawError + (yawError - lastYawError) * derivative + yawFeedForward;
    float horizontal = 0.0f;
    if (!useAllowedDeviation || allowedDeviation <= std::fabs(yawError))
    {
        horizontal = horizontalRaw;
        if (4.0f < std::fabs(horizontalRaw))
            horizontal = signOf(horizontalRaw) * 4.0f;
    }
    if (std::fabs(horizontal) < minInput && horizontal != 0.0f)
        horizontal = signOf(horizontal) * minInput;
    float horizontalInput = -maxX;
    if (-maxX <= horizontal)
    {
        horizontalInput = horizontal;
        if (maxX < horizontal)
            horizontalInput = maxX;
    }
    input->setInput(controlInfo->getLookHorizontalControl(), horizontalInput);
    if (bot->getFiringTarget() != static_cast<unsigned int>(-1)
        && autoControllerLogDue(0x90000u + bot->getBotId(), bot->isAutoController() ? 0.25 : 2.0))   // [CHOSEN] AIX diagnostics (temporary)
    {
        Information* const own = informationManager->getInformation(bot->getCurrentEquipment());
        autoControllerAiLog("aim %s%s: yaw err %+.2f deg target %+.1f deg/s P %+.3f D %+.3f FF %+.3f%s in %+.3f/%.2f | "
            "pitch err %+.2f deg target %+.1f deg/s FF %+.3f in %+.3f/%.2f | gains P %.1f D %.1f angleSpeed %.2f skill %.2f",
            own && own->getAIObject() ? own->getAIObject()->getName().c_str() : "?", bot->isAutoController() ? " (AC)" : "",
            yawError * 57.29578f, targetYawSpeed * 57.29578f, horizontalP * yawError, (yawError - lastYawError) * derivative,
            yawFeedForward, signOf(yawError) != speedSign(targetYawSpeed) ? " (half)" : "", horizontalInput, maxX,
            pitchError * 57.29578f, targetPitchSpeed * 57.29578f, feedForward, verticalInput, maxY,
            proportional, derivative, angleSpeed, skill);
    }
#endif
}

} // namespace ai
} // namespace hfe
} // namespace dice
