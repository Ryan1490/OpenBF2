// [TEMP] [CHOSEN, not recovered] Retail fix "A sound that outlives its object keeps no value of that object" (docs/retail-fixes.md).
// The real Sound and SoundTemplate; no device is opened. The memory of the object is made unreadable once the object is gone.
#include "BfSoundEngine.h"
#include "Sample.h"
#include "Sound.h"
#include "../../BF2/Sound/ISoundEvaluator.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (!right)
        std::printf("FAILED: %s\n", what), ++s_failed;
}

// The curve of a template: the value itself.
struct Curve : ISoundEvaluator
{
    virtual float getValue(float value, int) { return value; }
};

// What an object lends to its sound: PlayerControlObject's contact with the ground, RotationalBundle, AirDraftEffectBundle.
struct Owner
{
    float volume, pitch;
};

struct Case
{
    SoundTemplate* t;
    Sound*         sound;
    Owner*         owner;

    explicit Case(int loops)
    {
        static Curve s_curve;
        t = new SoundTemplate;
        t->addRef();
        // The template hands its evaluators out as void*, and Sound takes that for an ISoundEvaluator*.
        void* const curve = static_cast<ISoundEvaluator*>(&s_curve);
        t->m_volumeEvaluator = static_cast<SoundEvaluator*>(curve);
        t->m_pitchEvaluator = static_cast<SoundEvaluator*>(curve);
        sound = new Sound(t);
        owner = new Owner;
        owner->volume = 0.25f;
        owner->pitch = 1.5f;
        sound->setVolumeEvaluator(0, &owner->volume);
        sound->setPitchEvaluator(0, &owner->pitch);
        sound->addRef();
        sound->m_loopOverride = loops;
        sound->addPlaying();                    // a sample of it is heard
        sound->addPlaying();                    // this test
    }
};

} // anonymous namespace

int main()
{
    getSoundEngine();
    {
        Case one(1);                            // heard once: it may go on without its object
        const float volume = one.sound->computeVolume(0.0f, 0), pitch = one.sound->computePitch(0.0f, 0);
        while (one.sound->m_refCount > 0)
            one.sound->release();
        check(one.sound->m_snapshot != 0, "a sound of one round outlives its object");
        check(one.sound->m_volumeParam != &one.owner->volume, "it no longer reads the volume of the object");
        check(one.sound->m_pitchParam != &one.owner->pitch, "it no longer reads the pitch of the object");
        one.owner->volume = 100.0f;             // the memory belongs to somebody else now
        one.owner->pitch = 100.0f;
        delete one.owner;
        check(std::fabs(one.sound->computeVolume(0.0f, 0) - volume) < 1e-6f, "its volume stays what it was");
        check(std::fabs(one.sound->computePitch(0.0f, 0) - pitch) < 1e-6f, "its pitch stays what it was");
    }
    {
        Case one(1);                            // an object that lends nothing
        one.sound->setVolumeEvaluator(0, 0);
        one.sound->setPitchEvaluator(0, 0);
        while (one.sound->m_refCount > 0)
            one.sound->release();
        check(one.sound->m_volumeParam == 0 && one.sound->m_pitchParam == 0, "nothing lent, nothing kept");
    }
    std::printf(s_failed ? "%d FAILED\n" : "sound owner: all checks passed\n", s_failed);
    return s_failed != 0;
}
