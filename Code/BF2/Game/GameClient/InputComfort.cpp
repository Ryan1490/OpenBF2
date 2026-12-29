// [CHOSEN, not recovered] See InputComfort.h. Client images only; the dedicated server compiles this file empty.

#include "InputComfort.h"
#include "GunTurn.h"
#include "ViewField.h"
#include "../../Menu/OwnSpawnPage.h"

#if !DEDICATED

#include "../../Core/Ids.h"
#include "../../IO/Input/ControlMap.h"
#include "../../IO/Input/ControlMapManager.h"
#include "../../IO/Input/PlayerInput.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/GenericFireArmTemplate.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../IGameLogic.h"
#include "../Objects/Weapons/GenericFireArm.h"
#include "../Objects/Weapons/ZoomComponents/ZoomComp.h"
#include "../Feel/DeathEngine.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {

extern IGameLogic* gameLogic;
namespace io { extern IBase* controlMapManager; }           // Core/Globals.cpp

namespace input_comfort {

namespace {

const int kParachuteSlot = 9;               // ParachuteLauncher of every kit; GameLogic::selectWeapon
const int kPulseGap = 6;                    // ticks. FireButtonState takes two without input to see a new press, and the
                                            // server of a local game may take several ticks of input before it acts on them
const int kGivesUp = 24;                    // ticks, 0.8 seconds
const int kLifts = 45;                      // ticks between two presses that ask for the camera that flies: a server far away has answered by then
const int kPulses = 5;                      // a weapon that will not aim is not asked for ever
const world::TemplateMessage kAims = static_cast<world::TemplateMessage>(7);        // a press, as GenericFireArm::internalHandleMessage has it

struct State
{
    Settings        wanted;
    world::IObject* soldier;                // the local soldier the rest belongs to
    world::IObject* weapon;
    bool            jump, aim, crouch, lie, sprint;     // the keys in the last sampled tick
    bool            crouched, sprinting;    // held by a toggle
    bool            jumpReleased;           // since the soldier began to fall
    int             gap, pulses;
    int             given;                  // ticks with the key held by somebody who lies there; -1: it was down when he fell
    int             lifts;                  // ticks since the dead asked for a camera that flies; -1: he has it
    bool            closer, steps;          // the second magnification of the weapon he aims with, and the key that changes it
    bool            flies;                  // the dead one, with the free camera, and what his hands do, softened
    float           soft[4];
};

State& state()
{
    static State s = { { false, false, false, false, 1.0f, false }, 0, 0, false, false, false, false, false, false, false, false, 0, 0, 0, 0 };
    return s;
}

bool pressed(const io::PlayerInput& input, io::PlayerInputMap key)
{
    return ((input.mappingFlags >> static_cast<unsigned int>(key)) & 1ULL) != 0 && input.inputs[key] > 0.5f;
}

void press(io::PlayerInput& input, io::PlayerInputMap key, bool down)
{
    if (down)
        input.setInputIsMapped(key, true);
    input.inputs[key] = down ? 1.0f : 0.0f;
}

// The key itself. The game hears the one to jump once for each press, however long it is held (c_PIAction ... 10000 in every Controls.con).
bool held(io::PlayerInputMap key)
{
    const io::IControlMapManager* const maps = static_cast<const io::IControlMapManager*>(io::controlMapManager);
    static const char* const kMaps[] = { "InfantryPlayerInputControlMap", "defaultPlayerInputControlMap" };
    for (const char* const name : kMaps)
        if (const io::IControlMap* const map = maps ? maps->getControlMap(name) : 0)
            if (static_cast<const io::ControlMap*>(map)->triggerHeld(key))
                return true;
    return false;
}

void forget(State& s)
{
    s.weapon = 0;
    s.jump = s.aim = s.crouch = s.lie = s.sprint = false;
    s.crouched = s.sprinting = s.jumpReleased = false;
    s.closer = s.steps = false;
    s.gap = s.pulses = 0;
}

world::GenericFireArm* fireArm(world::IObject* object)
{
    return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_GenericFireArmTemplate
         ? static_cast<world::GenericFireArm*>(object) : 0;
}

// The launcher itself answers whether a parachute may open now: fast enough, high enough (SpawnObjectFireComp).
bool parachuteWouldOpen(const world::Soldier* soldier)
{
    const world::GenericFireArm* const launcher = fireArm(soldier->getWeaponFromIndex(kParachuteSlot));
    const world::IObjectTemplate* const chute = launcher ? launcher->getProjectileTemplate() : 0;
    return chute && chute->getClassID() == world::CID_ParachuteTemplate && launcher->isSelectable();
}

// A weapon that magnifies on the aiming key.
bool aimsWhileHeld(const world::IWeaponZoomComp* zoom)
{
    return zoom && zoom->getInput() == io::PIAltFire && zoom->getZoomFactor(1) > 0.0f;
}

void crouch(State& s, const io::PlayerInput& input, bool lie, bool jump)
{
    const bool now = pressed(input, io::PICrouch);
    if (now && !s.crouch)
        s.crouched = s.wanted.crouchToggle && !s.crouched;
    if ((lie && !s.lie) || (jump && !s.jump) || !s.wanted.crouchToggle)
        s.crouched = false;
    s.crouch = now;
}

void sprint(State& s, const io::PlayerInput& input, bool lie)
{
    const bool now = pressed(input, io::PISprint) || pressed(input, io::PIAltSprint);
    if (now && !s.sprint)
        s.sprinting = s.wanted.sprintToggle && !s.sprinting;
    const bool forward = ((input.mappingFlags >> static_cast<unsigned int>(io::PIThrottle)) & 1ULL) != 0
                      && input.inputs[io::PIThrottle] > 0.0f;
    if (!forward || lie || s.crouched || pressed(input, io::PIFire) || pressed(input, io::PIAltFire) || !s.wanted.sprintToggle)
        s.sprinting = false;
    s.sprint = now;
}

// The game changes the aim at each press, on both sides of the network: from his own view to each magnification in turn, and back. Presses are therefore sent
// until the weapon is where the key says, also after a reload or the shot of a rifle with a bolt that took the aim away. A weapon that comes up, is loaded or
// has its bolt worked hears no key at all (GenericFireArm::busy): the wish waits for it. In a game of this computer the weapon is asked itself, so that nothing
// is seen of the magnification that it passes on the way.
void aim(State& s, world::GenericFireArm* weapon, const world::IWeaponZoomComp* zoom, io::PlayerInput& input, bool sampled)
{
    const bool two = zoom->getZoomFactor(2) > 0.0f;
    if (sampled)
    {
        const bool now = pressed(input, io::PIAltFire), steps = pressed(input, io::PISprint) || pressed(input, io::PIAltSprint);
        if (now != s.aim)
            s.pulses = 0;
        s.closer = now && two && (s.closer != (steps && !s.steps));
        s.aim = now;
        s.steps = steps;
    }
    press(input, io::PIAltFire, false);
    if (s.aim && two)
    {
        press(input, io::PISprint, false);
        press(input, io::PIAltSprint, false);
    }
    if (s.gap > 0)
        --s.gap;
    const int wanted = !s.aim ? 0 : s.closer ? 2 : 1;
    if (zoom->getCameraNr() == wanted || weapon->busy(false))
        s.pulses = 0;
    else if (gameLogic && gameLogic->isServer())
        for (int i = 0; i < 3 && zoom->getCameraNr() != wanted; ++i)
            weapon->toggleCamera(kAims);
    else if (s.gap == 0 && s.pulses < kPulses)
    {
        press(input, io::PIAltFire, true);
        s.gap = kPulseGap;
        ++s.pulses;
    }
}

// The game has counted his death when he fell; this ends the wait for a medic (ServerGameLogic::suicide).
void lie(State& s, const io::PlayerInput& input, bool sampled)
{
    if (!sampled)
        return;
    const auto mouse = [&input](io::PlayerInputMap axis) { return ((input.mappingFlags >> static_cast<unsigned int>(axis)) & 1ULL) != 0 ? input.inputs[axis] : 0.0f; };
    feel::deathLooks(mouse(io::PIMouseLookX), mouse(io::PIMouseLookY));     // docs/death-camera.md
    const bool begins = pressed(input, io::PIAction), holds = begins || held(io::PIAction);        // a space that he types elsewhere begins nothing
    s.given = !holds ? 0 : s.given < 0 ? -1 : s.given > 0 || begins ? s.given + 1 : 0;
    if (s.given == kGivesUp && gameLogic)
        gameLogic->suicide();
}

// The camera of the dead follows his body first, and the key to jump makes it fly (FreeCamera::handlePlayerInput, on the server). He has pressed our
// button for that: the key goes down for him until it does. What he presses himself later counts as ever.
void lift(State& s, world::IPlayer& local, io::PlayerInput& input)
{
    const int kFollows = 6;                 // FreeCamera::setViewMode
    const world::ICameraObject* const camera = local.getCamera();
    if (!hud::ownSpawnPage().roams || hud::ownSpawnPage().stays)
        s.lifts = 0;
    else if (s.lifts >= 0 && camera)
    {
        const bool flies = static_cast<int>(camera->getViewMode()) != kFollows;
        if (!flies)
            press(input, io::PIAction, s.lifts % kLifts == 1);
        s.lifts = flies || s.lifts > 6 * kLifts ? -1 : s.lifts + 1;
    }
}

// He is dead and flies about, FreeCamera::handlePlayerInputDefault.
void fly(State& s, io::PlayerInput& input, bool sampled)
{
    if (!s.flies)
        viewfield::begins();
    s.flies = true;
    if (sampled)                            // the wheel, alone or with the button to aim held: docs/controls.md, "The free camera"
    {
        const int notches = (pressed(input, io::PINextItem) ? 1 : 0) - (pressed(input, io::PIPrevItem) ? 1 : 0);
        const bool near = pressed(input, io::PIAltFire);
        if (!near)
            viewfield::roll(notches);
        viewfield::closer(near, notches);
    }
    const viewfield::Flight now = viewfield::flight(viewfield::flown(), pressed(input, io::PISprint), pressed(input, io::PIAltSprint),
                                                    pressed(input, io::PILie) || pressed(input, io::PICrouch));
    input.inputs[io::PIYaw] *= now.part;
    input.inputs[io::PIThrottle] *= now.part;
    if (now.fast)
        press(input, io::PIAltSprint, true);
    const float turns = viewfield::look() * (std::max)(0.15f, viewfield::zoomed());     // the picture runs past as fast, however near it is
    input.inputs[io::PIMouseLookX] *= turns;
    input.inputs[io::PIMouseLookY] *= turns;
    // It sets off and comes to rest within half a second, and turns likewise.
    const io::PlayerInputMap axes[4] = { io::PIYaw, io::PIThrottle, io::PIMouseLookX, io::PIMouseLookY };
    for (int i = 0; i < 4; ++i)
    {
        const bool there = ((input.mappingFlags >> static_cast<unsigned int>(axes[i])) & 1ULL) != 0;
        const float wanted = there ? input.inputs[axes[i]] : 0.0f;
        s.soft[i] = viewfield::glides() ? s.soft[i] + (wanted - s.soft[i]) * (i < 2 ? 0.09f : 0.13f) : wanted;
        if (viewfield::glides() && (there || std::fabs(s.soft[i]) > 0.001f))
        {
            input.setInputIsMapped(axes[i], true);
            input.inputs[axes[i]] = s.soft[i];
        }
    }
}

} // anonymous namespace

const Settings& settings() { return state().wanted; }
void setParachuteOnJump(bool on) { state().wanted.parachuteOnJump = on; }
void setHoldToAim(bool on) { state().wanted.holdToAim = on; }
void setCrouchToggle(bool on) { state().wanted.crouchToggle = on; }
void setSprintToggle(bool on) { state().wanted.sprintToggle = on; }
void setAimSpeed(float factor) { state().wanted.aimSpeed = factor >= 0.1f && factor <= 5.0f ? factor : 1.0f; }
void setWindowsKey(bool on) { state().wanted.windowsKey = on; }

float givesUp() { return (std::max)(0.0f, (std::min)(1.0f, state().given / static_cast<float>(kGivesUp))); }

void apply(world::IPlayer* local, io::PlayerInput& input, bool sampled)
{
    State& s = state();
    gunturn::apply(local, input);           // docs/hud-extended.md, "A key that turns the gun"
    if (local && local->getIsAlive() && local->getIsManDown())
        lie(s, input, sampled);
    else
        s.given = pressed(input, io::PIAction) ? -1 : 0;        // who fell in the middle of a jump has not given up
    world::IObject* const body = local ? local->getDefaultVehicle() : 0;
    const bool onFoot = body && local->getIsAlive() && local->getVehicle() == body && body->getTemplate()
                     && body->getTemplate()->getClassID() == world::CID_SoldierTemplate;
    if (!onFoot || body != s.soldier)
        forget(s);
    s.soldier = onFoot ? body : 0;
    if (local && !local->getIsAlive())
    {
        if (sampled && pressed(input, io::PIFire))
            feel::deathSkips();             // docs/death-camera.md: he does not wait for the end of it
        lift(s, *local, input);
        fly(s, input, sampled);
    }
    else
        s.flies = false;
    if (!onFoot)
        return;
    const world::Soldier* const soldier = static_cast<const world::Soldier*>(body);

    if (sampled)
    {
        const bool lie = pressed(input, io::PILie), jump = pressed(input, io::PIAction);
        crouch(s, input, lie, jump);
        sprint(s, input, lie);
        s.lie = lie;
        s.jump = jump;
    }
    if (s.crouched)
        press(input, io::PICrouch, true);
    if (s.sprinting)
        press(input, io::PISprint, true);

    // The key that began the jump must have come up: a leap from a roof with the key held is not a wish for a parachute.
    if (s.wanted.parachuteOnJump && parachuteWouldOpen(soldier))
    {
        s.jumpReleased = s.jumpReleased || !s.jump;
        if (s.jumpReleased && s.jump)
            press(input, io::PIWeaponSelect9, true);
    }
    else
        s.jumpReleased = false;

    world::IObject* const held = soldier->getActiveWeapon(0);
    if (held != s.weapon)
    {
        s.weapon = held;
        s.pulses = 0;
    }
    world::GenericFireArm* const weapon = fireArm(held);
    const world::IWeaponZoomComp* const zoom = weapon ? weapon->zoomComponent() : 0;
    if (!zoom)
        return;
    if (s.wanted.aimSpeed != 1.0f && zoom->getCameraNr() != 0)
    {
        input.inputs[io::PIMouseLookX] *= s.wanted.aimSpeed;
        input.inputs[io::PIMouseLookY] *= s.wanted.aimSpeed;
    }
    if (s.wanted.holdToAim && aimsWhileHeld(zoom))
        aim(s, weapon, zoom, input, sampled);
}

} // namespace input_comfort
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
