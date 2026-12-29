
// BF2Audio.dll only. Without BF2_IMAGE_BF2AUDIO this file compiles to nothing: the recursive
// sweeps that build BF2.exe and bf2_w32ded.exe (CMake's bf2_client_objects glob, build.cmd's
// all-TU census) must not carry the DLL's engine: its DllMain, its two exports and its own null
// Sound/SoundTemplate pair would collide with the host's, which loads this image at run time.
// Same convention as
// Code/BF2/RendDX9/BF2Render.cpp's BF2_IMAGE_RENDDX9 guard. Build with Code\Build\bf2audio.cmd.
#if defined(BF2_IMAGE_BF2AUDIO)
#include "BfSoundEngine.h"
#include "AudioStartupTrace.h"
#include "Acoustics.h"
#include "Sound.h"
#include "Sample.h"
#include "SoundFile.h"
#include "SoundEvaluator.h"
#include "SoundDefaults.h"
#include "OpenALProvider.h"
#include "OpenALSample.h"
#include "Reverb.h"
#include "Music.h"
#include "SoundTrace.h"
#include "Win32System.h"
#include "SoundMix.h"
#include "SoundEngineMath.h"
#include "../../Platform/MsvcRand.h"   // [CHOSEN, not recovered] MSVCR71 rand range (RAND_MAX 0x7FFF)
#include "../../Platform/X87Compat.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include "../../../Instrumentation/SoundTrace.h"

namespace dice {
namespace hfe {

namespace {
const char* const kFile = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Sound\\SoundEngine\\BfSoundEngine.cpp";

Vec3 makeVec3(float x, float y, float z)
{
    Vec3 v;
    v.x = x; v.y = y; v.z = z;
    return v;
}

Mat4 makeIdentity()
{
    Mat4 m;
    for (int i = 0; i < 16; ++i)
        m.m[i] = 0.0f;
    m.m[0] = 1.0f; m.m[5] = 1.0f; m.m[10] = 1.0f; m.m[15] = 1.0f;
    return m;
}

// the std::sort comparator loadAllFiles hands the file vector - by name.
// BF2Audio.dll 0x10004C40.
bool soundFileNameLess(const SoundFile* a, const SoundFile* b)
{
    return a->m_name < b->m_name;
}

char s_formatBuffer[2048];      // ds:100464B0
} // namespace

// The TU's globals
ISoundTrace*     g_soundTrace          = 0;               // ds:10046454
ISoundFileIO*    g_soundFileIO         = 0;               // ds:10046458
BfSoundEngine*   g_soundEngineInstance = 0;               // ds:1004645C
SoundProperties* g_soundProperties     = 0;               // ds:10046460
ISound*          g_nullSound           = 0;               // ds:getSoundEngine news it
ISoundTemplate*  g_nullSoundTemplate   = 0;               // ds:10046450
const int        g_framesPerSecond     = 30;
const Vec3       g_zeroVector          = makeVec3(0.0f, 0.0f, 0.0f);   // ds:10046464
const Vec3       g_defaultFacing       = makeVec3(0.0f, 0.0f, 1.0f);
const Vec3       g_defaultUp           = makeVec3(0.0f, 1.0f, 0.0f);
Mat4             g_identityMatrix      = makeIdentity();
float            g_maxDistanceCutoff   = 0.02f;
float            g_airMinDistance      = 0.0f;            // ds:10046438
float            g_airMaxDistance      = 0.0f;            // ds:1004643C
float            g_airMax              = 0.0f;            // ds:10046440
float            g_airEaxMinDistance   = 0.0f;            // ds:10046444
float            g_airEaxMaxDistance   = 0.0f;            // ds:10046448

// BF2Audio.dll 0x100042B0: unordered input passes through both tests.
float clamp01(float v)
{
    if (bf2x87::less(bf2x87::wide(v), bf2x87::wide(0.0f)))
        return 0.0f;
    if (bf2x87::greater(bf2x87::wide(v), bf2x87::wide(1.0f)))
        return 1.0f;
    return v;
}

// BF2Audio.dll 0x10004F10.
char* sndFormat(const char* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    _vsnprintf(s_formatBuffer, 0x800, fmt, va);
    va_end(va);
    return s_formatBuffer;
}


// SoundProperties


// thirty-three `m_index[name] = i; m_values[i] = default` pairs, in this order.
SoundProperties::SoundProperties()
{
    static const struct { const char* name; float value; } kDefaults[RetailCount] =
    {
        { "ambient-fade-time",               4.0f  },
        { "ambient-forced-fade-time",        1.0f  },
        { "ambient-indoor-obstruction",      0.98f },
        { "ambient-indoor-obstruction-speed", 0.08f },
        { "distance-delay-threshold",        5.0f  },
        { "distance-delay-factor",           1.0f  },
        { "max-distance-cutoff",             0.02f },
        { "prio-k-frontback",                0.0f  },
        { "prio-k-rightleft",                0.0f  },
        { "prio-k-age",                      0.5f  },
        { "prio-age-only-distance",          5.0f  },
        { "prio-k-distance",                 1.0f  },
        { "balance2d3d-default",             0.5f  },
        { "balance2d3d-eax",                 0.5f  },
        { "airabsorption-mindistance",       15.0f },
        { "airabsorption-maxdistance",       30.0f },
        { "airabsorption-max",               0.9f  },
        { "airabsorption-eax-mindistance",   30.0f },
        { "airabsorption-eax-maxdistance",   60.0f },
        { "airabsorption-eax-dbpermeter",    -5.0f },
        { "soundfile-use-usagerefcount",     0.0f  },
        { "dbg0",                            0.0f  },
        { "dbg1",                            0.0f  },
        { "dbg2",                            0.0f  },
        { "dbg3",                            0.0f  },
        { "use-source-pool",                 0.0f  },
        { "required-buffer-size",            31.0f },
        { "use-2d-occlusion",                0.0f  },
        { "listener-3d-obstruction",         0.0f  },
        { "listener-3d-obstruction-factor",  0.85f },
        { "allow-any-system-openal",         0.0f  },
        { "enable-culling",                  1.0f  },
        { "min-free-sources",                4.0f  },
    };
    for (int i = 0; i < RetailCount; ++i)
    {
        m_index[std::string(kDefaults[i].name)] = i;
        m_values[i] = kDefaults[i].value;
    }
    // [CHOSEN, not recovered] Sound rework (docs/retail-fixes.md).
    for (int i = RetailCount; i < soundmix::CategoryBase; ++i)
        defineProperty(i, soundmix::propertyDefaults()[i - RetailCount].name,
                       soundmix::propertyDefaults()[i - RetailCount].value);
    for (int c = 0; c < soundmix::CategoryCount; ++c)
    {
        for (int p = 0; p < soundmix::PropertiesPerCategory; ++p)
            defineProperty(soundmix::CategoryBase + c * soundmix::PropertiesPerCategory + p,
                           (std::string(soundmix::categoryName(c)) + "-" + soundmix::categoryPropertyName(p)).c_str(),
                           soundmix::categoryDefault(c, p));
    }
}

// index 0 is held to 0..100, 2 and 3 to 0..1, the rest stored raw.
// BF2Audio.dll 0x10004410. The index-zero retail clamp maps NaN to zero.
void SoundProperties::set(int index, float value)
{
    if (index == 0)
    {
        float v = value;
        if (bf2x87::greaterEqual(bf2x87::wide(v), bf2x87::wide(100.0f)))
            v = 100.0f;
        // 0x10004473 FCMOVB includes unordered.
        if (!bf2x87::greaterEqual(bf2x87::wide(v), bf2x87::wide(0.0f)))
            v = 0.0f;
        m_values[0] = v;
    }
    else if (index <= 1 || index > 3)
    {
        m_values[index] = value;
    }
    else
    {
        m_values[index] = clamp01(value);
    }
}

// BF2Audio.dll 0x100064D0. [INFERRED] Helper name; existing initialization stays in place.
void SoundProperties::defineProperty(int index, const char* name, float value)
{
    m_values[index] = value;
    m_index[std::string(name)] = index;
}

void SoundProperties::setByName(const char* name, float value)
{
    std::map<std::string, int>::iterator it = m_index.find(std::string(name));
    if (it == m_index.end())
        g_soundTrace->warning(sndFormat("Cannot set unknown property %s", name), kFile, 434);
    else
        set(it->second, value);
}

float SoundProperties::getByName(const char* name) const
{
    std::map<std::string, int>::const_iterator it = m_index.find(std::string(name));
    if (it != m_index.end())
        return m_values[it->second];
    g_soundTrace->warning(sndFormat("Cannot get unknown property %s", name), kFile, 450);
    return 0.0f;
}


// Min-heap comparator: the earliest ready sample is first.
// BF2Audio.dll 0x10004290.
bool SampleReadyLater::operator()(const Sample* a, const Sample* b) const
{
    return a->m_readyFrame > b->m_readyFrame;
}

// Higher priority first; equal priorities use later start times first.
// BF2Audio.dll 0x100043C0.
bool SamplePriorityOrder::operator()(const Sample* a, const Sample* b) const
{
    if (a->m_priority == b->m_priority)
        return a->m_startFrame > b->m_startFrame;
    return a->m_priority > b->m_priority;
}


// BfSoundEngine - construction


BfSoundEngine::BfSoundEngine()
    : m_initialized(false), m_quality(0), m_activeProvider(0), m_provider(0),
      m_sampleRate(44100), m_bits(16), m_masterVolume(0.0f), m_gain2d(1.0f), m_gain3d(1.0f),
      m_listenerPosition(&g_zeroVector), m_listenerFacing(&g_defaultFacing),
      m_listenerUp(&g_defaultUp), m_listenerVelocity(&g_zeroVector),
      m_ownsTrace(false), m_ownsFileIO(false), m_frame(0), m_updateCount(0),
      m_maxVoices(16), m_listenerReverb(0.5f),
      m_tinnitusSound(0), m_tinnitusStart(0), m_tinnitusEnd(-1), m_tinnitusVolume(0.0f),
      m_tinnitusT(0.0f), m_tinnitusLevel(0.0f), m_tinnitusFadeOutAt(0.0f),
      m_interactiveMode(false), m_reverb(0), m_voices(0), m_lastQuality(0),
      m_underwater(false), m_underwaterOcclusion(0.0f), m_mixDuck(0.0f),
      m_mixFrame(0), m_logFrame(0), m_shotLoops(0), m_plainLoops(0)
{
    m_provider = OpenALProvider::create();          // +0x30 before the trace sink exists
    for (int i = 0; i < 8; ++i)
        m_groupVolume[i] = 1.0f;
    m_listenerMatrix = makeIdentity();
    m_listenerVelocityLocal = makeVec3(0.0f, 0.0f, 0.0f);
    std::memset(&m_stats, 0, sizeof(m_stats));

    // The DLL's own defaults, until BfSound::init hands over the client's implementations.
    g_soundFileIO = new DefaultSoundFileIO;
    m_ownsFileIO  = true;
    g_soundTrace  = new DefaultSoundTrace;
    m_ownsTrace   = true;
}

// BF2Audio.dll 0x10006E30. Member cleanup order differs after shutdown.
BfSoundEngine::~BfSoundEngine()
{
    if (m_tinnitusSound)
        m_tinnitusSound->release();
    shutdown();
    if (m_ownsFileIO)
    {
        delete static_cast<DefaultSoundFileIO*>(g_soundFileIO);   // raw free: no virtual destructor
        g_soundFileIO = 0;
    }
    if (m_ownsTrace)
    {
        delete static_cast<DefaultSoundTrace*>(g_soundTrace);
        g_soundTrace = 0;
    }
    if (m_reverb)
        delete m_reverb;
    // The containers empty themselves once more (shutdown() already did) and then destruct.
    clearDelayed();
    clearList(m_waiting);
    clearList(m_playing);
    // not deleted, as shipped: m_provider.
}


// ISoundEngine - lifecycle


int BfSoundEngine::initialize(SoundQuality quality, const char* provider, int voices)
{
    if (!win32::hasSoundDevice())
    {
        audioStartupTrace("[AUDIO] engine stage=device result=1\n");
        g_soundTrace->warning(sndFormat("No sound card detected"), kFile, 583);
        return 1;
    }
    std::string name(provider ? provider : "0");
    if (!m_initialized || (int) quality != m_lastQuality || !(provider == m_providerName) || voices != m_voices)
    {
        m_voices       = voices;
        m_providerName = name;
        m_lastQuality  = quality;
        const bool musicWasPlaying = musicStop(0.0f);
        m_initialized = false;
        m_quality     = quality;
        refreshProviders();
        flushPending();
        unloadFiles(true, false);
        const int err = openProvider(name);
        if (err)
        {
            audioStartupTrace("[AUDIO] engine stage=provider result=%d\n", err);
            return err;
        }
        updateVoiceLimit(voices);
        setMasterVolume(m_masterVolume);
        m_initialized = true;
        loadAllFiles();
        if (m_reverb)
            m_reverb->markDirty();
        if (musicWasPlaying)
            musicPlay();
    }
    audioStartupTrace("[AUDIO] engine stage=ready result=0 voices=%d eax=%d\n", m_voices, getEaxVersion());
    return 0;
}

// [CHOSEN, not recovered] #16 #21. No listener state from a previous map or device.
void BfSoundEngine::resetMix()
{
    m_mixDuck = 0.0f;
    m_mixFrame = m_frame;
    m_returnLevel = -1.0f;
    g_soundProperties->set(soundmix::StatDuck, 0);
    g_soundProperties->set(soundmix::StatRays, 0);
    g_soundProperties->set(soundmix::StatReuse, 0);
    m_blast = acoustics::Blast();
    m_activity = ambience::Activity();
    m_localActive = false;
    g_soundProperties->set(soundmix::StatShock, 0);
    g_soundProperties->set(soundmix::StatShockPeak, 0);
    g_soundProperties->set(soundmix::StatShockDistance, 0);
    g_soundProperties->set(soundmix::StatCover, 0);
}

void BfSoundEngine::shutdown()
{
    resetMix();
    musicStop(0.0f);
    setListenerPosition(0);
    setListenerOrientation(0, 0);
    setListenerVelocity(0);
    flushPending();
    unloadFiles(true, true);
    purgeLoopInfoCache();
    for (unsigned int i = 0; i < m_soundFiles.size(); ++i)
    {
        m_soundFiles[i]->m_oggLoopInfo = 0;
        m_soundFiles[i]->release();
    }
    stopNewSamples();
    clearList(m_playing);
    clearList(m_waiting);
    clearDelayed();
    std::vector<SoundFile*>().swap(m_soundFiles);
    if (m_activeProvider)
        m_activeProvider->close();
    m_activeProvider = 0;
    setSoundFileIO(0);
    setSoundTrace(0);
    m_initialized = false;
}

// No null guard on the allocation: the shipped body calls addRef through it.
ISoundTemplate* BfSoundEngine::createTemplate()
{
    SoundTemplate* t = new SoundTemplate;
    t->addRef();
    return t;
}

void BfSoundEngine::loadSoundFiles()
{
    resetMix();
    unloadFiles(false, false);
    loadAllFiles();
    m_triggers.sort();
}

void BfSoundEngine::stopAllSamples()
{
    resetMix();
    stopNewSamples();
    stopAllInList(m_playing, true);
    stopAllInList(m_waiting, true);
    processStopRequests();
    clearDelayed();
}


// ISoundEngine - volumes and the listener


// The provider receives the unclamped value, and only when the clamped one changed.
void BfSoundEngine::setMasterVolume(float v)
{
    float clamped;
    if (v >= 0.0f)
        clamped = v <= 1.0f ? v : 1.0f;
    else
        clamped = 0.0f;
    if (clamped != m_masterVolume)
    {
        m_masterVolume = clamped;
        if (m_activeProvider)
            m_activeProvider->setMasterVolume(v);
    }
}

// Clamps volume for group indices 0 through 7; rejects negative indices.
void BfSoundEngine::setVolumeForGroup(int group, float v)
{
    if ((unsigned int) group < 8)
        m_groupVolume[group] = clamp01(v);
}

float BfSoundEngine::getVolumeForGroup(int group) const
{
    if ((unsigned int) group >= 8)
        return 1.0f;
    return m_groupVolume[group];
}

// a null pointer selects the built-in default.
void BfSoundEngine::setListenerPosition(const Vec3* p)
{
    m_listenerPosition = p ? p : &g_zeroVector;
}

void BfSoundEngine::setListenerOrientation(const Vec3* facing, const Vec3* up)
{
    m_listenerFacing = facing ? facing : &g_defaultFacing;
    m_listenerUp     = up ? up : &g_defaultUp;
}

void BfSoundEngine::setListenerVelocity(const Vec3* v)
{
    m_listenerVelocity = v ? v : &g_zeroVector;
}

void BfSoundEngine::setListenerReverb(float r)
{
    if (r >= 0.0f)
        m_listenerReverb = r <= 1.0f ? r : 1.0f;
    else
        m_listenerReverb = 0.0f;
}

// Clamps negative Doppler factors to zero and forwards to the active provider.
void BfSoundEngine::setDopplerEffect(float f)
{
    if (f < 0.0f)
        f = 0.0f;
    if (m_activeProvider)
        m_activeProvider->setDopplerFactor(f);
}

float BfSoundEngine::getDopplerEffect() const
{
    if (!m_activeProvider)
        return 0.0f;
    return m_activeProvider->getDopplerFactor();
}


// ISoundEngine - the frame


void BfSoundEngine::update(int steps)
{
    // [CHOSEN, not recovered] Zero steps is a rendered frame between two ticks: only the placement
    // moves. The recovered host never asks for it; retail's DLL would return here.
    if (steps == 0 && isInitialized() && soundmix::enabled(soundmix::ListenerSmooth))
        refreshPlacement();
    if (!(steps > 0 && isInitialized()))
        return;
    g_maxDistanceCutoff = g_soundProperties->get(SoundProperties::MaxDistanceCutoff);
    g_airMinDistance    = g_soundProperties->get(SoundProperties::AirAbsorptionMinDistance);
    g_airMaxDistance    = g_soundProperties->get(SoundProperties::AirAbsorptionMaxDistance);
    g_airMax            = g_soundProperties->get(SoundProperties::AirAbsorptionMax);
    g_airEaxMinDistance = g_soundProperties->get(SoundProperties::AirAbsorptionEaxMinDistance);
    g_airEaxMaxDistance = g_soundProperties->get(SoundProperties::AirAbsorptionEaxMaxDistance);
    if (m_activeProvider)
        m_activeProvider->setAirAbsorption(g_soundProperties->get(SoundProperties::AirAbsorptionEaxDbPerMeter));
    // [CHOSEN, not recovered] #21. Turning it off forgets the previous neighbourhood.
    const bool active = soundmix::enabled(soundmix::LocalAmbience) && !getInteractiveMode();
    if (m_localActive && !active) m_activity = ambience::Activity();
    if (!m_localActive && active) ++m_localGeneration;
    m_localActive = active;
    updateBalance();
    updateTinnitus();
    updateListener();
    m_ambient.update();
    m_triggers.update(m_listenerPosition);
    for (unsigned int i = 0; i < m_newSamples.size(); ++i)
        schedule(m_newSamples[i]);
    std::vector<Sample*>().swap(m_newSamples);      // the storage is released, not just emptied
    updateSamples(steps);
    m_frame += steps;
    ++m_updateCount;
    if (!m_newSamples.empty())
    {
        g_soundTrace->warning(sndFormat("Scheduled sounds list is not empty when it should be. The following samples were found:"),
                              kFile, 1267);
        for (unsigned int i = 0; i < m_newSamples.size(); ++i)
        {
            const char* fileName = "NULL";
            Sample* s = m_newSamples[i];
            if (s)
            {
                if (s->m_sound->getTemplateImpl()->getSampleCount() > 0)
                    fileName = s->m_sound->getTemplateImpl()->getSoundFile(0)->m_name.c_str();
            }
            g_soundTrace->warning(sndFormat("%2d: %s", i, fileName), kFile, 1273);
        }
    }
    processStopRequests();
    musicUpdateVolume();
    writeSoundLog();
}


// ISoundEngine - tinnitus


void BfSoundEngine::setTinnitusSound(const char** names, int count)
{
    stopTinnitus(true);
    if (m_tinnitusSound)
    {
        m_tinnitusSound->release();
        m_tinnitusSound = 0;
    }
    ISoundTemplate* t = createTemplate();
    t->setIs3dSound(false);
    t->setFilenames(names, count);
    t->setLoopCount(0);
    t->setReverbLevel(0.0f);
    t->setGlobalEffectLevel(0.0f);
    t->setStopType(0);
    t->setIsUsed();
    m_tinnitusSound = t->createSound();
    t->release();
    if (!m_tinnitusSound)
        g_soundTrace->warning(sndFormat("Failed to create tinnitus sound"), kFile, 914);
}

// A negative hold means "hold until stopTinnitus": the envelope parameter is
// then frozen at the middle of the hold plateau (m_tinnitusFadeOutAt) until the stop releases it.
void BfSoundEngine::startTinnitus(float attack, float hold, float release, float volume, int index)
{
    if (!m_tinnitusSound)
        return;
    if (m_tinnitusSound->isPlaying())
        stopTinnitus(true);
    if (attack < 0.1f)
        attack = 0.1f;
    const bool holdUntilStopped = hold < 0.0f;
    if (hold < 0.1f)
        hold = 0.1f;
    if (release < 0.1f)
        release = 0.1f;
    if (volume >= 0.0f)
    {
        if (volume > 1.0f)
            volume = 1.0f;
    }
    else
    {
        volume = 0.0f;
    }
    const float attackEnd = attack + hold;
    const float total     = release + attackEnd;
    const float inv       = 1.0f / total;
    EnvelopePoint points[4];        // the DLL's spelling of the host's SoundEnvelopePoint (same 12 bytes)
    points[0].x = 0.0f;            points[0].yMin = 0.0f; points[0].yMax = 0.0f;
    points[1].x = inv * attack;    points[1].yMin = 1.0f; points[1].yMax = 0.0f;
    points[2].x = inv * attackEnd; points[2].yMin = 1.0f; points[2].yMax = 0.0f;
    points[3].x = 1.0f;            points[3].yMin = 0.0f; points[3].yMax = 0.0f;
    static_cast<Sound*>(m_tinnitusSound)->getTemplateImpl()->setVolumeEnvelope(
        0.0f, 1.0f, 0.0f, 1.0f, false, 4, reinterpret_cast<const SoundEnvelopePoint*>(points));
    m_tinnitusSound->setVolumeEvaluator(0, &m_tinnitusT);
    int frames = (int) (total * 30.0f);
    if (frames < 20)
        frames = 20;
    if (m_tinnitusSound->playSample(index))
    {
        m_tinnitusStart     = m_frame;
        m_tinnitusEnd       = m_tinnitusStart + frames;
        m_tinnitusVolume    = volume;
        m_tinnitusT         = 0.0f;
        m_tinnitusLevel     = 0.0f;
        m_tinnitusFadeOutAt = holdUntilStopped ? (hold * 0.5f + attack) * inv : -1.0f;
    }
}

void BfSoundEngine::stopTinnitus(bool force)
{
    if (m_tinnitusSound && m_tinnitusEnd >= 0)
    {
        if (force || m_tinnitusFadeOutAt < 0.0f)
        {
            m_tinnitusSound->stop();
            m_tinnitusEnd   = -1;
            m_tinnitusLevel = 0.0f;
        }
        else
        {
            m_tinnitusFadeOutAt = -1.0f;    // release the frozen parameter: the envelope runs out
        }
    }
}

// BF2Audio.dll 0x10004CE0. Retail retains the evaluator result in x87 for its stop test.
void BfSoundEngine::updateTinnitus()
{
    if (m_tinnitusEnd < 0)
        return;
    const float t = (float) ((double) (m_frame - m_tinnitusStart) / (double) (m_tinnitusEnd - m_tinnitusStart));
    m_tinnitusT = t;
    if (m_tinnitusFadeOutAt >= 0.0f && t > m_tinnitusFadeOutAt)
        m_tinnitusT = m_tinnitusFadeOutAt;
    ISoundEvaluator* evaluator = m_tinnitusSound->getVolumeEvaluator();
    const float v = evaluator->getValue(m_tinnitusT, 0);
    m_tinnitusLevel = v * m_tinnitusVolume;
    if (v <= FLT_EPSILON && m_frame > m_tinnitusStart)
        stopTinnitus(true);
}


// ISoundEngine - triggers, ambience, properties, reverb, sinks


void BfSoundEngine::addTrigger(ISoundTemplate* t)      { m_triggers.addTrigger(t); }
int  BfSoundEngine::numTriggers() const                { return m_triggers.numTriggers(); }
void BfSoundEngine::setTrigger(ISound* s)              { m_triggers.setTrigger(static_cast<Sound*>(s)); }
ISound* BfSoundEngine::getTrigger() const              { return m_triggers.getTrigger(); }
void BfSoundEngine::removeTrigger(ISoundTemplate* t)   { m_triggers.removeTrigger(t); }

void BfSoundEngine::removeAllTriggers()
{
    m_ambient.stopAll(0.0f);
    m_triggers.removeAll();
}

void BfSoundEngine::setProperty(const char* name, float v)
{
    g_soundProperties->setByName(name, v);
    // [CHOSEN, not recovered] #16. The device often opens before a mod
    // declaration or a server welcome. Retain the requested profile count.
    if (m_initialized && m_activeProvider &&
        (!std::strcmp(name, "sound-rework") || !std::strcmp(name, "min-voices")))
    {
        const int before = m_maxVoices;
        updateVoiceLimit(m_voices);
        if (m_maxVoices < before && g_sourceCount > m_maxVoices)
            purgeSourcePool();
        if (before != m_maxVoices)
            audioStartupTrace("[AUDIO] voice limit profile=%d before=%d now=%d capacity=%d\n",
                              m_voices, before, m_maxVoices, m_activeProvider->getMaxVoices());
    }
    // [CHOSEN, not recovered] #16. A server welcome can arrive after sorting.
    if (!std::strcmp(name, "sound-rework")) {
        resetMix();
        if (soundmix::enabled()) m_triggers.prepareZones();
    } else if (!std::strcmp(name, "stable-zones") && v > 0) {
        m_triggers.prepareZones();
    }
}
float BfSoundEngine::getProperty(const char* name) const        { return g_soundProperties->getByName(name); }

// A preset that fails to load takes the Reverb object with it.
void BfSoundEngine::setReverb(const char* name)
{
    if (!m_reverb)
        m_reverb = new Reverb;
    m_returnLevel = -1.0f;
    if (!m_reverb->load(name))
    {
        if (m_reverb)
            delete m_reverb;
        m_reverb = 0;
    }
}

// Replaces file I/O; null restores the DLL's default implementation.
void BfSoundEngine::setSoundFileIO(ISoundFileIO* io)
{
    if (g_soundFileIO && m_ownsFileIO)
        delete static_cast<DefaultSoundFileIO*>(g_soundFileIO);
    if (io)
    {
        g_soundFileIO = io;
        m_ownsFileIO  = false;
    }
    else
    {
        g_soundFileIO = new DefaultSoundFileIO;
        m_ownsFileIO  = true;
    }
}

void BfSoundEngine::setSoundTrace(ISoundTrace* trace)
{
    if (g_soundTrace && m_ownsTrace)
        delete static_cast<DefaultSoundTrace*>(g_soundTrace);
    if (trace)
    {
        g_soundTrace = trace;
        m_ownsTrace  = false;
    }
    else
    {
        g_soundTrace = new DefaultSoundTrace;
        m_ownsTrace  = true;
    }
}

// counts the files this quality wants, that are used, and are not loaded yet.
// [CHOSEN, not recovered] Retail answers nothing else (the pointer is always null). This one answers
// the names in the order of loadAllFiles, as a const char* const* that holds until the next call.
void* BfSoundEngine::getSoundFiles(int* count)
{
    if (!count)
        return 0;
    std::vector<const SoundFile*> files;
    for (unsigned int i = 0; i < m_soundFiles.size(); ++i)
    {
        SoundFile* f = m_soundFiles[i];
        if (f && f->isWantedAtQuality() && f->isUsed() && !f->m_loaded)
            files.push_back(f);
    }
    std::sort(files.begin(), files.end(), soundFileNameLess);

    static std::vector<const char*> names;
    names.clear();
    for (unsigned int i = 0; i < files.size(); ++i)
        names.push_back(files[i]->m_name.c_str());
    *count = (int) names.size();
    return names.empty() ? 0 : &names[0];
}

void* BfSoundEngine::get3dProviders(int* count)
{
    refreshProviders();
    if (count)
        *count = m_providerNames.empty() ? 0 : (int) m_providerNames.size();
    return m_providerNames.empty() ? 0 : (void*) &m_providerNames[0];
}

void* BfSoundEngine::getStats()
{
    updateStats();
    return &m_stats;
}

void BfSoundEngine::playAmbient(ISound* s, float fadeSeconds)   { m_ambient.play(s, fadeSeconds); }
void BfSoundEngine::stopAmbient(float fadeSeconds)              { m_ambient.stopAll(fadeSeconds); }

int BfSoundEngine::getEaxVersion() const
{
    if (m_activeProvider)
        return m_activeProvider->getEaxVersion();
    return 0;
}

// BF2Audio.dll 0x10004B80: no records - the count is zeroed and the list is null.
const PlayingSampleInfo* BfSoundEngine::queryPlayingSamples(int* count)
{
    if (count)
        *count = 0;
    return 0;
}

void BfSoundEngine::setProfilerClient(IProfilerClient* p)
{
    g_profilerClient = (IProfilerClient*) &g_nullProfilerClient;
    if (p)
        g_profilerClient = p;
}

// the music calls answer false while the engine is down.
bool BfSoundEngine::loadMusic(const char* name)
{
    if (isInitialized())
        return musicLoad(name);
    return false;
}

bool BfSoundEngine::playMusic()
{
    if (isInitialized())
        return musicPlay();
    return false;
}

bool BfSoundEngine::stopMusic(float fadeSeconds)
{
    if (isInitialized())
        return musicStop(fadeSeconds);
    return false;
}


// What the Sounds and Samples call


#if defined(_WIN64)
// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only use the selected file. Re-running
// the chooser for diagnostics would also advance the game's random sequence.
static void traceSample(soundtrace::Stage stage, int frame, Sample* s, int delay = -1)
{
    if (!soundtrace::channel() || !s || !s->m_sound) return;
    const SoundFile* file = s->getSoundFile();
    soundtrace::emit(stage, frame, s->m_sound->getTemplate(), s, s->m_index,
                     file ? file->m_name.c_str() : 0, delay, -1, -1, -1, -1, -1, -1, -1, s->m_priority);
}
#define OBF2_SAMPLE_EVENT(stage, sample) traceSample(soundtrace::stage, m_frame, sample)
#else
#define OBF2_SAMPLE_EVENT(stage, sample) ((void)0)
#endif

// [CHOSEN, not recovered] BF2_SOUND_LOG=1: a sound that was to be heard while its file is not in memory, once each, in SoundMissing.log. The level loads only the
// files of what is there when it begins.
namespace {
void noteSilent(const SoundFile* file)
{
    static const bool wanted = std::getenv("BF2_SOUND_LOG") != 0;
    static std::set<std::string> known;
    if (!wanted || !file || !known.insert(file->m_name).second)
        return;
    static std::FILE* const log = std::fopen("SoundMissing.log", "w");
    if (log)
        std::fprintf(log, "%s\n", file->m_name.c_str()), std::fflush(log);
}
} // anonymous namespace

// Transfers the provider-created sample to its Sound and queues it for the next update.
// BF2Audio.dll 0x10006180. Retail tests the full file pointer from template slot +0xCC.
Sample* BfSoundEngine::playSample(Sound* sound, int index, const Vec3* position)
{
    if (!sound)
        return 0;
    if (!m_activeProvider)
        return 0;
    ISoundTemplate* t = sound->getTemplate();
    const SoundFile* selected = t->checkSampleAvailable(index);
#if defined(_WIN64)
    if (soundtrace::channel()) {
        // #1. Distinguish an unavailable slot from a failed load without another load or draw.
        const SoundFile* slot = selected ? selected : sound->getTemplateImpl()->getSoundFile(index);
        const auto stage = !slot ? soundtrace::UnavailableSlot : !selected ? soundtrace::MissingFile
                          : !slot->m_loaded ? soundtrace::NotLoaded : soundtrace::Request;
        soundtrace::emit(stage, m_frame, t, 0, index, slot ? slot->m_name.c_str() : 0);
    }
#endif
    if (!selected || !selected->m_loaded)
        noteSilent(selected);
    if (!selected)
        return 0;
    if (shouldCull(sound, position))
    {
#if defined(_WIN64)
        if (soundtrace::channel()) {
            Vec3 where;
            const Vec3* p = sound->computePosition(&where, position);
            const float dx = m_listenerPosition->x - p->x, dy = m_listenerPosition->y - p->y,
                        dz = m_listenerPosition->z - p->z;
            soundtrace::emit(soundtrace::Culled, m_frame, t, 0, index, selected->m_name.c_str(),
                             -1, std::sqrt(dx*dx+dy*dy+dz*dz), -1, -1, sound->getTemplateImpl()->rangeScale());
        }
#endif
        return 0;
    }
    // [CHOSEN, not recovered] Sound rework: a recording made for another distance takes no voice.
    if (t->getIs3dSound() && !(sound->getSoundFlags() & soundmix::OwnShot))
    {
        Vec3 where;
        const Vec3* p = sound->computePosition(&where, position);
        const float dx = m_listenerPosition->x - p->x;
        const float dy = m_listenerPosition->y - p->y;
        const float dz = m_listenerPosition->z - p->z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (sound->getTemplateImpl()->layerGain(distance) <= 0.0f)
        {
#if defined(_WIN64)
            if (soundtrace::channel())
                soundtrace::emit(soundtrace::OtherLayer, m_frame, t, 0, index,
                                 selected->m_name.c_str(), -1, distance, 0);
#endif
            soundmix::count(soundmix::StatLayered);
            return 0;
        }
    }
    Sample*  holder = 0;
    Sample** made   = m_activeProvider->createSample(&holder, sound->getTemplateImpl(), index, position);
    Sample*  sample = *made;
    *made = 0;
    if (holder)
        delete holder;
    if (!sample)
    {
#if defined(_WIN64)
        if (soundtrace::channel())
            soundtrace::emit(soundtrace::NoSample, m_frame, t, 0, index, selected->m_name.c_str());
#endif
        return 0;
    }
    sample->m_sound = sound;
    sound->addPlaying();
    sample->m_index = (short) index;
    if (!sample->getSoundFile()->m_numSamples)
    {
        OBF2_SAMPLE_EVENT(Empty, sample);
        delete sample;
        return 0;
    }
    m_newSamples.push_back(sample);
    sample->m_pending = false;
    return m_newSamples.back();
}

// A sample still queued for scheduling is stopped later (a non-forced stop goes
// to m_stopRequests, processed after this frame's scheduling) or deleted now (forced); otherwise the
// playing list first, then the waiting list (always forced there), then the delay heap, where the
// sample is only detached from its Sound - startDelayed deletes it when its turn comes.
// BF2Audio.dll 0x10006260. Retail does not materialize this body's Boolean status.
bool BfSoundEngine::stopSample(Sample* s, bool force)
{
    for (unsigned int i = 0; i < m_newSamples.size(); ++i)
    {
        if (m_newSamples[i] && m_newSamples[i] == s)
        {
            if (!force)
            {
                m_stopRequests.push_back(m_newSamples[i]);
                return true;
            }
            if (m_newSamples[i])
                delete m_newSamples[i];
            m_newSamples[i] = 0;
            return true;
        }
    }
    if (stopInList(m_playing, s, force))
        return true;
    if (stopInList(m_waiting, s, true))
        return true;
    for (std::vector<Sample*>::iterator it = m_delayed.begin(); it != m_delayed.end(); ++it)
    {
        if (*it == s)
        {
            (*it)->detachFromSound();
            return true;
        }
    }
    return false;
}

// The same three stages for every sample of one Sound.
// BF2Audio.dll 0x10006320.
void BfSoundEngine::stopSound(Sound* sound, bool force)
{
    for (unsigned int i = 0; i < m_newSamples.size(); ++i)
    {
        Sample* s = m_newSamples[i];
        if (s && s->m_sound == sound)
        {
            if (!force)
            {
                m_stopRequests.push_back(m_newSamples[i]);
            }
            else
            {
                if (s)
                    delete s;
                m_newSamples[i] = 0;
            }
        }
    }
    stopSoundInList(m_playing, sound, force);
    stopSoundInList(m_waiting, sound, true);
    for (std::vector<Sample*>::iterator it = m_delayed.begin(); it != m_delayed.end(); ++it)
    {
        if ((*it)->m_sound == sound)
            (*it)->detachFromSound();
    }
}

// Names are matched lower-cased; a new file is referenced twice - once for the
// engine's own list, once for the caller.
// BF2Audio.dll 0x10006030. Retail copies the by-value name again and sign-extends tolower input.
SoundFile* BfSoundEngine::getOrCreateSoundFile(std::string name)
{
    for (unsigned int i = 0; i < name.size(); ++i)
        name[i] = (char) std::tolower((unsigned char) name[i]);
    for (unsigned int i = 0; i < m_soundFiles.size(); ++i)
    {
        if (m_soundFiles[i]->m_name == name)
        {
            m_soundFiles[i]->addRef();
            return m_soundFiles[i];
        }
    }
    SoundFile* file = new SoundFile(name);
    if (file)
    {
        file->addRef();
        m_soundFiles.push_back(file);
        file->addRef();
    }
    return file;
}

// a world position and velocity into the listener frame; a first-person sound
// sits on the listener and does not move.
// BF2Audio.dll 0x100050F0.
void BfSoundEngine::toListenerSpace(Sound* sound, Vec3* position, Vec3* velocity)
{
    if (sound->getIs1PSound())
    {
        position->x = 0.0f; position->y = 0.0f; position->z = 0.0f;
        velocity->x = 0.0f; velocity->y = 0.0f; velocity->z = 0.0f;
        return;
    }
    Vec3 local = makeVec3(0.0f, 0.0f, 0.0f);
    sndmath::transformPoint(m_listenerMatrix, *position, local);
    *position = local;
    sndmath::transformVectorInPlace(m_listenerMatrix, *velocity);
}

// 0 up to the minimum distance, the maximum at and beyond the maximum distance,
// linear between; EAX 2+ uses its own distance pair and a maximum of 1.
// BF2Audio.dll 0x10004E70. Retail returns zero for unordered distance/minimum comparisons.
float BfSoundEngine::airAbsorption(float distance)
{
    float maximum, minDistance, maxDistance;
    if (getEaxVersion() < 2)
    {
        maximum     = g_airMax;
        minDistance = g_airMinDistance;
        maxDistance = g_airMaxDistance;
    }
    else
    {
        maximum     = 1.0f;
        minDistance = g_airEaxMinDistance;
        maxDistance = g_airEaxMaxDistance;
    }
    if (!bf2x87::greater(bf2x87::wide(distance), bf2x87::wide(minDistance)))
        return 0.0f;
    if (!bf2x87::greaterEqual(bf2x87::wide(distance), bf2x87::wide(maxDistance)))
        return maximum * (distance - minDistance) / (maxDistance - minDistance);
    return maximum;
}


// Private helpers - providers, files, voices


// Asks m_provider (the object, whether or not a device is open).
bool BfSoundEngine::refreshProviders()
{
    m_providerNames.clear();
    m_provider->getProviderNames(&m_providerNames);
    if (!m_providerNames.empty())
        return true;
    g_soundTrace->warning(sndFormat("No 3D sound providers are available."), kFile, 1590);
    return false;
}

// A one-character name '0'..'9' selects a row of the provider list by index.
// BF2Audio.dll 0x10005B70.
int BfSoundEngine::openProvider(const std::string& requested)
{
    std::string name(requested);
    if (name.size() == 1)
    {
        const int code = name[0] - '0';
        if (code >= 0 && code < (int) m_providerNames.size())
            name = m_providerNames[code];
    }
    const int err = m_provider->open(name);
    if (err)
    {
        g_soundTrace->warning(sndFormat("Failed to open 3d provider \"%s\"", name.c_str()), kFile, 1616);
        m_activeProvider = 0;
    }
    else
    {
        m_activeProvider = m_provider;
    }
    return err;
}

// BF2Audio.dll 0x10004C20. [INFERRED] Helper name; existing close sites stay in place.
void BfSoundEngine::closeProvider()
{
    if (m_activeProvider)
        m_activeProvider->close();
    m_activeProvider = 0;
}

// BF2Audio.dll 0x10004F00. [INFERRED] Helper name; existing trigger-removal sites stay in place.
void BfSoundEngine::clearTriggers()
{
    m_triggers.removeAll();
}

// the requested voice count (default 16, floor 2) plus "min-free-sources",
// capped one below what the provider counted.
// BF2Audio.dll 0x10004C60. Retail float-to-int conversion yields integer-indefinite on overflow/NaN.
void BfSoundEngine::updateVoiceLimit(int voices)
{
    int wanted = voices;
    if (voices)
    {
        if (voices < 2)
            wanted = 2;
    }
    else
    {
        wanted = 16;
    }
    // [CHOSEN, not recovered] Sound rework: a floor under the profile's count.
    if (soundmix::enabled() && m_activeProvider) {
        const float floor = soundmix::value(soundmix::MinVoices);
        const int capacity = m_activeProvider->getMaxVoices();
        if (std::isfinite(floor) && floor > wanted && capacity > wanted)
            wanted = floor < capacity ? static_cast<int>(floor) : capacity;
    }
    int limit = bf2x87::lowWord(static_cast<std::int64_t>(bf2x87::toIntTruncate(
        bf2x87::wideExact(g_soundProperties->get(SoundProperties::MinFreeSources)))) + wanted);
    if (m_activeProvider)
    {
        const int available = m_activeProvider->getMaxVoices() - 1;
        if (available < limit)
            limit = available;
    }
    m_maxVoices  = limit;
    g_maxSources = limit;
}

namespace {
// [CHOSEN, not recovered] Runs SoundFile::shape on every file and returns when all are done.
void shapeFiles(const std::vector<SoundFile*>& files)
{
    std::atomic<unsigned int> next(0);
    const auto work = [&files, &next]
    {
        for (unsigned int i = next++; i < files.size(); i = next++)
            files[i]->shape();
    };
    const std::size_t wanted = std::min<std::size_t>(
        files.size(), std::min<unsigned int>(std::thread::hardware_concurrency(), 8u));
    std::vector<std::thread> threads;
    try
    {
        while (threads.size() + 1 < wanted)                                 // this thread works too
            threads.push_back(std::thread(work));
    }
    catch (const std::system_error&)
    {
        // No thread left: the others, this one included, do the rest.
    }
    work();
    for (unsigned int i = 0; i < threads.size(); ++i)
        threads[i].join();
}
}

// Interactive mode loads nothing here - files load on use.
// BF2Audio.dll 0x10006DC0.
void BfSoundEngine::loadAllFiles()
{
    if (getInteractiveMode())
        return;
    std::sort(m_soundFiles.begin(), m_soundFiles.end(), soundFileNameLess);
    // [CHOSEN, not recovered] docs/loading.md: load(), with the sound rework's computations shared out
    // between threads, a group of files at a time.
    std::vector<SoundFile*> group;
    for (unsigned int i = 0; i < m_soundFiles.size(); ++i)
    {
        bool result;
        if (m_soundFiles[i]->read(&result))
            group.push_back(m_soundFiles[i]);
        if (group.size() < 128 && i + 1 < m_soundFiles.size())
            continue;
        shapeFiles(group);
        for (unsigned int n = 0; n < group.size(); ++n)
            group[n]->finish();
        group.clear();
    }
}

// BF2Audio.dll 0x10005840.
void BfSoundEngine::unloadFiles(bool unloadStatic, bool unloadStreams)
{
    for (unsigned int i = 0; i < m_soundFiles.size(); ++i)
        m_soundFiles[i]->unloadIfUnused(unloadStatic, unloadStreams);
}


// Private helpers - the scheduler's containers


void BfSoundEngine::pushDelayed(Sample* s)
{
    m_delayed.push_back(s);
    std::push_heap(m_delayed.begin(), m_delayed.end(), m_delayedCompare);
}

// every playing sample gives its voice back and goes to the delay heap for this
// frame; every waiting one goes there for the next.
// BF2Audio.dll 0x100069F0.
void BfSoundEngine::flushPending()
{
    stopNewSamples();
    while (!m_playing.empty())
    {
        Sample* s = m_playing.front();
        s->releaseSource();
        s->m_readyFrame = m_frame;
        m_playing.pop_front();
        pushDelayed(s);
    }
    while (!m_waiting.empty())
    {
        Sample* s = m_waiting.front();
        s->m_readyFrame = m_frame + 1;
        m_waiting.pop_front();
        pushDelayed(s);
    }
}

// BF2Audio.dll 0x10005F80.
void BfSoundEngine::stopNewSamples()
{
    for (unsigned int i = 0; i < m_newSamples.size(); ++i)
    {
        if (m_newSamples[i])
            delete m_newSamples[i];
    }
    std::vector<Sample*>().swap(m_newSamples);
}

// BF2Audio.dll 0x10005700. [INFERRED] Original helper owner; the receiver is the list.
void BfSoundEngine::clearList(std::list<Sample*>& l)
{
    for (std::list<Sample*>::iterator it = l.begin(); it != l.end(); ++it)
    {
        if (*it)
            delete *it;
    }
    l.clear();
}

// BF2Audio.dll 0x10005D30. [INFERRED] Original helper owner; the receiver is the vector.
void BfSoundEngine::clearDelayed()
{
    for (std::vector<Sample*>::iterator it = m_delayed.begin(); it != m_delayed.end(); ++it)
    {
        if (*it)
            delete *it;
    }
    std::vector<Sample*>().swap(m_delayed);
}

// the sample, if it is in this list, is asked to stop; true means "it was here".
// BF2Audio.dll 0x100058A0. [INFERRED] Original helper owner; the receiver is the list.
bool BfSoundEngine::stopInList(std::list<Sample*>& l, Sample* s, bool force)
{
    std::list<Sample*>::iterator it = l.begin();
    if (it == l.end())
        return false;
    while (*it != s)
    {
        ++it;
        if (it == l.end())
            return false;
    }
    if ((*it)->stop(force))
    {
        if (*it)
            delete *it;
        l.erase(it);
    }
    return true;
}

// BF2Audio.dll 0x10005910. [INFERRED] Original helper owner; the receiver is the list.
void BfSoundEngine::stopSoundInList(std::list<Sample*>& l, Sound* sound, bool force)
{
    for (std::list<Sample*>::iterator it = l.begin(); it != l.end(); )
    {
        Sample* s = *it;
        if (s->m_sound == sound && s->stop(force))
        {
            if (s)
                delete s;
            it = l.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

// BF2Audio.dll 0x10005980. [INFERRED] Original helper owner; the receiver is the list.
void BfSoundEngine::stopAllInList(std::list<Sample*>& l, bool force)
{
    for (std::list<Sample*>::iterator it = l.begin(); it != l.end(); )
    {
        if ((*it)->stop(force))
        {
            if (*it)
                delete *it;
            it = l.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

// the deferred non-forced stops, then the list's storage goes.
// BF2Audio.dll 0x100063D0.
void BfSoundEngine::processStopRequests()
{
    for (unsigned int i = 0; i < m_stopRequests.size(); ++i)
        stopSample(m_stopRequests[i], false);
    std::vector<Sample*>().swap(m_stopRequests);
}

// with "enable-culling" on, a looping 3D sound at least 5 m away and beyond its
// minimum distance is dropped when it is past its maximum distance or would play below 0.3 %.
// BF2Audio.dll 0x10004FA0. Retail keeps distance and attenuation intermediates in x87.
bool BfSoundEngine::shouldCull(Sound* sound, const Vec3* position)
{
    if (g_soundProperties->get(SoundProperties::EnableCulling) < 0.5f)
        return false;
    if (!sound->getTemplateImpl()->getIs3dSound())
        return false;
    if (!sound->getTemplateImpl()->getLoopCount())
        return false;
    Vec3 where;
    const Vec3* p = sound->computePosition(&where, position);
    const Vec3* listener = m_listenerPosition;
    const float dy = listener->y - p->y;
    const float dz = listener->z - p->z;
    const float dx = listener->x - p->x;
    const float distance = std::sqrt(dz * dz + dy * dy + dx * dx);
    if (distance < 5.0f)
        return false;
    // [CHOSEN, not recovered] Sound rework: some categories carry further.
    const float scale = sound->getTemplateImpl()->rangeScale();
    const float minDistance = sound->getTemplateImpl()->getMinDistance() * scale;
    if (distance <= minDistance)
        return false;
    if (sound->getTemplateImpl()->m_maxDistance * scale <= distance)
        return true;
    const float rolloff = sound->getTemplateImpl()->m_rolloff;
    return sound->computeVolume(0.0f, 0) / ((distance - minDistance) * rolloff / minDistance + 1.0f) < 0.003f;
}

// BF2Audio.dll 0x100051C0. [INFERRED] Helper name and placement in this translation unit.
int BfSoundEngine::cullingDelay(Sample* sample)
{
    Sound* sound = sample->m_sound;
    if (!sample->is3D())
        return 0;
    const Vec3* velocity = sound->getParentVelocity();
    const auto vx = bf2x87::sub(bf2x87::wide(m_listenerVelocity->x), bf2x87::wide(velocity->x));
    const auto vy = bf2x87::sub(bf2x87::wide(m_listenerVelocity->y), bf2x87::wide(velocity->y));
    const auto vz = bf2x87::sub(bf2x87::wide(m_listenerVelocity->z), bf2x87::wide(velocity->z));
    const float speed = bf2x87::store(bf2x87::squareRoot(bf2x87::add(
        bf2x87::add(bf2x87::mul(vz, vz), bf2x87::mul(vy, vy)), bf2x87::mul(vx, vx))));
    const float maximum = sound->getTemplateImpl()->m_maxDistance;
    Vec3 where;
    const Vec3* position = sample->getPosition(&where);
    const auto dx = bf2x87::sub(bf2x87::wide(m_listenerPosition->x), bf2x87::wide(position->x));
    const auto dy = bf2x87::sub(bf2x87::wide(m_listenerPosition->y), bf2x87::wide(position->y));
    const auto dz = bf2x87::sub(bf2x87::wide(m_listenerPosition->z), bf2x87::wide(position->z));
    const float outside = bf2x87::store(bf2x87::sub(bf2x87::squareRoot(bf2x87::add(
        bf2x87::add(bf2x87::mul(dz, dz), bf2x87::mul(dy, dy)), bf2x87::mul(dx, dx))),
        bf2x87::wide(maximum)));
    if (bf2x87::lessEqual(bf2x87::wide(outside), bf2x87::wide(0.0f)))
        return 0;
    if (bf2x87::less(bf2x87::wide(speed), bf2x87::wide(0.1f)))
        return 30;
    const double frames = bf2x87::storeDouble(bf2x87::div(
        bf2x87::mul(bf2x87::wide(outside), bf2x87::wide(30.0f)), bf2x87::wide(speed)));
    int delay = bf2x87::toIntTruncate(bf2x87::wideExact(std::floor(frames)));
    if (delay > 30)
        delay = 30;
    return delay <= 0 ? 0 : delay;
}

// a looping 3D sample beyond "distance-delay-threshold" metres starts late, by
// (distance - threshold) * "distance-delay-factor" / 343 m/s, in frames. The two envelope-row seeds
// are drawn here.
// BF2Audio.dll 0x10006880. Retail uses single-precision constants before passing a double to floor.
void BfSoundEngine::schedule(Sample* s)
{
    if (!s)
        return;
    int delay = 0;
    if (s->is3D())
    {
        if (s->m_sound->getLoopOverride() > 0)
        {
            const Vec3* listener = getListenerPosition();
            Vec3 where;
            const Vec3* p = s->getPosition(&where);
            const bf2x87::Real dx = bf2x87::sub(bf2x87::wide(p->x), bf2x87::wide(listener->x));
            const bf2x87::Real dy = bf2x87::sub(bf2x87::wide(p->y), bf2x87::wide(listener->y));
            const bf2x87::Real dz = bf2x87::sub(bf2x87::wide(p->z), bf2x87::wide(listener->z));
            const bf2x87::Real distance = bf2x87::squareRoot(bf2x87::add(
                bf2x87::add(bf2x87::mul(dz, dz), bf2x87::mul(dy, dy)), bf2x87::mul(dx, dx)));
            // [CHOSEN, not recovered] Sound rework: an explosion has its own threshold, at the true
            // speed of sound.
            const bool blast = soundmix::enabled(soundmix::ExplosionDelayThreshold)
                            && s->category() == soundmix::Explosion;
            const float threshold = blast ? soundmix::value(soundmix::ExplosionDelayThreshold)
                                          : g_soundProperties->get(SoundProperties::DistanceDelayThreshold);
            if (bf2x87::greater(distance, bf2x87::wide(threshold)))
            {
                const bf2x87::Real scaled = bf2x87::mul(
                    bf2x87::mul(bf2x87::sub(distance, bf2x87::wide(threshold)),
                        bf2x87::wide(blast ? 1.0f : g_soundProperties->get(SoundProperties::DistanceDelayFactor))),
                    bf2x87::wide(0.002915452f));
                const double frames = bf2x87::storeDouble(bf2x87::mul(scaled, bf2x87::wide(30.0f)));
                delay = bf2x87::toIntTruncate(bf2x87::wideExact(std::floor(frames)));
            }
        }
    }
    // [CHOSEN, not recovered] #21. Reuse the scheduled seed. Neither
    // extra random draws nor seeks past the authored attack are needed.
    const int r = bf2crt::rand();
    if (m_localActive && s->category() == soundmix::Ambience && !s->m_sound->getLoopOverride()) {
        SoundTemplate* t = s->m_sound->getTemplateImpl();
        const SoundFile* file = s->getSoundFile();
        const bool free = !t->m_zoneReferences && s->m_sound->getParent() == &g_nullSoundNode &&
                          !s->m_sound->m_pitchParam && !s->m_sound->m_volumeParam;
        if (file && file->m_loaded && ambience::timed(t->m_localRole, free, file->m_loopStart,
                file->m_loopEnd, file->m_numSamples, file->m_format.samplesPerSecond)) {
            s->m_naturalTiming = true;
            delay += (r >> 8) % 3;
        }
    }
    s->m_startFrame = bf2x87::lowWord(static_cast<std::int64_t>(m_frame) + delay);
    s->m_readyFrame = s->m_startFrame;
#if defined(_WIN64)
    traceSample(soundtrace::Scheduled, m_frame, s, delay);
#endif
    s->m_pitchSeed  = (unsigned char) r;
    s->m_ambienceSeed = s->m_pitchSeed; // Stable across loop wraps, no extra random draw.
    s->m_volumeSeed = (unsigned char) (r >> 8);
    pushDelayed(s);
}

// the 2D/3D balance property (the EAX one when EAX is up) into the two gains;
// the 3D gain is further scaled by the master volume under EAX.
// BF2Audio.dll 0x10004DA0. Retail doubles (1 - upper) without the intermediate addition of 1.
void BfSoundEngine::updateBalance()
{
    const float balance = getEaxVersion() <= 0
                        ? g_soundProperties->get(SoundProperties::Balance2d3dDefault)
                        : g_soundProperties->get(SoundProperties::Balance2d3dEax);
    float upper = balance;
    if (bf2x87::greaterEqual(bf2x87::wide(upper), bf2x87::wide(1.0f)))
        upper = 1.0f;
    if (!bf2x87::greaterEqual(bf2x87::wide(upper), bf2x87::wide(0.5f)))
        upper = 0.5f;
    const bf2x87::Real remainder = bf2x87::sub(bf2x87::wide(1.0f), bf2x87::wide(upper));
    m_gain2d = bf2x87::store(bf2x87::add(remainder, remainder));
    float lower = balance;
    if (bf2x87::greaterEqual(bf2x87::wide(lower), bf2x87::wide(0.5f)))
        lower = 0.5f;
    if (!bf2x87::greaterEqual(bf2x87::wide(lower), bf2x87::wide(0.0f)))
        lower = 0.0f;
    m_gain3d = lower + lower;
    if (getEaxVersion() > 0)
        m_gain3d = m_masterVolume * m_gain3d;
}

// the listener frame (side = up x facing) as a rigid matrix, inverted in place
// into the world-to-listener transform every sample uses; the listener's velocity goes through it
// and on to the provider, and the reverb block is refreshed.
// BF2Audio.dll 0x10005300.
void BfSoundEngine::updateListener()
{
    updateListenerFrame();
    if (m_activeProvider && m_reverb)
    {
        // [CHOSEN, not recovered] #16. Only the return of the map's preset is affected.
        // Outdoor reflections must never be treated as a ceiling by AmbientPlayer.
        float room = m_listenerReverb;
        const float away = 0.9f * soundmix::value(soundmix::HearingFar);     // docs/stun.md, "Who lies there"
        if (away > room) room = away;
        if (soundmix::enabled(soundmix::RoomResponse)) {
            const float outside = acoustics::unit(soundmix::value(soundmix::FacadeReturn));
            if (outside > room) room = outside;
            if (m_returnLevel >= 0.0f)
                room = acoustics::approach(m_returnLevel, room, 0.055f);
        }
        m_returnLevel = room;
        m_reverb->setRoomLevel(room);
        m_reverb->apply(m_activeProvider);
    }
}

// The matrix half of the body above, which a rendered frame runs alone.
// [CHOSEN, not recovered] Split for refreshPlacement.
void BfSoundEngine::updateListenerFrame()
{
    const Vec3& facing = *m_listenerFacing;
    const Vec3& up     = *m_listenerUp;
    Vec3 side;
    side.x = facing.z * up.y - facing.y * up.z;
    side.y = up.z * facing.x - facing.z * up.x;
    side.z = facing.y * up.x - up.y * facing.x;
    sndmath::setRows(m_listenerMatrix, side, up, facing, *m_listenerPosition);
    Mat4 world = m_listenerMatrix;
    sndmath::setInverseRigid(m_listenerMatrix, world);
    sndmath::transformVector(m_listenerMatrix, *m_listenerVelocity, m_listenerVelocityLocal);
    if (m_activeProvider)
    {
        m_activeProvider->setListenerVelocity(&m_listenerVelocityLocal);
    }
}

// Sound rework (docs/retail-fixes.md). Everything from here to writeSoundLog is
// [CHOSEN, not recovered].

void BfSoundEngine::refreshPlacement()
{
    updateListenerFrame();
    for (std::list<Sample*>::iterator it = m_playing.begin(); it != m_playing.end(); ++it)
        (*it)->refreshPlacement();
}

// The strongest blast, cannon or heavy gun at the listener sets how far the other sounds step back; they come back at
// a steady rate. Runs after new samples got their voices, so the step back starts with the blast.
void BfSoundEngine::updateMix()
{
    const float dt = (float) (m_frame - m_mixFrame) / (float) g_framesPerSecond;
    m_mixFrame = m_frame;
    const bool dynamic = soundmix::enabled(soundmix::MixDynamic) && soundmix::strength() > 0.0f;
    float strength = 0.0f;
    for (auto it = dynamic ? m_playing.begin() : m_playing.end(); it != m_playing.end(); ++it)
    {
        Sample* s = *it;
        const float most = soundmix::duck(s->category());
        const bool  loops = s->m_sound->getLoopOverride() == 0;
        if (most <= 0.0f || (loops && s->isStopped()))
            continue;
        SoundTemplate* t = s->m_sound->getTemplateImpl();
        Vec3 where;
        const Vec3* p = s->getPosition(&where);
        const float dx = m_listenerPosition->x - p->x;
        const float dy = m_listenerPosition->y - p->y;
        const float dz = m_listenerPosition->z - p->z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float reference = t->getMinDistance() * s->rangeScale();
        float heard = s->m_sound->computeVolume(0.0f, 0);
        if (s->is3D() && distance > reference && reference > 0.0f)
            heard /= (distance - reference) * t->m_rolloff / reference + 1.0f;
        if (s->is3D())
            heard *= s->layerGain(distance);
        const float age = (float) (m_frame - s->m_startFrame) / (float) g_framesPerSecond;
        const float fade = loops || age < 0.12f ? 1.0f : std::exp(-(age - 0.12f) / 0.3f);
        const float power = s->is3D() ? soundmix::power(t->getHalfVolumeDistance()) : 1.0f;
        const float exposure = soundmix::enabled(soundmix::AcousticCover) ? acoustics::duck(s->m_cover) : 1.0f;
        const float v = most * clamp01(clamp01(heard) * power * fade * 1.4f) * exposure;
        if (v > strength)
            strength = v;
    }
    // Even if explosions have no ducking, a cannon can still lower the mix.
    const float most = soundmix::duck(soundmix::Explosion);
    const float target = strength;
    const float release = soundmix::value(soundmix::MixRelease);
    const float back = release > 0.01f && most > 0.0f ? most / release * dt : m_mixDuck;
    m_mixDuck = dynamic && target < m_mixDuck - back ? m_mixDuck - back : target;
    if (soundmix::enabled(soundmix::ExplosionShock)) m_blast.release(dt);
    else m_blast = acoustics::Blast();
    g_soundProperties->set(soundmix::StatDuck,  m_mixDuck);
    g_soundProperties->set(soundmix::StatShock, m_blast.level);
    g_soundProperties->set(soundmix::StatShockPeak, m_blast.peak);
    g_soundProperties->set(soundmix::StatShockDistance, m_blast.distance);
    g_soundProperties->set(soundmix::StatCover, m_blast.cover);
    if ((float) m_playing.size() > soundmix::value(soundmix::StatPeakVoices))
        g_soundProperties->set(soundmix::StatPeakVoices, (float) m_playing.size());
}

// A blast within about one and a half times its full-volume distance dulls the hearing.
void BfSoundEngine::noteExplosion(Sample* s)
{
    if (!s->is3D() || s->category() != soundmix::Explosion || !soundmix::enabled(soundmix::ExplosionShock))
        return;
    SoundTemplate* t = s->m_sound->getTemplateImpl();
    Vec3 where;
    const Vec3* p = s->getPosition(&where);
    const float dx = m_listenerPosition->x - p->x;
    const float dy = m_listenerPosition->y - p->y;
    const float dz = m_listenerPosition->z - p->z;
    float reach = t->getMinDistance() * s->rangeScale() * 1.5f * soundmix::power(t->getHalfVolumeDistance());
    if (reach > 45.0f)
        reach = 45.0f;                  // some effects give their full volume to 450 m
    if (reach <= 0.0f)
        return;
    // [CHOSEN, not recovered] #16. The voice has started and sampled obstruction once.
    const float cover = soundmix::enabled(soundmix::AcousticCover) ? s->m_cover : 0.0f;
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float shock = clamp01((1.0f - distance / reach)
                                * soundmix::value(soundmix::ExplosionShock)) * acoustics::shock(cover);
    if (!m_blast.raise(shock, distance, cover)) return;
#if defined(_WIN64)
    // [CHOSEN, not recovered] #1, #16. Report each raise while the source is alive.
    if (soundtrace::channel()) {
        const SoundFile* file = s->getSoundFile();
        soundtrace::emit(soundtrace::ShockRaise, m_frame, s->m_sound->getTemplate(), s, s->m_index,
                         file ? file->m_name.c_str() : nullptr, -1, distance, shock, -1, -1, -1, cover);
    }
#endif
}

// Too many finite plays of one file: the weakest goes. True when that is `s` itself.
bool BfSoundEngine::limitInstances(Sample* s)
{
    const int most = soundmix::enabled() ? soundmix::maxInstances(s->category()) : 0;
    if (most <= 0)
        return false;
    const SoundFile* file = s->getSoundFile();
    int n = 0;
    std::list<Sample*>::iterator weakest = m_playing.end();
    for (std::list<Sample*>::iterator it = m_playing.begin(); it != m_playing.end(); ++it)
    {
        if ((*it)->getSoundFile() != file || (*it)->m_sound->getLoopOverride() <= 0)
            continue;
        ++n;
        if (weakest == m_playing.end() || (*it)->m_priority < (*weakest)->m_priority)
            weakest = it;
    }
    if (n < most)
        return false;
    soundmix::count(soundmix::StatLimited);
    if ((*weakest)->m_priority >= s->m_priority)
        return true;
    OBF2_SAMPLE_EVENT(Limited, *weakest);
    delete *weakest;
    m_playing.erase(weakest);
    return false;
}

// BF2_SOUND_LOG=1 in the environment: one line every two seconds in SoundMix.log, in the game's
// working directory.
void BfSoundEngine::writeSoundLog()
{
    static const bool wanted = std::getenv("BF2_SOUND_LOG") != 0;
    if (!wanted || m_frame - m_logFrame < 60)
        return;
    static std::FILE* log = std::fopen("SoundMix.log", "w");
    m_logFrame = m_frame;
    if (!log)
        return;
    std::fprintf(log, "t=%d voices=%d/%d peak=%d waiting=%d stolen=%d cut=%d resumed=%d late=%d limited=%d "
                 "duck=%.1f shock=%.2f shotloops=%d plainloops=%d eax=%d layered=%d\n",
                 m_frame / g_framesPerSecond, (int) m_playing.size(), m_maxVoices,
                 (int) soundmix::value(soundmix::StatPeakVoices), (int) m_waiting.size(),
                 (int) soundmix::value(soundmix::StatStolen), (int) soundmix::value(soundmix::StatCut),
                 (int) soundmix::value(soundmix::StatResumed),
                 (int) soundmix::value(soundmix::StatLate), (int) soundmix::value(soundmix::StatLimited),
                 m_mixDuck, m_blast.level, m_shotLoops, m_plainLoops, getEaxVersion(),
                 (int) soundmix::value(soundmix::StatLayered));
    // Who holds the voices: category playing/waiting, the silent ones of each after a colon.
    int playing[soundmix::CategoryCount] = {}, waiting[soundmix::CategoryCount] = {};
    int faint[soundmix::CategoryCount] = {};
    for (std::list<Sample*>::const_iterator it = m_playing.begin(); it != m_playing.end(); ++it)
    {
        if ((*it)->hasNoSound())
            continue;
        ++playing[(*it)->category()];
        if ((*it)->m_priority < 0.01f)
            ++faint[(*it)->category()];
    }
    for (std::list<Sample*>::const_iterator it = m_waiting.begin(); it != m_waiting.end(); ++it)
        if (!(*it)->hasNoSound())
            ++waiting[(*it)->category()];
    std::fprintf(log, "   ");
    for (int i = 0; i < soundmix::CategoryCount; ++i)
        if (playing[i] || waiting[i])
            std::fprintf(log, " %s=%d/%d:%d", soundmix::categoryName(i), playing[i], waiting[i], faint[i]);
    std::fprintf(log, "\n");
    std::fflush(log);
}

// BF2Audio.dll 0x10005630.
void BfSoundEngine::updateStats()
{
    m_stats.providerInfo         = m_activeProvider ? m_activeProvider->getInfo() : "";
    m_stats.playing              = (int) m_playing.size();
    m_stats.waiting              = (int) m_waiting.size();
    m_stats.delayed              = (int) m_delayed.size();
    m_stats.loadedSampleBytes    = g_loadedSampleBytes;
    m_stats.streamedBytes        = g_streamedBytes;
    m_stats.streamingBufferBytes = g_streamingBufferBytes;
    m_stats.alBuffers            = g_alBufferCount;
    m_stats.streamingBuffers     = g_streamingBufferCount;
    m_stats.loadedFiles          = g_loadedFileCount;
    m_stats.sounds               = g_soundCount;
    m_stats.samples              = g_sampleCount;
    m_stats.sources              = g_sourceCount;
    m_stats.maxVoices            = m_maxVoices;
}

// finished samples leave; ready delayed samples enter the waiting list; the
// waiting list is aged, prioritised and sorted, the playing list re-prioritised and sorted, and
// waiting samples take voices - stealing from the lowest-priority playing sample while it is beaten
// (a tie goes to the later start); then every playing sample advances.
// BF2Audio.dll 0x10007140. Retail unordered priority comparisons do not steal a voice.
void BfSoundEngine::updateSamples(int steps)
{
    for (std::list<Sample*>::iterator it = m_playing.begin(); it != m_playing.end(); )
    {
        if ((*it)->getState() == 2)
        {
            if (*it)
                delete *it;
            it = m_playing.erase(it);
        }
        else
        {
            ++it;
        }
    }
    while (!m_delayed.empty() && !(m_delayed.front()->m_readyFrame > m_frame))
        startDelayed();
    if (!m_waiting.empty())
    {
        dropStale(m_waiting);
        computePriorities(m_waiting);
        m_waiting.sort(SamplePriorityOrder());
        computePriorities(m_playing);
        m_playing.sort(SamplePriorityOrder());
        // [CHOSEN, not recovered] #16. Only a failed request for this
        // particular sample justifies a displacement. The next one may have
        // expired, be limited by its file, or fit in a newly freed source.
        const bool rework = soundmix::enabled();
        bool full = false;
        while (!m_waiting.empty())
        {
            if (!full && startWaiting())
                continue;
            if (m_playing.empty())
                break;
            Sample* want = m_waiting.front();
            Sample* have = m_playing.back();
            if (rework && want->m_priority < 0.01f)
                break;
            if (want->m_priority == have->m_priority)
            {
                if (want->m_startFrame <= have->m_startFrame)
                    break;
            }
            else if (!bf2x87::greater(bf2x87::wide(want->m_priority),
                         bf2x87::wide(rework && have->m_priority > 0.0f
                                      ? have->m_priority * 1.15f : have->m_priority)))
                break;
            stealVoice();
            if (!startWaiting() && rework)
                break; // an unavailable device must not drain the playing list
            full = !rework; // retail assumes all subsequent starts need a victim
        }
    }
    updateMix();                                    // [CHOSEN, not recovered]
    for (std::list<Sample*>::iterator it = m_playing.begin(); it != m_playing.end(); ++it)
        (*it)->update(steps);
}

// the earliest delayed sample leaves the heap - deleted if its Sound let go, its
// file index went out of range or its time already ran out; otherwise it takes (or already holds)
// one of its Sound's two retrigger slots and joins the waiting list.
// BF2Audio.dll 0x10006430.
void BfSoundEngine::startDelayed()
{
    Sample* s = m_delayed.front();
    std::pop_heap(m_delayed.begin(), m_delayed.end(), m_delayedCompare);
    m_delayed.pop_back();
    if (s->hasNoSound())
    {
        if (s)
            delete s;
        return;
    }
    if (!(s->m_index < s->m_sound->getTemplateImpl()->getSampleCount()))
    {
        OBF2_SAMPLE_EVENT(SlotExpired, s);
        delete s;
        return;
    }
    if (m_frame - s->m_startFrame < s->getLengthFrames())
    {
        if (s->m_pending)
        {
            m_waiting.push_front(s);
            return;
        }
        if (s->m_sound->attachSample(s))
        {
            s->m_pending = true;
            m_waiting.push_front(s);
            return;
        }
        OBF2_SAMPLE_EVENT(Cancelled, s);
    }
    else OBF2_SAMPLE_EVENT(Expired, s);
    delete s;
}

// the head of the waiting list tries to start. Where in its file it starts
// depends on how late it is: fresh (up to 10 frames) from the top; later, from the loop block
// (once, or with one loop left when several were asked); stopped, or past a one-loop play with no
// outro buffer, from the loop end. Past its whole length it is dropped. `false` only when the
// provider had no voice (the sample returns to the front of the list).
// BF2Audio.dll 0x10005D80. Retail reuses its second isStopped result and retains x87 intermediates.
bool BfSoundEngine::startWaiting()
{
    Sample* s = m_waiting.front();
    m_waiting.pop_front();
    const int scheduled = s->m_startFrame;
    SoundFile* file = s->getSoundFile();
    unsigned int loops = (unsigned int) s->m_sound->getLoopOverride();
    if (!s->m_started)
    {
        // [CHOSEN, not recovered] Sound rework: a world sound that could not start on time is
        // dropped sooner than retail's two seconds.
        const bool strict = loops && s->is3D() && soundmix::enabled(soundmix::LateSoundLimit);
        const int  latest = strict ? (int) (soundmix::value(soundmix::LateSoundLimit) * g_framesPerSecond) : 60;
        if (m_frame - s->m_startFrame > latest && loops)
        {
            soundmix::count(soundmix::StatLate);
            OBF2_SAMPLE_EVENT(Late, s);
            delete s;
            return true;
        }
        s->m_startFrame = m_frame;
    }
    const unsigned int elapsed = (unsigned int) (m_frame - s->m_startFrame);
    unsigned int length = (unsigned int) s->getLengthFrames();
    if (s->isStopped() && !loops)
    {
        const double remaining = (double) s->m_sound->computePitch(0.0f, 0)
                               * (double) (file->m_numSamples - file->m_loopStart);
        length = (unsigned int) (int) (remaining * (30.0 / (double) (unsigned int) file->m_format.samplesPerSecond));
    }
    int start;
    if (elapsed < length)
    {
        const bool stopped = s->isStopped(); // 0x10005E89, reused through 0x10005EB6.
        if (!stopped && elapsed <= 10)
        {
            start = 0;
        }
        else if (!stopped && !loops)
        {
            start = file->m_loopStart;
        }
        else if (!stopped && loops > 1)
        {
            start = file->m_loopStart;
            loops = 1;
        }
        else
        {
            start = file->m_loopEnd;
        }
    }
    else
    {
        start = file->m_numSamples;
    }
    if (start == file->m_loopEnd && loops == 1 && !file->m_bufferOutro)
        start = file->m_loopStart;
    // [CHOSEN, not recovered] Sound rework: a one-shot that lost its voice goes on where it would be
    // by now; retail starts it again from the top.
    const bool resumed = s->m_started && loops == 1 && !s->isStopped()
                      && soundmix::enabled(soundmix::ResumeCutSounds);
    if (resumed)
    {
        const double rate = (double) (unsigned int) file->m_format.samplesPerSecond;
        const double at   = elapsed / 30.0 * rate * (double) s->m_sound->computePitch(0.0f, s->m_pitchSeed);
        if (at + rate * 0.2 >= (double) file->m_numSamples)
        {
            OBF2_SAMPLE_EVENT(Expired, s);
            delete s;
            return true;
        }
        start = 0;
        s->m_resumeAt = (int) at;
    }
    // [CHOSEN, not recovered] Sounds timed on an approach: the first start may lie inside the file.
    const bool skipping = !s->m_started && s->m_skip > 0.0f && loops == 1;
    if (skipping)
    {
        const double at = s->m_skip * (double) (unsigned int) file->m_format.samplesPerSecond;
        if (at >= (double) file->m_numSamples)
        {
            OBF2_SAMPLE_EVENT(Expired, s);
            delete s;
            return true;
        }
        start = 0;
        s->m_resumeAt = (int) at;
    }
    if (start == file->m_numSamples)
    {
        OBF2_SAMPLE_EVENT(Expired, s);
        delete s;
        return true;
    }
    if (!s->m_started && loops && s->is3D() && limitInstances(s))
    {
        OBF2_SAMPLE_EVENT(Limited, s);
        delete s;
        return true;
    }
    const int result = s->start(start, (int) loops);
    if (result == 0)
    {
        OBF2_SAMPLE_EVENT(Voice, s);
        if (resumed)
            soundmix::count(soundmix::StatResumed);
        if (!s->m_started)
            noteExplosion(s);
        if (skipping)
            s->m_startFrame -= (int) (s->m_skip * g_framesPerSecond);
        m_playing.push_front(s);
        s->m_started = true;
        return true;
    }
    if (result == 1)
    {
        // [CHOSEN, not recovered] #16. A failed attempt must not reset
        // the first-start deadline or give a tie to a stale request.
        if (!s->m_started && soundmix::enabled())
            s->m_startFrame = scheduled;
        OBF2_SAMPLE_EVENT(NoVoice, s);
        m_waiting.push_front(s);
        return false;
    }
    OBF2_SAMPLE_EVENT(Empty, s);
    delete s;
    return true;
}

// the lowest-priority playing sample gives its voice up; with 15 frames or more
// left it is re-queued five frames out, otherwise it is dropped.
// BF2Audio.dll 0x10006BA0.
void BfSoundEngine::stealVoice()
{
    Sample* victim = m_playing.back();
    m_playing.pop_back();
    OBF2_SAMPLE_EVENT(Stolen, victim);
    victim->releaseSource();
    soundmix::count(soundmix::StatStolen);              // [CHOSEN, not recovered]
    if (victim->m_priority > 0.02f)
        soundmix::count(soundmix::StatCut);             // loud enough to be missed
    const int age = m_frame - victim->m_startFrame;
    if (age + 15 >= victim->getLengthFrames())
    {
        delete victim;
        return;
    }
    victim->m_readyFrame = m_frame + (soundmix::enabled() ? 15 : 5);    // [CHOSEN] retail 5
    pushDelayed(victim);
}

// samples whose whole length has already passed are dropped from a list.
// BF2Audio.dll 0x10005C50.
void BfSoundEngine::dropStale(std::list<Sample*>& l)
{
    for (std::list<Sample*>::iterator it = l.begin(); it != l.end(); )
    {
        Sample* s = *it;
        if (m_frame - s->m_startFrame < s->getLengthFrames())
        {
            ++it;
        }
        else
        {
            OBF2_SAMPLE_EVENT(Expired, s);
            delete s;
            it = l.erase(it);
        }
    }
}

// a 3D sample's priority is its volume attenuated by distance (minus one past
// the maximum distance); a 2D sample's is 2.
// BF2Audio.dll 0x10005510. Retail rounds the computed priority only at its final store.
void BfSoundEngine::computePriorities(std::list<Sample*>& l)
{
    for (std::list<Sample*>::iterator it = l.begin(); it != l.end(); ++it)
    {
        Sample* s = *it;
        float priority = 2.0f;
        if (s->is3D())
        {
            Vec3 where;
            const Vec3* p = s->getPosition(&where);
            const Vec3* listener = m_listenerPosition;
            const float dx = listener->x - p->x;
            const float dy = listener->y - p->y;
            const float dz = listener->z - p->z;
            const float distance    = std::sqrt(dz * dz + dy * dy + dx * dx);
            const float scale       = s->rangeScale();      // [CHOSEN, not recovered] 1 in retail
            const float minDistance = s->m_sound->getTemplateImpl()->getMinDistance() * scale;
            const float maxDistance = s->m_sound->getTemplateImpl()->m_maxDistance * scale;
            const float rolloff     = s->m_sound->getTemplateImpl()->m_rolloff;
            priority = s->m_sound->computeVolume(0.0f, 0);
            if (soundmix::enabled())                        // [CHOSEN, not recovered]
            {
                priority *= soundmix::priority(s->category()) * s->layerGain(distance);
                // The tail of a one-shot gives way before a new one does.
                if (s->m_started && s->m_sound->getLoopOverride() > 0)
                {
                    const float done = (float) (m_frame - s->m_startFrame) / (float) (s->getLengthFrames() + 1);
                    priority *= 1.0f - 0.6f * clamp01(done);
                }
            }
            if (distance > minDistance)
            {
                priority = priority / ((distance - minDistance) * rolloff / minDistance + 1.0f);
                if (distance >= maxDistance)
                    priority = priority - 1.0f;
            }
        }
        s->m_priority = priority;
    }
}


// The exports


// The four singletons are made on the first call, in this order.
extern "C" ISoundEngine* getSoundEngine()
{
    if (!g_soundEngineInstance)
    {
        g_nullSound          = new NullSound;
        g_nullSoundTemplate  = new NullSoundTemplate;
        g_soundProperties    = new SoundProperties;
        g_soundEngineInstance = new BfSoundEngine;
    }
    return g_soundEngineInstance;
}

// The engine goes through its virtual destructor (slot 54); the null pair is
// freed without one (they have none) and left dangling, as shipped.
extern "C" void shutdownSoundEngine()
{
    if (g_soundEngineInstance)
    {
        delete g_soundEngineInstance;
        if (g_soundProperties)
            delete g_soundProperties;
        delete static_cast<NullSound*>(g_nullSound);
        delete static_cast<NullSoundTemplate*>(g_nullSoundTemplate);
    }
    g_soundEngineInstance = 0;
    g_soundProperties     = 0;
}

} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_BF2AUDIO
