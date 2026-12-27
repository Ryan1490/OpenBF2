// Engine RPM, load, and sway sound updates.

#include "EngineSound.h"
#include "../Game/Objects/GameLogicComp/FunctionalDamage.h" // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
#if !DEDICATED
#include "VehicleAudioState.h"
#include "../Physics/IPhysicsNode.h"
#endif
#include "EngineSwayArithmetic.h"
#include "SoundTickArithmetic.h"
#include "../Platform/X87Compat.h"

#include <cmath>
#include <string>

#include "BfSound.h"                                     // [CHOSEN, not recovered] #4: g_bfSound
#include "NullSound.h"                                   // ISound / ISoundTemplate
#include "SoundObjectTemplate.h"                         // initTemplates' addSoundTemplate product
#include "../Game/Objects/EngineTemplate.h"              // createSoundFromTemplate, +0x670 sound template
#include "../Game/Objects/IObject.h"                     // getAbsoluteTransformation
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Game/Objects/Game/EngineBase.h"             // the engine is the sounds' owner object
#include "../Game/Utility/Vars.h"
#include "../Core/Random.h"
#include "../Core/System.h"
#include "../Math/Math.h"

namespace dice {
namespace hfe {

namespace {
    // `anonymous namespace'::g_zero - what a null rpm source pointer maps to.
    const float g_zero = 0.0f;
    // Retain live Vars handles; rpm-k is registered even though this file does not read it.
    float* const g_engineSoundSmoothTime = Vars::getFloat("engine-sound-smooth-time", 0.1f);
    float* const g_rpmWheel = Vars::getFloat("rpm-wheel", 0.06f);
    float* const g_rpmK = Vars::getFloat("rpm-k", 10.0f);
}


// Requires m_sound before querying its template; see the interface contract.

float ScaleEvaluator::getValue(float value, int sample)
{
    ISoundTemplate* t = m_sound->getTemplate();                                       // +0x70 (before the test - as read)
    ISoundEvaluator* evaluator = static_cast<ISoundEvaluator*>(t->getVolumeEvaluator());   // +0x30
    if (m_sound && evaluator)
        return evaluator->getValue(value, sample) * m_scale;
    return m_scale;
}


// Creates the engine sounds, binds their volume/pitch evaluators, and parents them to this node.

EngineSound::EngineSound(const world::EngineTemplate* engineTemplate, world::EngineBase* engine,
                         world::IObject* root, const EngineSoundTemplate* soundTemplate,
                         const float* rpmSource)
    : m_template(soundTemplate)
{
    m_velocity.x = m_velocity.y = m_velocity.z = 0.0f;                                // +0x60
    m_engine = engine;                                                                // +0x6C
    m_root = root;                                                                    // +0x70
    m_load = 0.0f;                                                                    // +0x78
    resetAudioRpm();
    const float* source = rpmSource ? rpmSource : &g_zero;
    m_velocity.x = m_velocity.y = m_velocity.z = 0.0f;                                // (again, as read)
    m_rpmSource = source;                                                             // +0x18
    m_values[1] = m_values[2] = m_values[0] = 0.0f;                                   // +0x24/+0x28/+0x20
    m_values[3] = 0.0f;                                                               // [CHOSEN] - the ELF leaves +0x2C uninitialised
    m_rpm = *source;                                                                  // +0x1C
    m_newStyleAudio = engineTemplate->m_engineSound.m_byte00;                         // +0x74 <- template +0x670
    m_sounds[0] = static_cast<ISound*>(engineTemplate->createSoundFromTemplate(std::string("Idle"), engine));
    m_sounds[1] = static_cast<ISound*>(engineTemplate->createSoundFromTemplate(std::string("Rpm1"), engine));
    m_sounds[2] = static_cast<ISound*>(engineTemplate->createSoundFromTemplate(std::string("Rpm2"), engine));
    m_sounds[3] = static_cast<ISound*>(engineTemplate->createSoundFromTemplate(std::string("Load"), engine));
    // Tank mods use either RPM slot for tracks. Inspect the clip once, never per frame.
    if (engineTemplate->getEngineType()==6) {
        for (int i=1;i<=2;++i) {
            if (!m_sounds[i]) continue;
            const char* file=m_sounds[i]->getTemplate()->getFilename();
            if (!file) continue;
            std::string name(file);
            for (char& c:name) if (c>='A' && c<='Z') c=static_cast<char>(c+'a'-'A');
            const auto leaf=name.find_last_of("/\\");
            if (name.find("track",leaf==std::string::npos?0:leaf+1)!=std::string::npos) {
                m_trackChannel=i;
                break;
            }
        }
    }
    if (m_sounds[1])
        m_sounds[1]->getTemplate()->setStopType(0);                                   // +0x70 +0x70
    if (m_sounds[2])
        m_sounds[2]->getTemplate()->setStopType(0);
    for (int i = 0; i <= 3; ++i)
    {
        if (!m_sounds[i])
            continue;
        if (i != 3)
        {
            m_evaluators[i].m_sound = m_sounds[i];
            m_evaluators[i].m_scale = 1.0f;
            m_sounds[i]->setVolumeEvaluator(&m_evaluators[i], &m_values[i]);          // +0x44
            m_sounds[i]->setPitchEvaluator(0, &m_values[i]);                          // +0x4C
        }
        m_sounds[i]->setParent(this);                                                 // +0x3C
    }
}

// release the four sounds.
EngineSound::~EngineSound()
{
    for (int i = 0; i <= 3; ++i)
        if (m_sounds[i])
            m_sounds[i]->release();                                                   // +0x04
    if (m_starter) m_starter->release();
}

const Mat4& EngineSound::getTransform()          { return m_root->getAbsoluteTransformation(); }   // IObject +0x84
const Math::Vec3* EngineSound::getVelocity()     { return &m_velocity; }

// +0x78..+0x94 zeroed.
void EngineSound::resetAudioRpm()
{
    m_load = 0.0f;
    m_audioRpm = 0.0f;
    m_noiseCountdown = 0;
    m_noiseRpm = 0.0f;
    m_float88 = 0.0f;
    m_swayTime = 0.0f;
    m_lastGear = 0;
    m_audioVelocity = 0.0f;
}


// Starts the idle/RPM sounds when stopped, or stops active sounds using forceStop when requested.
// Starting resets audio RPM and listener velocity; notLocal controls the idle sound's locality flag.

// BF2.exe 0x007E23C0; bf2_w32ded.exe 0x00703C00.
void EngineSound::setIsRunning(bool running, bool forceStop, bool notLocal)
{
    static const float zero = 0.0f;                                                   // setIsRunning(bool,bool,bool)::zero
    m_notLocal=notLocal;
    if (running)
    {
        if (m_motorOff) return;
        if (!((m_preserveTrack || m_trackControlled) && m_trackChannel==1) && m_sounds[1] && m_sounds[1]->isPlaying())                                  // +0x38
            return;
        if (!((m_preserveTrack || m_trackControlled) && m_trackChannel==2) && m_sounds[2] && m_sounds[2]->isPlaying())
            return;
        if (m_sounds[0] && m_sounds[0]->isPlaying())
            m_sounds[0]->forceStop();                                                 // +0x34
        resetAudioRpm();
        if (m_sounds[0])
        {
            const unsigned int flags = m_sounds[0]->getSoundFlags();                  // +0x0C
            m_sounds[0]->setSoundFlags(notLocal ? (flags & ~0x200u) : (flags | 0x200u));   // +0x08
            m_sounds[0]->setVolumeEvaluator(&m_evaluators[0], &m_values[0]);          // +0x44
            m_sounds[0]->setPitchEvaluator(0, &m_values[0]);                          // +0x4C
        }
        for (int i = 0; i <= 3; ++i)
        {
            if (m_trackControlled && i==m_trackChannel) continue;
            if (m_preserveTrack && i==m_trackChannel) continue;
            if (!m_preserveTrack && !m_trackControlled) m_velocity.x = m_velocity.y = m_velocity.z = 0.0f;
            if (m_sounds[i])
                m_sounds[i]->play();                                                  // +0x10
        }
    }
    else
    {
        if (m_sounds[0])
        {
            m_sounds[0]->setVolumeEvaluator(&m_evaluators[0], &zero);
            m_sounds[0]->setPitchEvaluator(0, &zero);
        }
        for (int i = 0; i <= 3; ++i)
        {
            if (m_preserveTrack && i==m_trackChannel) continue;
            if (m_sounds[i] && m_sounds[i]->isPlaying())
            {
                if (forceStop) m_sounds[i]->forceStop();                              // +0x34
                else           m_sounds[i]->stop();                                   // +0x30
            }
        }
    }
}

// [CHOSEN, not recovered] #4. Stop/start once per transition. The driver's
// engine request is retained separately, so a vacant tank never restarts itself.
// A failure plays the same stop sequence as a driver leaving; only destruction cuts (message 24).
void EngineSound::syncMotor(bool stalled,bool requested)
{
    if (m_motorOff==stalled) return;
    m_motorOff=stalled;
    m_preserveTrack=true;
    if (stalled) setIsRunning(false,false,m_notLocal);
    else if (requested) {
        // A stop still ringing would make the start below return at once.
        setIsRunning(false,true,m_notLocal);
        setIsRunning(true,true,m_notLocal);
    }
    m_preserveTrack=false;
}

// [CHOSEN, not recovered] #4.
const ISoundTemplate* EngineSound::idleClip() const { return m_sounds[0]?m_sounds[0]->getTemplate():nullptr; }

// [CHOSEN, not recovered] #4. The starter of an engine being restarted: a clip of the mod, 3D, placed and
// carried like this engine's idle sound, so everybody around hears it. A successful start leaves it ring
// out over the first moments of the idle clip, which holds the engine's own start.
void EngineSound::syncStarter(ISoundTemplate* clip,bool silent,bool placed)
{
#if !DEDICATED
    const bool begins=clip && !m_cranking;
    m_cranking=clip!=nullptr;
    // A looping starter has no end of its own.
    if (!clip && m_starter && m_starter->isPlaying() && (silent || !m_starter->getTemplate()->getLoopCount())) m_starter->forceStop();
    if (!begins || !m_sounds[0] || !g_bfSound) return;
    if (m_starter && m_starter->getTemplate()!=clip) {
        m_starter->forceStop();
        m_starter->release();
        m_starter=nullptr;
    }
    if (!m_starter) {
        const ISoundTemplate* const idle=m_sounds[0]->getTemplate();
        clip->setPosition(idle->getPosition());
        if (!placed) {
            clip->setMinDistance(idle->getMinDistance());
            clip->setHalfVolumeDistance(idle->getHalfVolumeDistance());
        }
        clip->setReverbLevel(idle->getReverbLevel());
        clip->setVolumeGroup(idle->getVolumeGroup());
        m_starter=g_bfSound->createSound(clip,m_engine);
        if (!m_starter) return;
        m_starter->setParent(this);
    }
    m_starter->play();
    world::functional::logFor(m_engine,!m_starter->isPlaying()?"starter silent: no voice":
        clip->getIs3dSound()?"starter heard from the engine":"starter heard in the cabin");
#else
    (void)clip;
    (void)silent;
    (void)placed;
#endif
}

void EngineSound::updateTracks(bool enabled)
{
    if (m_trackChannel<0) return;
    if (!enabled) {
        if (m_trackControlled) {
            m_evaluators[m_trackChannel].m_scale=1.f;
            if (m_sounds[m_trackChannel]->isPlaying()) m_sounds[m_trackChannel]->forceStop();
            m_trackControlled=false;
        }
        return;
    }
    m_trackControlled=true;
    const int i=m_trackChannel;
    const float speed=world::functional::trackLevel(m_velocity.x,m_velocity.z,*g_rpmWheel);
    m_values[i]=speed;
    m_evaluators[i].m_scale=speed>0?1.f:0.f;
    if (speed>0) {
        if (!m_sounds[i]->isPlaying()) m_sounds[i]->play();
    } else if (m_sounds[i]->isPlaying()) m_sounds[i]->forceStop();
}

void EngineSound::setVelocity(const Vec3& velocity)      { m_velocity = velocity; }

#if !DEDICATED
void EngineSound::updateFlyby()
{
    const world::EngineTemplate* const owner =
        static_cast<const world::EngineTemplate*>(world::object_detail::LayoutAccess::objectTemplate(m_engine));
    m_flyby.update(m_template->flyby, owner, m_engine, world::getRootParent(m_engine), m_velocity, 1.0f / 30.0f);
}
#endif


#if !DEDICATED
// [CHOSEN, not recovered] Ryan1490/OpenBF2#21. No polling by the legacy mixer.
vehicleaudio::DriveState EngineSound::driveState(int material) const
{
    vehicleaudio::DriveState result;
    if (!m_engine) return result;
    result.setDrive(m_engine->m_engineRunning, m_engine->m_wrecked, m_engine->m_byte208,
                    m_engine->m_gear, material, m_engine->m_soundRpm,
                    m_engine->m_rotationInput.z, m_engine->m_soundInput);
    world::IObject* root = world::getRootParent(m_engine);
    if (root) {
        auto* node = static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(root));
        if (node) {
            const Vec3& v = node->getPositionalSpeed();
            result.setMotion(v.x, v.y, v.z);
        }
    }
    return result;
}
#endif

// Updates load/RPM evaluators, snapping values below 1e-4 to zero.
// New-style load changes by at most 0.2 per call; old-style audio uses absolute RPM.

#if DEDICATED && !defined(_MSC_VER)
void EngineSound::update(bool engineOn, float input, int material)
#else
float EngineSound::update(bool engineOn, float input, int material)
#endif
{
    float value;
    if (m_newStyleAudio)
    {
#if DEDICATED && !defined(_MSC_VER)
        sound_tick_arithmetic::load(m_load,m_evaluators[1].m_scale,m_evaluators[2].m_scale,engineOn,input);
        value=sound_tick_arithmetic::audioValue(updateAudioRpm(engineOn,input,material));
#else
        const float target = engineOn ? input : 0.0f;
        float delta = target - m_load;
        if (delta < -0.2f)      delta = -0.2f;
        else if (delta > 0.2f)  delta = 0.2f;
        m_load += delta;
        float rpm1 = 1.0f - m_load;
        if (rpm1 < 0.0f) rpm1 = 0.0f; else if (rpm1 > 1.0f) rpm1 = 1.0f;
        m_evaluators[1].m_scale = rpm1;                                               // +0x44
        float rpm2 = m_load;
        if (rpm2 < 0.0f) rpm2 = 0.0f; else if (rpm2 > 1.0f) rpm2 = 1.0f;
        m_evaluators[2].m_scale = rpm2;                                               // +0x50
        value = updateAudioRpm(engineOn, input, material) / 1.1f;
        if (value < 0.0f) value = 0.0f; else if (value > 1.0f) value = 1.0f;
#endif
    }
    else
    {
        m_rpm = *m_rpmSource;
#if DEDICATED && !defined(_MSC_VER)
        value=sound_tick_arithmetic::legacyValue(m_rpm);
#else
        value = std::fabs(m_rpm / 1.2f);
#endif
    }
    if (std::fabs(value) < 0.000099999997f)
        value = 0.0f;
    m_values[1] = m_values[2] = m_values[0] = value;
#if !DEDICATED || defined(_MSC_VER)
    return value;
#endif
}

// both read end to end. Noise uses the shared engine RNG,
// exactly two draws per refresh; the material bias is applied only on that refresh.
float EngineSound::updateAudioRpm(bool engineOn, float input, int material)
{
    const float rpm = std::fabs(*m_rpmSource);
    if (!engineOn || input == 0.0f)
        m_noiseRpm = 0.0f;
    else if (m_noiseCountdown <= 0)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 083F2122..083F217E: multiply gain by wheel before the reciprocal;
        // only an unordered root spills the gain before the SQRTF fallback.
        const auto parameters = engine_sway_arithmetic::noiseParameters(rpm,
            m_template->m_materialTweak, *g_rpmWheel, m_velocity);
        const float noiseDraw = static_cast<float>(((Rand.getRaw() >> 7) | 1u) + 1u);
        m_noiseRpm = engine_sway_arithmetic::noise(parameters, noiseDraw); // 083F2249
        const float delayDraw = static_cast<float>(((Rand.getRaw() >> 7) | 1u) + 1u);
        // 083F219F divides the live speed by 30; 083F22EC stores before CVTTSS2SI.
        m_noiseCountdown = engine_sway_arithmetic::countdown(parameters, delayDraw);
        if (material < 0 && material != -2)
            m_noiseRpm = bf2x87::store(bf2x87::add(bf2x87::wide(0.30000001f),
                                                 bf2x87::wide(m_noiseRpm))); // 083F2322
#else
        const float amount = (0.1f * m_template->m_materialTweak)
                           * (6.5f / (rpm * 5.0f + 1.0f)) * *g_rpmWheel;
        const float speedSquared = m_velocity.x * m_velocity.x
                                 + m_velocity.y * m_velocity.y
                                 + m_velocity.z * m_velocity.z;
        const float low = amount * -0.30000001f;
        const float noiseDraw = static_cast<float>(((Rand.getRaw() >> 7) | 1u) + 1u);
        m_noiseRpm = (amount - low) * noiseDraw * 0.000000059604645f + low;
        const float delayDraw = static_cast<float>(((Rand.getRaw() >> 7) | 1u) + 1u);
        m_noiseCountdown = static_cast<int>((std::sqrt(speedSquared) * 0.033333335f
                                           * 23.0f + 2.0f)
                                          * delayDraw * 0.000000059604645f);
        if (material < 0 && material != -2)
            m_noiseRpm += 0.30000001f;
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    m_noiseCountdown = bf2x87::lowWord(static_cast<std::int64_t>(m_noiseCountdown) - 1);
#else
    --m_noiseCountdown;
#endif
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083F207A..083F20F2: add (rpm + noise) to the live sway. The
    // difference spills for FABS; target stays live until its field/argument store.
    using namespace bf2x87;
    const Real sway = updateSwayEffect(engineOn);
    const Real target = add(add(wide(rpm), wide(m_noiseRpm)), sway);
    if (std::fabs(store(sub(target, wide(m_audioRpm)))) < 0.001f)
    {
        m_audioRpm = store(target);
        m_audioVelocity = 0.0f;
    }
    else
        // ELF 083F2107..083F210C: smooth_in_out returns live, then FSTPS.
        m_audioRpm = store(smooth_in_out(m_audioRpm, store(target), &m_audioVelocity,
                                      *g_engineSoundSmoothTime, 0.033333335f));
#else
    const float sway = updateSwayEffect(engineOn);
    const float target = sway + m_noiseRpm + rpm;
    if (std::fabs(target - m_audioRpm) < 0.001f)
    {
        m_audioRpm = target;
        m_audioVelocity = 0.0f;
    }
    else
        m_audioRpm = static_cast<float>(smooth_in_out(m_audioRpm, target, &m_audioVelocity,
                                  *g_engineSoundSmoothTime, 0.033333335f));
#endif
    return m_audioRpm;
}

// Uses (gear - 1) / 5 for duration, but unscaled gear for amplitude and frequency.
// Downshifts halve amplitude even with the engine off. Requires engine and System.
EngineSound::SwayReturn EngineSound::updateSwayEffect(bool engineOn)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const int gear = m_engine->m_gear > 0 ? m_engine->m_gear : 1;
    const int oldGear = m_lastGear;
    if (gear != oldGear)
    {
        // ELF 083F2394..083F23BE: CVTSI2SS, live division by five, one store.
        const float factor = static_cast<float>(gear - 1);
        m_lastGear = gear;
        m_swayTime = engine_sway_arithmetic::duration(factor, m_template->m_swayTimeFirst,
                                                     m_template->m_swayTimeLast);
        playGearShift();
    }
    else
        m_swayTime = store(sub(wide(m_swayTime), wide(0.033333335f))); // 083F247C

    if (m_swayTime >= 0.0f)
    {
        const float gearValue = static_cast<float>(gear);
        // 083F23E7..083F2408: the downshift halves the live value after FSTS.
        const float amplitude = engine_sway_arithmetic::amplitude(gearValue,
            m_template->m_swayAmplitudeFirst, m_template->m_swayAmplitudeLast,
            m_swayTime, oldGear > gear, engineOn);
        const float time = store(g_system->getWallClockTimeExtended()); // 083D24A9 -> 083F2421
        const float remainder = std::fmod(time, 6.2831855f); // ELF calls 083F2424
        // 083F2429..083F2441: reload the template after the clock and remainder calls.
        const float phase = engine_sway_arithmetic::phase(remainder, gearValue,
            m_template->m_swayFrequencyFirst, m_template->m_swayFrequencyLast);
        return mul(libSinf(phase), wide(amplitude)); // ELF calls 083F2444
    }
    return wide(0.0f);
#else
    const int gear = m_engine->m_gear > 0 ? m_engine->m_gear : 1;
    const int oldGear = m_lastGear;
    if (gear != oldGear)
    {
        const float factor = static_cast<float>(gear - 1) * 0.2f;
        m_lastGear = gear;
        m_swayTime = m_template->m_swayTimeFirst
                   + factor * (m_template->m_swayTimeLast - m_template->m_swayTimeFirst);
        playGearShift();
    }
    else
        m_swayTime -= 0.033333335f;

    if (m_swayTime >= 0.0f)
    {
        const float gearValue = static_cast<float>(gear);
        float amplitude = (m_template->m_swayAmplitudeFirst
                           + (m_template->m_swayAmplitudeLast - m_template->m_swayAmplitudeFirst)
                           * gearValue) * m_swayTime;
        if (oldGear > gear)
            amplitude *= 0.5f;
        else
            amplitude *= engineOn ? 1.0f : 0.0f;
        const float time = static_cast<float>(g_system->getWallClockTime());
        const float frequency = m_template->m_swayFrequencyFirst
                              + (m_template->m_swayFrequencyLast - m_template->m_swayFrequencyFirst)
                              * gearValue;
        // [PLATFORM] PE uses double _CIfmod and x87 fsin; ELF calls fmodf/sinf.
        // Keep the PE's double math for the Windows native port; the period itself is float-valued.
#if defined(_WIN32)
        const double phase = std::fmod(static_cast<double>(time), static_cast<double>(6.2831855f))
                           * static_cast<double>(frequency) * static_cast<double>(0.85000002f);
        return static_cast<float>(std::sin(phase) * amplitude);
#else
        const float phase = std::fmod(time, 6.2831855f) * 0.85000002f * frequency;
        return std::sin(phase) * amplitude;
#endif
    }
    return 0.0f;
#endif
}

// the Load sound plays.
void EngineSound::playGearShift()
{
    if (!m_motorOff && m_sounds[3])
        m_sounds[3]->play();
}


// Creates and configures the engine's four named sound templates.

void EngineSound::initTemplates(world::EngineTemplate* t)
{
    struct Spec { const char* name; float minDistance; int loopCount; int stopType; };
    static const Spec s_specs[4] =
    {
        { "Idle", 3.0f, 0, 2 },
        { "Rpm1", 3.0f, 0, 0 },
        { "Rpm2", 3.0f, 0, 0 },
        { "Load", 1.0f, 1, 1 },
    };
    for (int i = 0; i < 4; ++i)
    {
        SoundObjectTemplate* s =
            static_cast<SoundObjectTemplate*>(t->addSoundTemplate(s_specs[i].name));
        s->impl()->setIs3dSound(true);                        // +0x68
        s->impl()->setMinDistance(s_specs[i].minDistance);     // +0x58
        s->impl()->setLoopCount(s_specs[i].loopCount);         // +0x18
        s->impl()->setStopType(s_specs[i].stopType);           // +0x70
    }
}

} // namespace hfe
} // namespace dice
