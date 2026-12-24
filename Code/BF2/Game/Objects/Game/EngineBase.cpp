// Engine input, lifecycle, and sound-template setup.

#include "EngineBase.h"
#include "../GameLogicComp/FunctionalDamage.h" // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
#include "../Fx/EffectBundleTemplate.h"
#include "CarEngine.h"
#include "Engine.h"
#include <typeinfo>
#include "../../../Physics/EngineArithmetic.h"
#include "../GameLogicComp/IArmorGLComp.h"        // isSendingMessage - message 24

#include <cmath>
#include <cstdlib>
#include <string>

#include "../../../Core/Ids.h"
#include "../../../Core/IBase.h"
#include "../../../Game/IGame.h"                             // game (Core/Globals.cpp) - the IGameClient query
#include "../../../Game/IGameClient.h"
#include "../../../Game/Common/OpenBF2Channel.h"            // [CHOSEN, not recovered] movesAlike
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../../Game/Utility/Vars.h"                      // Vars::getFloat("EngineRunningTimer")
#include "../../../Physics/HeightmapCluster.h"               // heightmapCluster->getHeightInWorldCoords
#include "../../../Physics/IPhysicsNode.h"                   // getPositionalSpeed (+0x60)
#include "../../../Physics/PhysicsUtil.h"                    // findDriveWheels / getWheelMaterials
#include "../../../Scene/Object/ObjectUtil.h"                // setNetworkableComp
#include "../../../Sound/EngineSound.h"
#include "../EngineTemplate.h"
#include "../IObjectComponent.h"                             // the wind affector / armor component words
#include "../IWindAffector.h"                                // setIsActive (+0x40)
#include "../ObjectLayoutAccess.h"                          // +0x3C armorComponent, +0x44 physicsNode

namespace dice {
namespace hfe {

extern IGame* game;                                          // ds: Core/Globals.cpp

namespace world {

extern IBase* heightmapCluster;                              // ds:0x8ABAF24 - Core/Globals.cpp

namespace {
    // The TU's static initialiser (0x82A3AC0), in the image's order. (tank-square -> ds:0x8AB0808 and
    // flying_height -> ds:0x8AB0814 belong to other unrecovered engine paths and are not declared.)
    float* const g_oldTurnMod         = hfe::Vars::getFloat("old-turn-mod", 1.5f);       // ds:0x8AB080C
    float* const g_oldTurnLimit       = hfe::Vars::getFloat("old-turn-limit", 1.0f);     // ds:0x8AB0810
    float* const g_engineRunningTimer = hfe::Vars::getFloat("EngineRunningTimer", 5.0f); // ds:0x8AB0818

    // The static gear table flt_8989EA0 - EngineBase::getGearRatio / CarEngine::getGearRatio (the
    // non-car branch) index it 1..5; index 0 is never read (a denormal in the image).
    const float g_gearRatios[6] = { 0.0f, 4.0f, 2.0f, 1.5f, 1.25f, 1.0f };

    inline float readEngineMappedInput(const io::PlayerInput& input, io::PlayerInputMap map)
    {
        const int index = static_cast<int>(map);
        if (index > 63)
            return 0.0f;
        return ((input.mappingFlags >> index) & 1ull) ? input.inputs[index] : 0.0f;
    }

    // Client feedback is reached only through IGameClient. Armor message 24 marks wreckage while the armor is sending its transition.
    inline void windAffectorSetActive(IObjectComponent* windAffector, bool active)
    {
        static_cast<IWindAffector*>(windAffector)->setIsActive(active);
    }
}

// The constructor - 0x82A2A30 (C2) / 0x82A2B30 (C1), 252 B: RotationalBundle(template); the
// template pointer; the own block zeroed except m_gear = 1 and untouched +0x1F4;
// BF2.exe 0x67F270 / dedicated PE 0x629480 likewise skip their +0x20C.
// Then updateFlags(0, 0x800) -
// an engine does NOT tick through the per-tick flag its RotationalBundle ctor may have raised.
EngineBase::EngineBase(const EngineTemplate* objectTemplate)
    : RotationalBundle(objectTemplate)
    , m_template(objectTemplate)                                                     // +0x1B0
{
    m_dword1E0 = 0;                                                                  // +0x1E0
    m_gear = 1;                                                                      // +0x1E8
    m_dword1F0 = 0;                                                                  // +0x1F0
    // [CHOSEN, not recovered] Deterministic storage; the normal lifecycle writes it before ticking:
    // ELF 0x82A2B20 clears 0x800 here; START 0x82A3493 writes -1 and case 24
    // 0x82A361E writes 0.5 before returning to the tick loop. reset 0x82A2EA6 writes -1.
    m_float1F4 = 0.0f;
    m_heat = 0.0f; m_accumulatedInput = 0.0f;
    m_soundRpm = 0.0f; m_input = 0.0f; m_float1C8 = 0.0f; m_float1CC = 0.0f;
    m_float1D0 = 0.0f; m_float1D4 = 0.0f; m_currentAngle = 0.0f;
    m_soundInput = 0.0f;                                                             // +0x1E4
    m_dword1EC = 0.0f;                                                                  // +0x1EC
    m_engineSound = 0;                                                               // +0x1F8
    m_lightSource = 0;                                                               // +0x1FC
    m_dword204 = 0;                                                                  // +0x204
    m_runningTimer = 0.0f;                                                           // +0x20C
    m_engineRunning = false;                                                         // +0x1B4
    m_wrecked = false;                                                               // +0x1B5
    m_byte1DC = false;                                                               // +0x1DC
    m_byte208 = false;                                                               // +0x208
    updateFlags(0u, 0x800u);
}

// / 0x82A2CA0 / 0x82A2D10: the drive-wheel weak pointer's control block released, the
// engine sound deleted (its vslot +0x0C - the deleting destructor), ~RotationalBundle.
EngineBase::~EngineBase()
{
    if (m_engineSound)
        delete m_engineSound;
}

void EngineBase::init()
{
    RotationalBundle::init();
    initSound();
    if (IObject* light = findFirstMatchingChild(this, CID_LightSource))
        m_lightSource = light;                                                       // +0x1FC
    if (m_windAffector)                                                              // +0x70
        windAffectorSetActive(m_windAffector, false);                                // +0x40
    findDriveWheels(&m_driveWheel, 0, this);                                         // +0x200
}

// the sound node is the root object when the template's audio says
// transformationRelativeRoot (+0x671), else this engine; the new EngineSound replaces (deletes)
// any previous one.
void EngineBase::initSound()
{
    IObject* root = m_template->m_engineSound.m_byte01 ? getRootParent(this) : this;
    EngineSound* sound = new EngineSound(m_template, this, root, &m_template->m_engineSound, &m_soundRpm);
    if (sound != m_engineSound)
    {
        if (m_engineSound)
            delete m_engineSound;                                                    // vslot +0x0C
        m_engineSound = sound;
    }
}

// the forwarder EngineTemplate::templateInitialize tail-jumps to.
void EngineBase::initSoundTemplates(EngineTemplate* objectTemplate)
{
    EngineSound::initTemplates(objectTemplate);
}

void EngineBase::initNetworkableComp()
{
    if (m_template && m_template->getNetworkableInfo().compare("") != 0)
        setNetworkableComp(this, CID_EngineNetworkable);                             // 39011
}

// reset - 0x82A2E90, 261 B: the own block back to its ctor values (the light-source pointer too),
// +0x1F4 = -1.0; the sound stopped hard (setIsRunning(false, true, false)) and the sound state
// refreshed; then RotationalBundle's +0x196 flag SET, the 0x800 tick flag cleared, and the wind
// affector deactivated.
void EngineBase::reset()
{
    m_float1F4 = -1.0f;                                                              // +0x1F4
    m_heat = 0.0f; m_accumulatedInput = 0.0f; m_soundRpm = 0.0f; m_float1D4 = 0.0f;
    m_input = 0.0f; m_float1C8 = 0.0f; m_float1CC = 0.0f; m_float1D0 = 0.0f;
    m_gear = 1;
    m_soundInput = 0.0f;
    m_currentAngle = 0.0f;
    m_dword1EC = 0;
    m_dword204 = 0;
    m_dword1E0 = 0;
    m_dword1F0 = 0;
    m_lightSource = 0;
    m_engineRunning = false;
    m_wrecked = false;
    m_byte1DC = false;
    m_byte208 = false;
    m_powerTime = 0.0f;   // [CHOSEN, not recovered] #4: a recycled vehicle starts its engine from cold
    m_engineSound->syncMotor(false,false);
    m_engineSound->changeExhaust(false);
    m_engineSound->setIsRunning(false, true, false);
    updateEngineSound();
    m_rotatesContinuously = true;                                                    // +0x196
    updateFlags(0u, 0x800u);                                                         // vslot +0x60
    if (m_windAffector)
        windAffectorSetActive(m_windAffector, false);                                // +0x40
}

// / 0x82A2E40, 72 B - the object-cache pair.
void EngineBase::disableCachedObject()
{
    RotationalBundle::disableCachedObject();
    reset();                                                                         // vslot +0x1A0
    if (m_wrecked)
        std::abort();
}

void EngineBase::enableCachedObject()
{
    RotationalBundle::enableCachedObject();
    if (m_windAffector)
        windAffectorSetActive(m_windAffector, false);
    findDriveWheels(&m_driveWheel, 0, this);
}

// the running timer counts down; at zero the engine stops (flag 0x2000 cleared,
// +0x1F4 = 0.5).
void EngineBase::handleFrameUpdate(float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A3320..082A3377 tests the live difference before its store.
    using namespace engine_arithmetic;
    if (greater(wide(m_runningTimer),wide(0))) {
        const Real next=sub(wide(m_runningTimer),wide(dt));
        m_runningTimer=store(next);
        if (greaterEqual(wide(0),next)) {
            m_engineRunning=false; m_float1F4=0.5f;
            updateFlags(0u,0x2000u);
        }
    }
#else
    if (m_runningTimer > 0.0f)
    {
        m_runningTimer -= dt;
        if (m_runningTimer <= 0.0f)
        {
            m_engineRunning = false;
            m_float1F4 = 0.5f;
            updateFlags(0u, 0x2000u);
        }
    }
#endif
}

// . Clamp the authored input to [-1, 1], linearly map it from the default angle
// toward maxAngle, then convert degrees to radians. The doubled expression in the retail x87 body
// is algebraically this degrees-to-radians form.
float EngineBase::mapInputToWantedAngle(float input, float maxAngle, float defaultAngle)
{
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::store(engine_arithmetic::wantedAngle(input,maxAngle,defaultAngle));
#else
    if (input < -1.0f)
        input = -1.0f;
    else if (input > 1.0f)
        input = 1.0f;
    return (defaultAngle + input * (maxAngle - defaultAngle)) * 0.01745329251994329577f;
#endif
}

// . Approach the wanted angle by at most speed degrees per second this tick.
LiveScalar EngineBase::mapWantedAngleToAngle(float wantedAngle, float dt, float angle, float speed)
{
#if DEDICATED && !defined(_MSC_VER)
    return engine_arithmetic::approachAngle(wantedAngle,dt,angle,speed);
#else
    const float step = 0.01745329251994329577f * speed * dt;
    if (angle <= wantedAngle)
    {
        const float advanced = angle + step;
        return wantedAngle > advanced ? advanced : wantedAngle;
    }

    const float advanced = angle - step;
    return wantedAngle <= advanced ? advanced : wantedAngle;
#endif
}

// . The player argument is unused in retail. Accumulation applies only to z and
// persists the clamped result at +0x1BC; the function-local scale is the image's 2.5f constant.
void EngineBase::accumulate(IPlayer*, Vec3& input, float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A3030..082A3083 compares the live sum after its scratch FST.
    using namespace engine_arithmetic;
    input.z=store(accumulatedInput(m_accumulatedInput,input.z,dt));
    m_accumulatedInput=input.z;
#else
    static const float scale = 2.5f;
    m_accumulatedInput += input.z * scale * dt;
    if (m_accumulatedInput < -1.0f)
        input.z = -1.0f;
    else if (m_accumulatedInput > 1.0f)
        input.z = 1.0f;
    else
        input.z = m_accumulatedInput;
    m_accumulatedInput = input.z;
#endif
}

// . This differs intentionally from RotationalBundle::handlePlayerInput: engines
// do not claim/wipe the caller's input and do not run the regulator. They map their three authored
// axes, optionally replace yaw with remoteEngineInput, optionally accumulate z, then enforce the
// canReverse gate against the template acceleration signs. The flags argument is unused.
void EngineBase::handlePlayerInput(IPlayer* player, const io::PlayerInput& input,
                                   float dt, unsigned int)
{
    if (m_engineRunning == true && !m_wrecked)
    {
        m_rotationInput.x = readEngineMappedInput(input, m_template->getInputToYaw());
        m_rotationInput.y = readEngineMappedInput(input, m_template->getInputToPitch());
        m_rotationInput.z = readEngineMappedInput(input, m_template->getInputToRoll());

        if (m_template->m_remoteEngineInput != io::PINone)
            m_rotationInput.x = readEngineMappedInput(input, m_template->m_remoteEngineInput);

        if (m_template->getAccumulate() != 0.0f)
            accumulate(player, m_rotationInput, dt);
    }
    else
    {
        m_rotationInput.x = 0.0f;
        m_rotationInput.y = 0.0f;
        m_rotationInput.z = 0.0f;
    }

    if (!m_template->m_canReverse)
    {
        float* const mapped = &m_rotationInput.x;
        const float* const acceleration = &m_template->m_acceleration.x;
        for (int axis = 0; axis < 3; ++axis)
        {
#if DEDICATED && !defined(_MSC_VER)
            // ELF 082A30EA..082A30F9 tests an unspilled product.
            if (bf2x87::quietGreater(bf2x87::wide(0),bf2x87::mul(
                    bf2x87::wide(acceleration[axis]),bf2x87::wide(mapped[axis]))))
#else
            if (acceleration[axis] * mapped[axis] < 0.0f)
#endif
                mapped[axis] = 0.0f;
        }
    }
}

// Forwards the message to RotationalBundle, then updates engine running, wind and wreckage state.
// Relevant lifecycle and entry/exit messages also update sound; destroyed engines force sound to stop.
void EngineBase::handleMessage(TemplateMessage message, IPlayer* player, bool flag)
{
    RotationalBundle::handleMessage(message, player, flag);
    const int m = static_cast<int>(message);
    const int engineType = m_template->getEngineType();                              // vslot +0x144
    bool windOff = false;
    switch (m)
    {
    case 0:
        if (!(engineType & 0x10)) break;
        /* fall through: START */
    case 4:
        if (!m_wrecked)
        {
            m_engineRunning = true;
            m_float1F4 = -1.0f;
            updateFlags(0x800u, 0u);
            if (m_windAffector)
                windAffectorSetActive(m_windAffector, true);
            m_runningTimer = 0.0f;
            updateFlags(0u, 0x2000u);
        }
        break;
    case 1:
        if (!(engineType & 0x10)) break;
        m_engineRunning = false;                                                     // stop
        m_float1F4 = 0.5f;
        windOff = true;
        break;
    case 5:
        if (!(engineType & 0x21))
        {
            m_engineRunning = false;                                                 // stop
            m_float1F4 = 0.5f;
        }
        else
        {
            const Vec3& pos = getAbsolutePosition();                                 // vslot +0x6C
            static_cast<IHeightmapCluster*>(heightmapCluster)->getHeightInWorldCoords(pos.x, pos.z);   // +0x6C result dropped
            Vec3 normal; normal.x = normal.y = normal.z = 0.0f;
            // It overwrites `normal`
            // whichever way it answers; nothing here reads the vector back.
            if (!isObjectCloseToGround(getRootParent(this), normal, 0.0f))
            {
                m_engineRunning = true;
                if (engineType == 33)
                {
                    m_runningTimer = *g_engineRunningTimer;
                    updateFlags(0x2000u, 0u);
                }
            }
            else
            {
                m_engineRunning = false;
                m_float1F4 = 0.5f;
            }
        }
        windOff = true;
        break;
    case 24:
    {
        m_engineRunning = false;
        m_float1F4 = 0.5f;
        IObjectComponent* armor = 0;
        for (IObject* walk = this; walk; walk = walk->getParent())
        {
            armor = object_detail::LayoutAccess::armorComponent(walk);               // +0x3C
            if (armor)
                break;
        }
        if (armor && static_cast<IArmorGLComp*>(armor)->isSendingMessage())          // +0x50 slot 20
            m_wrecked = true;
        windOff = true;
        break;
    }
    default:
        break;
    }
    if (windOff && m_windAffector)
        windAffectorSetActive(m_windAffector, false);
    if (m == 0 || m == 4 || m == 1 || m == 5 || m == 24)
    {
        IGameClient* client = game
            ? static_cast<IGameClient*>(game->queryInterface(IID_IGameClient)) : 0;
        const bool notLocal = !client || client->getIsReady();
        const bool force = m_template->m_constantRpm != 0 || m == 24;                // template +0x5C8
        const auto fd=functional::feedback(this);
        if (fd.sound && fd.stalled) m_engineSound->syncMotor(true,false);
        m_engineSound->setIsRunning(m_engineRunning, force, notLocal);
        if (!requested()) m_engineSound->syncStarter(nullptr,true);
    }
}

// [CHOSEN, not recovered] #4.
const ISoundTemplate* EngineBase::idleClip() const { return m_engineSound?m_engineSound->idleClip():nullptr; }

// [CHOSEN, not recovered] #4.
void EngineBase::updatePower(float dt)
{
    const float before = m_powerTime;
    if (!m_engineRunning || functional::feedback(this).stalled)
        m_powerTime = 0.0f;
    else if (m_powerTime < 1000.0f)
        m_powerTime += dt;
    const float full = m_template->m_powerDelay + m_template->m_powerRampUp;
    if (full > 0.0f && (before > 0.0f) != (m_powerTime > 0.0f))
        functional::logFor(this, m_powerTime > 0.0f ? "engine started, power rises" : "engine stopped, no power");
    else if (before < full && m_powerTime >= full)
        functional::logFor(this, "engine at full power");
}

float EngineBase::drivePower() const
{
    const float left = functional::drive(const_cast<EngineBase*>(this));
    if (m_template->m_powerDelay <= 0.0f && m_template->m_powerRampUp <= 0.0f)
        return left;
    IPlayerControlObject* seat = 0;
    for (IObject* node = const_cast<EngineBase*>(this); node && !seat; node = node->getParent())
        seat = static_cast<IPlayerControlObject*>(node->queryInterface(IID_IPlayerControlObject));
    if (!openbf2_channel::movesAlike(seat ? seat->getOccupingPlayer() : 0))
        return left;
    return left * functional::rampUp(m_powerTime, m_template->m_powerDelay, m_template->m_powerRampUp);
}

// [CHOSEN, not recovered] #4. The running request survives a functional outage.
bool EngineBase::runningForRegeneration() const
{
    return m_engineRunning && !functional::feedback(const_cast<EngineBase*>(this)).stalled;
}

// updateEngineSound - 0x82A37B0, 284 B: the sound's velocity from the root's physics node; the
// sound rpm from the angle (bit 0x20 engines: 2 x angle clamped to [-0.5, 0.5], + 0.5) or the input
// (clamped [-1, 1]); with the engine running the EngineSound updates (input z != 0, the sound
// input, the drive wheel's material) and the rotational sound gets the rpm, else 0.
void EngineBase::updateEngineSound()
{
    IObject* root = getRootParent(this);
    if (IPhysicsNode* node = static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(root)))   // +0x44
        m_engineSound->setVelocity(node->getPositionalSpeed());                      // +0x60
    float rpm;
    if (m_template->getEngineType() & 0x20)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 082A37FD..082A382C keeps double-angle and clamped offset live.
        using namespace engine_arithmetic;
        Real a=add(wide(m_currentAngle),wide(m_currentAngle));
        if (less(a,wide(-0.5f))) a=wide(-0.5f);
        else if (greater(a,wide(0.5f))) a=wide(0.5f);
        rpm=store(add(a,wide(0.5f)));
#else
        float a = m_currentAngle + m_currentAngle;
        if (a < -0.5f) a = -0.5f; else if (a > 0.5f) a = 0.5f;
        rpm = a + 0.5f;
#endif
    }
    else
    {
        rpm = m_input;
        if (rpm < -1.0f) rpm = -1.0f; else if (rpm > 1.0f) rpm = 1.0f;
    }
    const auto fd=functional::feedback(this);
    const bool stalled=fd.sound && fd.stalled;
    m_engineSound->syncMotor(stalled,m_engineRunning && !m_wrecked);
    m_engineSound->syncStarter(stalled && requested()?static_cast<ISoundTemplate*>(fd.starter):nullptr,
        stalled || !requested(),fd.placed);
    if (m_engineSound->changeExhaust(fd.effects && fd.stalled) && m_engineRunning && !m_wrecked) {
        // Only engine start/stop bundles. Never broadcast to gameplay or damage children.
        for (IObject* child=getChild();child;) {
            IObject* next=child->getSibling();
            if (child->getTemplate()->getClassID()==CID_EffectBundleTemplate) {
                const auto* t=static_cast<const EffectBundleTemplate*>(child->getTemplate());
                if ((t->m_field330&32) && (t->m_field334&64))
                    child->handleMessage(static_cast<TemplateMessage>(fd.stalled?5:4),nullptr,false);
            }
            child=next;
        }
    }
    m_soundRpm = fd.sound ? rpm*fd.power : rpm;
#if !DEDICATED
    if (m_engineRunning && m_template->m_engineSound.flyby.peak > 0.0f)              // [CHOSEN, not recovered]
        m_engineSound->updateFlyby();
#endif
    float rotational = 0.0f;
    if (m_engineRunning && !stalled)
    {
        const int material = getWheelMaterials(m_driveWheel, 0);
        m_engineSound->update(m_rotationInput.z != 0.0f, fd.sound?m_soundInput*fd.power:m_soundInput, material);           // +0x160 +0x1E4
        rotational = m_soundRpm;
    }
    m_engineSound->updateTracks(fd.sound && !m_wrecked);
    RotationalBundle::updateRotationalSound(false, rotational);
}

// |angle / maxAngleOfAttack(rad)| for bit-0x20 engines, |input| otherwise,
// clamped to [-1, 1] before the abs.
float EngineBase::getEngineIntensity()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A3720..082A37A8: quotient stays live until the absolute-value store.
    using namespace engine_arithmetic;
    const int type=m_template->getEngineType();
    Real value;
    if (type&0x20) {
        const float angle=m_currentAngle;
        value=div(wide(angle),mul(wide(m_template->getMaxAngleOfAttack()),wide(0.017453292f)));
    } else value=wide(m_input);
    if (less(value,wide(-1))) value=wide(-1);
    else if (greater(value,wide(1))) value=wide(1);
    return std::fabs(store(value));
#else
    float v;
    if (m_template->getEngineType() & 0x20)
        v = m_currentAngle / (m_template->getMaxAngleOfAttack() * 0.017453292f);     // vslot +0x154
    else
        v = m_input;
    if (v < -1.0f) v = -1.0f; else if (v > 1.0f) v = 1.0f;
    return std::fabs(v);
#endif
}

// Returns side-dependent differential RPM, fading steering effect with vehicle speed.
// Engines without differential support and wheels exactly on the center line return unmodified input.
bf2x87::EngineValue EngineBase::getCurrentDifferentialRPM(float relativeX) const
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A3940..082A3ABD: input snapshots, live norm/fade, stored turn modifier.
    using namespace engine_arithmetic;
    const float input=m_input;
    float turn=*g_oldTurnMod;
    const auto* node=static_cast<const IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(getRootParent(this)));
    if (node) {
        const Vec3& v=node->getPositionalSpeed();
        const Real length=add(add(mul(wide(v.x),wide(v.x)),mul(wide(v.y),wide(v.y))),mul(wide(v.z),wide(v.z)));
        Real root=bf2x87::squareRoot(length);
        if (isNaN(root)) root=wide(sqrtf(store(length)));
        Real fade=sub(wide(1),div(root,wide(20)));
        if (less(fade,wide(0))) fade=wide(0);
        else if (greater(fade,wide(1))) fade=wide(1);
        turn=store(mul(fade,wide(turn)));
    }
    if (!(m_template->getEngineType()&4)) return wide(input);
    const Real x=wide(relativeX);
    if (!less(x,wide(0)) && !greater(x,wide(0))) return wide(input);
    const Real steering=mul(wide(turn),wide(m_float1D4));
    const Real rpm=mul(less(x,wide(0)) ? add(steering,wide(1)) : sub(wide(1),steering),wide(m_input));
    const Real limit=wide(*g_oldTurnLimit);
    const Real low=greater(-limit,rpm) ? -limit : rpm;
    return greater(low,limit) ? limit : low;
#else
    using namespace bf2x87;
    static const float c1 = 1.0f;                             // getCurrentDifferentialRPM(float)const::c1
    static const float c2_maxSpeed = 20.0f;                   // ...::c2_maxSpeed

    float turn = *g_oldTurnMod;                                                      // ds:0x8AB080C

    const IPhysicsNode* node = static_cast<const IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(getRootParent(this)));              // root +0x44
    if (node)
    {
        const Vec3& v = node->getPositionalSpeed();                                  // +0x60
        Real fade = sub(c1, bf2x87::div(squareRoot(add(add(mul(v.x, v.x), mul(v.y, v.y)),
                                                       mul(v.z, v.z))), c2_maxSpeed));
#if !DEDICATED || defined(_WIN32)
        // BF2.exe 67F134 / dedicated PE 629344 -> 402500: float clamp argument.
        fade = wide(store(fade));
        if (fade >= wide(1.0f)) fade = 1.0f;
        if (!(fade >= wide(0.0f))) fade = 0.0f;
#else
        // ELF 82A3994..82A39CF retains fade through the turn-modifier multiply.
        if (fade < wide(0.0f)) fade = 0.0f;
        else if (fade > wide(1.0f)) fade = 1.0f;
#endif
        turn = store(mul(fade, turn));
    }

    if (!(m_template->getEngineType() & 4))                                          // vslot +0x144
        return m_input;                                                              // +0x1C4

    Real rpm;
    if (relativeX > 0.0f)
    {
        rpm = mul(sub(1.0f, mul(turn, m_float1D4)), m_input);
    }
    else if (relativeX < 0.0f)
    {
        rpm = mul(add(mul(turn, m_float1D4), 1.0f), m_input);
    }
    else return wide(m_input); // zero or unordered: BF2.exe 67F1C2 / PE 6293D2 / ELF 82A3A57
    if (rpm < -wide(*g_oldTurnLimit)) rpm = -wide(*g_oldTurnLimit);
    if (rpm > wide(*g_oldTurnLimit)) return wide(*g_oldTurnLimit);
    // BF2.exe 67F20C / dedicated PE 62941C / ELF 82A3A45 return ST0 without narrowing.
    return rpm;
#endif
}


// The small slots.
bf2x87::EngineValue EngineBase::getCurrentTorque() const { return bf2x87::wide(m_template->m_torque); }
int   EngineBase::getEngineType()              { return m_template->getEngineType(); }       // vslot +0x144
bf2x87::EngineValue EngineBase::getGearRatio(int gear) const
{
    int i = 1;
    if (gear > 0)
        i = gear >= 6 ? 5 : gear;
    return g_gearRatios[i];
}
int   EngineBase::getGearChange() const        { return 0; }
void  EngineBase::setGearChange(int)           {}

} // namespace world
} // namespace hfe
} // namespace dice
