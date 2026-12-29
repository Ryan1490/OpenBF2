// Package C (ai-w1-c-actions): recovered from libaidll.so 1.5.3153 (ia-32); ELF addresses on every body.

// static init: ELF 0x1D4BA0 (__tcf_0 0x1D4C00, _GLOBAL__I 0x1D4C30): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "BAPAMergeSoldierInputs.h"

#include "BAPActionInline.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/SensingAgent.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIPlanInterpreter/MouseControl.h"
#include "../AIUtils/MergeInputArithmetic.h"
#include "../Brain/BrainBody.h"
#include "../Brain/SoldierBrain.h"
#include "../Main/IBotManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../Game/Objects/IObject.h"
#include "../../../../Game/Objects/ObjectLayoutAccess.h"
#include "../../../../Physics/IPhysicsNode.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace ai {

namespace {

// The function-static `lookAheadFrames` of execute (ELF .data 0x4B7EA4).
int lookAheadFrames = 3;

float signedSqrtClamped(float v)
{
    const float sign = v <= 0.0f ? (0.0f <= v ? 0.0f : -1.0f) : 1.0f;
    const float r = std::sqrt(std::fabs(v)) * sign;
    if (r < -1.0f)
        return -1.0f;
    if (1.0f < r)
        return 1.0f;
    return r;
}

} // namespace

// ELF 0x1D3DD0 (C1; C2 0x1D3D40)
BAPAMergeSoldierInputs::BAPAMergeSoldierInputs(int patternId)
{
    m_lastYawError = 0.0f;
    m_lastPitchError = 0.0f;
    m_patternId = patternId;
}

// ELF 0x1D3E70 (D1; D0 0x1D3EB0): base only.
BAPAMergeSoldierInputs::~BAPAMergeSoldierInputs()
{
}

// ELF 0x1D3F00. Turns the sensing agent's move direction (+0x50) into soldier inputs.
// Walking (no sprint input, not swimming): the direction is split onto the soldier's forward and
// right axes (XZ, normalised, turned ahead by the body's yaw rate over lookAheadFrames frames),
// each as a clamped signed square root, scaled by |throttle|; sprint released.
// Sprinting or swimming: the mouse turns the camera to the direction; throttle is pressed while
// the yaw error is small (< 5 deg) or the sprint focus (+0x58 point, or the +0x64 target's
// position) is at least 4 m away (1 m for a human-occupied vehicle within 3 m); sprint is kept
// while the error is below 40 deg and the focus is beyond that distance. A larger error releases
// the throttle input directly. Always ok and done.
bool BAPAMergeSoldierInputs::execute(Bot* bot, bool& ok, bool& done)
{
    io::PlayerInput* input = bot->getInput();
    SensingAgent* sensing = bot->getSensingAgent();
    Vec2 move = sensing->getMoveDirection();
    InformationManager* registry=informationManager; // ELF 001D3F4F precedes the equipment callback.
    Information* self = registry->getInformation(bot->getCurrentEquipment());   // not null-checked
    const Mat4& t = self->getTransformation();
    IPIControlInfo* controlInfo = self->getControlInfo();
    float pitchError = 0.0f;
    float yawError = 0.0f;
    const SoldierPose pose = self->getSoldierPose();
    // [CHOSEN, not recovered] docs/bot-brain.md: an original behaviour that takes him to a vehicle or a target may lead over the edge of a wall.
    if (pose != SPSwimming && brain::controls(static_cast<BotMain*>(bot)) && brain::overTheEdge(bot, move)) {
        input->setInput(io::PISprint, 0.0f);
        move.x = move.y = 0.0f;
    }
    const bool sprint = bapinline::mappedInput(input, io::PISprint) != 0.0f;

    io::PlayerInputMap lastInput;
    float lastValue;
    if (!sprint && pose != SPSwimming) {
        Vec2 forward;
        forward.x = 0.0f;
        forward.y = 0.0f;
        Vec2 right;
        right.x = 0.0f;
        right.y = 0.0f;
        vec3ToVec2XZ(*reinterpret_cast<const Vec3*>(&t.m[8]), forward);
        vec3ToVec2XZ(*reinterpret_cast<const Vec3*>(&t.m[0]), right);
#if DEDICATED && !defined(_MSC_VER)
        merge_input_arithmetic::normalize(forward,false);
        merge_input_arithmetic::normalize(right,true);
#else
        bapinline::normalize(forward);
        bapinline::normalize(right);
#endif
        IAIObject* object = self->getAIObject();
        if (object) {
            world::IPhysicsNode* node = static_cast<world::IPhysicsNode*>(
                world::object_detail::LayoutAccess::physicsNode(object->getObject()));
            if (node) {
#if DEDICATED && !defined(_MSC_VER)
                const float increase=bf2x87::store(bf2x87::wide(bapinline::timeIncrease())); // ELF 001D461C
                const float step=bf2x87::store(bf2x87::wide(static_cast<float>(lookAheadFrames))*bf2x87::wide(increase));
                const bf2x87::Real rate=bf2x87::wide(node->getRotationalSpeed().y)*bf2x87::wide(0.017453292f);
#else
                const float step = static_cast<float>(lookAheadFrames)
                                   * static_cast<float>(bapinline::timeIncrease());
                const float rate = node->getRotationalSpeed().y * 0.017453292f;
#endif
                if (rate != 0.0f) {
                    // A 2D rotation by -angle (rows (c, -s), (s, c)) applied as v' = (c*x + s*y,
                    // -s*x + c*y) to both axes (0x1D48B8..0x1D4AA0).
#if DEDICATED && !defined(_MSC_VER)
                    const float angle=bf2x87::store(rate*bf2x87::wide(step)); // ELF 001D48B8..001D48DE
                    // ELF 001D48ED/001D4901/001D493F/001D4953: construct
                    // both rows with separate calls; FCHS precedes the first sine store.
                    const float c = bf2x87::libCosfStored(angle); // ELF 001D48ED
                    const float negativeSine = bf2x87::store(-bf2x87::libSinf(angle)); // ELF 001D4901
                    const float s = bf2x87::libSinfStored(angle); // ELF 001D493F
                    const float secondCosine = bf2x87::libCosfStored(angle); // ELF 001D4953
#else
                    const float angle = rate * step;
                    const float c =
std::cos
(angle);
                    const float s =
std::sin
(angle);
#endif
#if DEDICATED && !defined(_MSC_VER)
                    merge_input_arithmetic::rotate(forward,c,s,negativeSine,secondCosine);
                    merge_input_arithmetic::rotate(right,c,s,negativeSine,secondCosine);
#else
                    const Vec2 f = forward;
                    forward.x = c * f.x + s * f.y;
                    forward.y = f.x * -s + f.y * c;
                    const Vec2 r = right;
                    right.y = -s * r.x + c * r.y;
                    right.x = s * r.y + c * r.x;
#endif
                }
            }
        }
        const float throttle = bapinline::mappedInput(input, io::PIThrottle);
#if DEDICATED && !defined(_MSC_VER)
        const float f=merge_input_arithmetic::control(forward,move,throttle);
        const float r=merge_input_arithmetic::control(right,move,throttle);
        input->setInput(io::PIThrottle,f);
        input->setInput(io::PIYaw,r);
#else
        const float f = signedSqrtClamped(forward.x * move.x + forward.y * move.y);
        const float r = signedSqrtClamped(right.x * move.x + move.y * right.y);
        input->setInput(io::PIThrottle, f * std::fabs(throttle));
        input->setInput(io::PIYaw, std::fabs(throttle) * r);
#endif
        lastInput = io::PISprint;
        lastValue = 0.0f;
    } else {
        Vec3 dir = bapinline::vec3(0.0f, 0.0f, 0.0f);
        vec2ToVec3XZ(move, dir);
        // [CHOSEN, not recovered] docs/navmesh.md: the engine takes him onto a ladder when he looks up.
        if (bot->getBotNavigation()->takesLadder())
            dir.y = 0.35f;
        else if (sprint && pose != SPSwimming)
            brain::turnsInto(bot, dir);     // [CHOSEN, not recovered] docs/bot-brain.md: not all at once
        const Mat4& camera = *static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
        mouseControlLookAtDirection(bot, dir, camera, pitchError, m_lastPitchError, yawError, m_lastYawError, 0.0f,
                                    controlInfo, input, 0.0f, 0.0f, 0.0f);
        bool humanVehicle = false;
        float focusDistSqr = 0.0f;
        if (sprint) {
            const Vec3 pos = bapinline::vec3(t.m[12], t.m[13], t.m[14]);
            Vec3 focus = bapinline::vec3(0.0f, 0.0f, 0.0f);
            const unsigned int handle = bot->getSensingAgent()->getSprintFocusTarget();
            Information* focusInfo = handle == 0xFFFFFFFFu ? 0 : bapinline::info(handle);
            if (!focusInfo) {
                const Vec3& p = bot->getSensingAgent()->getSprintFocus();
                focus.x = p.x;
                focus.z = p.z;
            } else {
                focus = focusInfo->getPosition();
                humanVehicle = focusInfo->getAIObject() && !IBotManager::instance->getBot(focusInfo->getAIObject())
                               && focusInfo->getUnit() && focusInfo->getUnit()->isOccupied();
            }
#if DEDICATED && !defined(_MSC_VER)
            focusDistSqr=merge_input_arithmetic::focusDistance(pos,focus);
#else
            const float dx = pos.x - focus.x;
            const float dz = pos.z - focus.z;
            focusDistSqr = dx * dx + 0.0f + dz * dz;
#endif
        }
        const bool close = bot->getSensingAgent()->getSprintFocusTarget() != 0xFFFFFFFFu && focusDistSqr < 9.0f
                           && humanVehicle;
        const float limit = close ? 1.0f : 16.0f;
#if DEDICATED && !defined(_MSC_VER)
        if (!(limit>focusDistSqr) || close || !(std::fabs(yawError)>0.08726646f)) {
#else
        if (limit <= focusDistSqr || close || std::fabs(yawError) <= 0.08726646f) {
#endif
            if ((std::fabs(yawError) < 0.6981317f || close) && limit < focusDistSqr) {
                if (sprint)
                    input->setInput(io::PISprint, 1.0f);
                lastInput = io::PIThrottle;
                lastValue = 1.0f;
            } else {
                input->setInput(io::PIThrottle, 1.0f);
                lastInput = io::PISprint;
                lastValue = 0.0f;
            }
        } else {
            if ((input->mappingFlags >> 3) & 1ULL)
                input->inputs[io::PIThrottle] = 0.0f;   // Input::setInput inlined (0x1D4180)
            lastInput = io::PISprint;
            lastValue = 0.0f;
        }
    }
    input->setInput(lastInput, lastValue);
    // [CHOSEN, not recovered] docs/bot-brain.md: while he turns round to run, his feet already go the new way.
    if (sprint && pose != SPSwimming && brain::controls(static_cast<BotMain*>(bot))) {
        Vec2 forward = {t.m[8], t.m[10]}, right = {t.m[0], t.m[2]};
        bapinline::normalize(forward);
        bapinline::normalize(right);
        // Off his way by 22 degrees and more he jogs along it, whatever he faces, until he has come round.
        const float aside = right.x * move.x + right.y * move.y, along = forward.x * move.x + forward.y * move.y;
        const bool turns = std::fabs(std::atan2(aside, along)) >= 0.38f;
        input->setInput(io::PIYaw, turns ? signedSqrtClamped(aside) : 0.0f);
        if (turns) {
            input->setInput(io::PISprint, 0.0f);
            input->setInput(io::PIThrottle, signedSqrtClamped(along));
        }
    }
    m_lastPitchError = pitchError;
    m_lastYawError = yawError;
    ok = true;
    done = true;
    return true;
}

// ELF 0x1D4C50
BAPStatementType BAPAMergeSoldierInputs::getId() const
{
    return BAPSTMergeSoldierInputs;   // 36
}

// ELF 0x1D4B90
bool BAPAMergeSoldierInputs::hasDefault()
{
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
