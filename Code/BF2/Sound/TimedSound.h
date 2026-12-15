// [CHOSEN, not recovered] Sounds timed on an approach (docs/retail-fixes.md): one play of a
// recording whose loudest moment falls on an impact or a pass. The source stands still for the
// engine, because such a recording already holds its Doppler shift.

#ifndef SOUND_TIMEDSOUND_H
#define SOUND_TIMEDSOUND_H

#include "../Core/BuildConfig.h"
#if !DEDICATED

#include "ISoundEvaluator.h"
#include "ISoundNode.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"

namespace dice {
namespace hfe {

class ISound;
namespace world { class IObject; class SimpleObjectTemplate; }

class TimedSound : public ISoundNode
{
public:
    TimedSound();
    ~TimedSound();

    // Plays the template's sound `name` once from `skip` seconds into its file, whatever its loop
    // count says. False when the template has no such sound or the engine does not play it.
    bool start(const world::SimpleObjectTemplate* owner, const char* name, world::IObject* object,
               const Vec3& position, float skip);
    void place(const Vec3& position);
    // Its speed for the Doppler shift; nothing unless set.
    void setVelocity(const Vec3& velocity) { m_velocity = velocity; }
    bool isPlaying() const;
    // Moves its level towards silence, or back; stops it there. False once it is silent.
    bool fade(bool up, float seconds, float dt);
    // Lets go of it: what still sounds plays to its end where it is.
    void letGo();

    virtual const Mat4& getTransform();
    virtual const Math::Vec3* getVelocity();

private:
    TimedSound(const TimedSound&);
    TimedSound& operator=(const TimedSound&);

    ISound*        m_sound;
    ScaleEvaluator m_gain;          // set on the sound by the first fade only: without it the sound
    Mat4           m_transform;     // may outlive its vehicle
    Vec3           m_velocity;
};

// A vehicle that comes close at speed, heard as one recording: ObjectTemplate.flyby.* on an engine.
struct FlybySettings
{
    FlybySettings() : peak(0.0f), radius(150.0f), minSpeed(40.0f), cooldown(8.0f) {}
    float peak;             // seconds into the file of the pass itself; 0 = no flyby
    float radius;           // metres between the listener and the line it flies
    float minSpeed;         // metres per second, relative to the listener
    float cooldown;         // seconds between two passes of one vehicle
};

class VehicleFlyby
{
public:
    VehicleFlyby() : m_wait(0.0f), m_untilPass(0.0f), m_passed(true) {}
    void update(const FlybySettings& settings, const world::SimpleObjectTemplate* owner,
                world::IObject* engine, world::IObject* root, const Vec3& velocity, float dt);

private:
    TimedSound m_sound;
    float      m_wait;
    float      m_untilPass;         // seconds, as announced when the sound started
    bool       m_passed;            // it came, so the sound plays to its end
};

// Seconds and place of the impact of a projectile in free fall, against the terrain, the water,
// buildings and vehicles other than the one that fired it. False when nothing is hit within twenty
// seconds.
bool predictImpact(world::IObject* projectile, world::IObject* launcher, const Vec3& velocity, float gravity,
                   float& seconds, Vec3& where);

// The listener, and how long the engine will delay a sound / a blast at a distance.
bool  listenerPosition(Vec3& position);
const Vec3* listenerVelocity();         // null while unknown
float soundDelay(float distance);
float blastDelay(float distance);

// Adds the named sound to a template when its first setting is given: 3D, one play.
void addTimedSoundTemplate(world::SimpleObjectTemplate* owner, const char* name, float minDistance,
                           float halfVolumeDistance);

} // namespace hfe
} // namespace dice

#endif
#endif // SOUND_TIMEDSOUND_H
