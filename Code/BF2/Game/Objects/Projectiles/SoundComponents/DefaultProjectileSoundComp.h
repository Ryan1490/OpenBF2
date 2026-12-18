// Owns the projectile's named Looping sound; absent sound templates leave the component inert.
// Binds the projectile's ISoundNode so the sound engine tracks transform/velocity; component updates are empty.
// [PLATFORM] Use typed base conversion because rebuilt ISoundNode offsets differ. Placement is [INFERRED].

#ifndef GAME_OBJECTS_PROJECTILES_SOUNDCOMPONENTS_DEFAULTPROJECTILESOUNDCOMP_H
#define GAME_OBJECTS_PROJECTILES_SOUNDCOMPONENTS_DEFAULTPROJECTILESOUNDCOMP_H

#include "../GenericProjectile.h"      // IProjectileSoundComp
#include "../../WeaponComp.h"          // ProjectileComp
#if !DEDICATED
#include "../../../../Sound/ISoundEvaluator.h"
#include "../../../../Sound/TimedSound.h"
#endif

namespace dice {
namespace hfe {

class ISound;

namespace world {

class DefaultProjectileSoundCompTemplate;
class SimpleObjectTemplate;

class DefaultProjectileSoundComp : public ProjectileComp, public IProjectileSoundComp
{
public:
    explicit DefaultProjectileSoundComp(
        DefaultProjectileSoundCompTemplate* objectTemplate);
    virtual ~DefaultProjectileSoundComp();

    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getInterfaceID() const;

    virtual bool hasUpdate() const;
    virtual void updateComponent(float seconds, unsigned int flags);
    virtual void activate();

    virtual void initSoundComp(const SimpleObjectTemplate* soundTemplate);
    virtual void reset();

private:
    /* +0x14 */ int m_refCount;
    // The one sound. NullSound.h now owns the complete 30-slot ISound interface, so this stays a
    // typed lifetime/parenting edge in both ports rather than repeating raw vtable offsets here.
    /* +0x18 */ ISound* m_sound;
    /* +0x1C */ DefaultProjectileSoundCompTemplate* m_template;
#if !DEDICATED
    // [CHOSEN, not recovered] docs/retail-fixes.md: Sounds timed on an approach.
    void startLoop();
    TimedSound     m_incoming;
    ScaleEvaluator m_loopGain;          // the template's own envelope, times the fade
    Vec3           m_impact;
    float          m_untilImpact;       // seconds, below zero while unknown
    float          m_untilPrediction;
    Vec3           m_listenerOffset;    // listener minus projectile at the last prediction
    bool           m_offsetKnown;
    bool           m_listenerRides;     // the projectile camera is on
    bool           m_decided;           // Incoming was started
    bool           m_loopStarted;
    bool           m_loopLeaves;
    // What happened to this shell's sounds, one line in SoundTimed.log with BF2_SOUND_LOG=1.
    struct Trace
    {
        float age, closest, startDistance, startWait, heard;
        int   predictions, misses, refused;
        bool  loopHeard;
        // [TEMP] Why a shell inside the radius stays silent: the wait when it first came inside,
        // the flight time then, and the ticks the listener was unknown before the decision.
        bool  inside;
        float insideWait, insideAge;
        int   deaf;
    };
    Trace          m_trace;
    void writeTrace() const;
#endif
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_SOUNDCOMPONENTS_DEFAULTPROJECTILESOUNDCOMP_H
