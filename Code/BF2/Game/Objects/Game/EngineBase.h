// Shared engine input, gearing, running-state and sound behavior for Engine and CarEngine.
// [INFERRED] Source placement; neutral field names retain unresolved meanings.

#ifndef GAME_OBJECTS_GAME_ENGINEBASE_H     // [INFERRED] guard style
#define GAME_OBJECTS_GAME_ENGINEBASE_H

#include "RotationalBundle.h"
#include "../../../Core/WeakPtr.h"
#include "../EngineValue.h"
#include "../../../Physics/LiveScalar.h"

namespace dice {
namespace hfe {
class EngineSound;
class ISoundTemplate;
class EngineNetworkable;                    // the wire's typed field reads
namespace world {

class EngineTemplate;

class EngineBase : public RotationalBundle
{
public:
    explicit EngineBase(const EngineTemplate* objectTemplate);
    virtual ~EngineBase();

    virtual void init();
    virtual void disableCachedObject();
    virtual void enableCachedObject();
    virtual void handleFrameUpdate(float dt);
    virtual void handlePlayerInput(IPlayer*, const io::PlayerInput&, float, unsigned int);
    virtual void handleMessage(TemplateMessage, IPlayer*, bool);
    virtual void initNetworkableComp();

    // the six own slots, +0x1A0..+0x1B4
    virtual void  reset();
    // [CHOSEN, not recovered] Dedicated return carriers retain ST0; clients return float.
    virtual bf2x87::EngineValue getGearRatio(int gear) const;
    virtual bf2x87::EngineValue getCurrentTorque() const;
    virtual int   getEngineType();                                          // (non-const, as shipped)
    virtual int   getGearChange() const;                                    // 0
    virtual void  setGearChange(int);                                       // nothing
    // (updatePhysics / getCurrentRatio at +0x1B8 / +0x1BC are engine's own two - CarEngine's table
    // ends at +0x1B4 like this one's.)

    // non-virtual
    void  initSound();
    void  updateEngineSound();
    float getEngineIntensity();
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#2. Read-only, no new virtual slot.
    bool runningForRegeneration() const;
    bool requested() const { return m_engineRunning && !m_wrecked; }   // [CHOSEN, not recovered] #4: by its driver
    const ISoundTemplate* idleClip() const;                            // [CHOSEN, not recovered] #4: null without one
    float mapInputToWantedAngle(float, float, float);
    LiveScalar mapWantedAngleToAngle(float, float, float, float);
    void  accumulate(IPlayer*, Vec3&, float);
    bf2x87::EngineValue getCurrentDifferentialRPM(float relativeX) const;
    static void initSoundTemplates(EngineTemplate* objectTemplate);

    // [CHOSEN, not recovered] Ryan1490/OpenBF2#18. Read only on the simulation thread.
    bool runningForRadar() const { return m_engineRunning && !m_wrecked; }

    // A driven wheel's suspension node reads the gear, the sound input and +0x1DC straight out of
    // its engine every tick (PhysicsSpring::updatePhysics' differential branch) - the same
    // precedent as ResponsePhysics' `friend class PhysicsNode`.
    friend class PhysicsSpring;
    friend class ResponsePhysics;               // addFriction / addFrictionNew: the wheel's drive and
                                                // feedback accumulators (+0x1DC, +0x1E4, +0x1E8, +0x1EC, +0x1F0)
    friend class ::dice::hfe::EngineNetworkable;   // the wire's baseline capture reads the gear /
    // Rotor reads the engine-running state and rotation inputs directly.
    friend class Rotor;
    friend class EffectBundle; // client PE 0x641EB0 / ELF 0x81FB0B0 reads m_engineRunning
#if !DEDICATED
    friend class AirDraftEffectBundle; // BF2.exe 0x64655E reads m_engineRunning directly.
#endif
    friend class ::dice::hfe::EngineSound; // sway reads m_gear directly: ELF +0x1E8 / PE +0x200
    friend class ObjectSpawner;   // the hold arm reads m_input (retail +0x1C4) directly

protected:
    /* 0x1B0 */ const EngineTemplate* m_template;
    /* 0x1B4 */ bool  m_engineRunning;
    /* 0x1B5 */ bool  m_wrecked;
    /* 0x1B8 */ float m_heat;                    // Engine::handleUpdate's 0..1 heat accumulator
    /* 0x1BC */ float m_accumulatedInput;         // accumulate()'s clamped persistent z input
    /* 0x1C0 */ float m_soundRpm;
    /* 0x1C4 */ float m_input;
    /* 0x1C8 */ float m_float1C8;
    /* 0x1CC */ float m_float1CC;
    /* 0x1D0 */ float m_float1D0;
    /* 0x1D4 */ float m_float1D4;
    /* 0x1D8 */ float m_currentAngle;
    /* 0x1DC */ bool  m_byte1DC;
    /* 0x1E0 */ int   m_dword1E0;
    /* 0x1E4 */ float m_soundInput;
    /* 0x1E8 */ int   m_gear;
    /* 0x1EC */ float m_dword1EC;                // a float: the wheels' rpm / drive sum (ResponsePhysics::addFriction[New]) [UNRESOLVED name]
    /* 0x1F0 */ int   m_dword1F0;                // ... and how many wheels summed into it
    /* 0x1F4 */ float m_float1F4;
    /* 0x1F8 */ EngineSound* m_engineSound;
    /* 0x1FC */ IObject* m_lightSource;
    /* 0x200 */ WeakPtr<IObject> m_driveWheel;
    /* 0x204 */ int   m_dword204;
    /* 0x208 */ bool  m_byte208;
    /* 0x20C */ float m_runningTimer;
    float m_powerTime = 0.0f;                 // [CHOSEN, not recovered] #4: seconds since the engine (re)started

public:
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Share of the engine force left by damage and by the
    // rise after a start; 1 without any setting. The rise only counts when the game of the driver knows it too
    // (openbf2_channel::movesAlike). updatePower runs once per simulation step.
    void updatePower(float dt);
    float drivePower() const;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_ENGINEBASE_H
