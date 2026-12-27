// Vehicle engine sound state and pitch/volume updates.


#ifndef SOUND_ENGINESOUND_H     // [INFERRED] guard style
#define SOUND_ENGINESOUND_H

#include "TimedSound.h"
#include "ISoundNode.h"
#include "ISoundEvaluator.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
#include "../Platform/X87Compat.h"
#endif

namespace dice {
namespace hfe {

class ISound;
class ISoundTemplate;
#if !DEDICATED
namespace vehicleaudio { struct DriveState; }
#endif
class EngineSoundTemplate;
namespace world { class EngineTemplate; class EngineBase; class IObject; }

class EngineSound : public ISoundNode
{
public:
#if DEDICATED && !defined(_MSC_VER)
    // [CHOSEN, not recovered] Native carrier for the ELF's live sway return.
    using SwayReturn = bf2x87::Real;
#else
    using SwayReturn = float;
#endif
    EngineSound(const world::EngineTemplate* engineTemplate, world::EngineBase* engine,
                world::IObject* root, const EngineSoundTemplate* soundTemplate,
                const float* rpmSource);
    virtual const Mat4& getTransform();
    virtual const Math::Vec3* getVelocity();
    virtual ~EngineSound();

    void  setIsRunning(bool running, bool forceStop, bool notLocal);
    void  setVelocity(const Vec3& velocity);
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Preserve rolling audio across a stall.
    void syncMotor(bool stalled,bool requested);
    // clip: the starter while it turns, else null. silent: no engine start follows, cut it.
    // placed: the clip has its own distances, else it takes those of the idle sound.
    void syncStarter(ISoundTemplate* clip,bool silent,bool placed=false);
    const ISoundTemplate* idleClip() const;          // null without an idle sound
    void updateTracks(bool enabled);
    bool changeExhaust(bool off) {
        if (m_exhaustOff==off) return false;
        m_exhaustOff=off;
        return true;
    }
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083F1C3D pops the last x87 value before the field stores and return;
    // caller 082A387A consumes no result. The PE return contract is unverified.
    void update(bool engineOn, float input, int material);
#else
    float update(bool engineOn, float input, int material);
#endif
    float updateAudioRpm(bool engineOn, float input, int material);
    SwayReturn updateSwayEffect(bool engineOn);
    void  resetAudioRpm();
#if !DEDICATED
    // [CHOSEN, not recovered] #21. Read after the engine has computed the current sound RPM.
    vehicleaudio::DriveState driveState(int material) const;
#endif
    void  playGearShift();
    static void initTemplates(world::EngineTemplate* engineTemplate);

private:
    /* 0x04 */ const EngineSoundTemplate* m_template;
    /* 0x08 */ ISound*        m_sounds[4];
    /* 0x18 */ const float*   m_rpmSource;
    /* 0x1C */ float          m_rpm;
    /* 0x20 */ float          m_values[4];
    /* 0x30 */ ScaleEvaluator m_evaluators[4];
    /* 0x60 */ Vec3           m_velocity;
    /* 0x6C */ world::EngineBase* m_engine;
    /* 0x70 */ world::IObject* m_root;
    /* 0x74 */ bool           m_newStyleAudio;
    /* 0x78 */ float          m_load;
    /* 0x7C */ int            m_noiseCountdown;  // signed tick countdown; decremented even when stopped
    /* 0x80 */ float          m_noiseRpm;
    /* 0x84 */ float          m_audioRpm;
    /* 0x88 */ float          m_float88;         // [UNRESOLVED] reset to zero, no other use in this TU
    /* 0x8C */ float          m_swayTime;
    /* 0x90 */ int            m_lastGear;
    /* 0x94 */ float          m_audioVelocity;
#if !DEDICATED
public:
    // [CHOSEN, not recovered] docs/retail-fixes.md: Sounds timed on an approach.
    void updateFlyby();

private:
    VehicleFlyby m_flyby;
#endif
    // Private to the engine sound instance, allocated by EngineBase::initSound.
    ISound* m_starter=nullptr;
    bool m_cranking=false;
    int m_trackChannel=-1;
    bool m_motorOff=false,m_exhaustOff=false,m_preserveTrack=false,m_trackControlled=false,m_notLocal=false;
};

} // namespace hfe
} // namespace dice

#endif // SOUND_ENGINESOUND_H
