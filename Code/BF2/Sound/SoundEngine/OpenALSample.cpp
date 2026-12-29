// OpenAL sample playback.

// [PLATFORM] Uses upstream libvorbis, which parses headers on each stream start.
// The retail decoder caches shared codebooks through a patched API; that cache is not reproduced here.


// BF2Audio.dll only. Without BF2_IMAGE_BF2AUDIO this file compiles to nothing: the recursive
// sweeps that build BF2.exe and bf2_w32ded.exe (CMake's bf2_client_objects glob, build.cmd's
// all-TU census) must not carry the DLL's engine: its DllMain, its two exports and its own null
// Sound/SoundTemplate pair would collide with the host's, which loads this image at run time.
// Same convention as
// Code/BF2/RendDX9/BF2Render.cpp's BF2_IMAGE_RENDDX9 guard. Build with Code\Build\bf2audio.cmd.
#if defined(BF2_IMAGE_BF2AUDIO)
#include "OpenALSample.h"
#include "Acoustics.h"
#include "Sound.h"
#include "SoundFile.h"
#include "BfSoundEngine.h"
#include "OpenALProvider.h"
#include "SoundMix.h"
#include "../../Platform/MsvcRand.h"
#include "SoundEvaluator.h"
#include "SoundTrace.h"
#include "SoundEngineMath.h"
#include "../../Platform/X87Compat.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <climits>
#include <cstring>
#if !defined(_WIN32)
#include <cstdio>
#include <cstdlib>
#endif

#include <vorbis/vorbisfile.h>
#include "../../../Instrumentation/SoundTrace.h"

namespace dice {
namespace hfe {

namespace {
#if !defined(_WIN32)
// [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: macos-weapon-sound-validated]
// BF2_SOUND_TRACE=1 (or a substring of the sound file name, e.g. "fire"): one stderr line per
// voice start / stop and a few gain/pitch samples per voice. Read-only: no OpenAL state changes.
const char* soundTraceFilter()
{
    static const char* filter = std::getenv("BF2_SOUND_TRACE");
    return filter;
}
bool soundTraceWants(const SoundFile* file)
{
    const char* f = soundTraceFilter();
    if (!f || !*f)
        return false;
    if (!std::strcmp(f, "1"))
        return true;
    return file && file->m_name.find(f) != std::string::npos;
}
#endif
} // namespace


namespace {
const char* const kFile = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Sound\\SoundEngine\\OpenALSample.cpp";

// Process-wide streaming-buffer, source, and loop-info pools.
std::list<ALuint> s_streamingBufferPool;
std::list<ALuint> s_sourcePool;
std::list<void*>  s_loopInfoCache;

// ds:the one 8,192-byte decode buffer every StreamingSample streams through.
char s_streamBuffer[0x2000];
}

int g_streamingBufferBytes = 0;     // ds:10048DC8
int g_streamingBufferCount = 0;     // ds:10048DCC
int g_sourceCount          = 0;     // ds:10048DD0
int g_maxSources           = 0;     // ds:10048DD4

// BF2Audio.dll 0x100156F0. [INFERRED] Name.
void setMaxSources(int count)
{
    g_maxSources = count;
}

// BF2Audio.dll 0x100126E0.
int linearToMillibel(float gain)
{
    if (bf2x87::lessEqual(bf2x87::wide(gain), bf2x87::wide(0.0001f)))
        return -10000;
    // 0x10012708 tests C0: less or unordered reaches the logarithm and FISTP.
    if (!bf2x87::greaterEqual(bf2x87::wide(gain), bf2x87::wide(0.9999f)))
        return bf2x87::toIntTruncate(bf2x87::wideExact(std::log(gain) * 868.58331f));
    return 0;
}

// Pools

// With "use-source-pool" off the pool is bypassed and a source is generated on
// demand up to the voice limit. With it on, the first call pre-generates "min-free-sources"
// sources (capped by the limit) into the pool, and a pooled source is handed out while more than
// that many are idle; otherwise a fresh one is generated, again up to the limit.
ALuint acquireSource()
{
    unsigned int limit;
    if (g_soundProperties->get(SoundProperties::UseSourcePool) < 0.5f)
    {
        limit = (unsigned int) g_maxSources;
    }
    else
    {
        const unsigned int minFree = (unsigned int) (int) g_soundProperties->get(SoundProperties::MinFreeSources);
        if (g_sourceCount == 0)
        {
            for (unsigned int i = 0; ; ++i)
            {
                unsigned int cap = (unsigned int) g_maxSources;
                if (cap >= minFree)
                    cap = minFree;
                if (i >= cap)
                    break;
                ALuint s = 0;
                al_GenSources(1, &s);
                if (s)
                {
                    ++g_sourceCount;
                    releaseSourceToPool(s);
                }
            }
        }
        limit = (unsigned int) g_maxSources;
        if ((unsigned int) s_sourcePool.size() > minFree)
        {
            ALuint s = s_sourcePool.front();
            s_sourcePool.pop_front();
            return s;
        }
    }
    ALuint s = 0;
    if ((unsigned int) g_sourceCount < limit)
    {
        al_GenSources(1, &s);
        if (s)
            ++g_sourceCount;
    }
    return s;
}

// Rewind, detach the buffer, park it; and with the pool switched off, delete
// everything parked right away.
void releaseSourceToPool(ALuint source)
{
    if (source)
    {
        al_SourceRewind(source);
        al_Sourcei(source, AL_BUFFER, 0);
        // [CHOSEN, not recovered] #16. A lower budget never interrupts
        // live sounds. Retire excess sources as their owners finish.
        if (g_maxSources > 0 && g_sourceCount > g_maxSources)
        {
            al_DeleteSources(1, &source);
            checkOpenALError("OpenALSample::releaseSourceToPool");
            --g_sourceCount;
            return;
        }
        s_sourcePool.push_back(source);
        if (g_soundProperties->get(SoundProperties::UseSourcePool) < 0.5f)
            purgeSourcePool();
    }
}

void purgeSourcePool()
{
    for (std::list<ALuint>::iterator it = s_sourcePool.begin(); it != s_sourcePool.end(); ++it)
    {
        ALuint s = *it;
        al_DeleteSources(1, &s);
        checkOpenALError("OpenALSample::purgeSourcePool");
        --g_sourceCount;
    }
    s_sourcePool.clear();
}

ALuint allocateStreamingBuffer()
{
    if (!s_streamingBufferPool.empty())
    {
        ALuint b = s_streamingBufferPool.front();
        s_streamingBufferPool.pop_front();
        return b;
    }
    ALuint b = 0;
    genBuffersAccessible(1, &b);
    checkOpenALError("StreamingSample::allocateStreamingBuffer");
    ++g_streamingBufferCount;
    g_streamingBufferBytes += 0x2000;
    return b;
}

void purgeStreamingBufferPool()
{
    for (std::list<ALuint>::iterator it = s_streamingBufferPool.begin(); it != s_streamingBufferPool.end(); ++it)
    {
        ALuint b = *it;
        al_DeleteBuffers(1, &b);
        checkOpenALError("StreamingSample::purgeStreamingBufferPool");
        --g_streamingBufferCount;
        g_streamingBufferBytes -= 0x2000;
    }
    s_streamingBufferPool.clear();
}

// BF2Audio.dll 0x10013D90. [INFERRED] Name.
void releaseStreamingBufferToPool(ALuint buffer)
{
    s_streamingBufferPool.push_front(buffer);
}

// See the header block: nothing is ever added in this tree.
// BF2Audio.dll 0x100138E0.
void purgeLoopInfoCache()
{
    s_loopInfoCache.clear();
}

// The streaming helpers

// "StreamingHelper::bufferData". Decode one chunk (8 KB stereo, 4 KB mono,
// halved below 25 kHz and quartered below 12 kHz), looping back to the start when the stream ends
// and a loop is left; upload it to `alBuffer`. False when nothing was decoded or the file failed.
bool bufferData(OggVorbis_File* vf, SoundFile* file, char* buffer, int* loopsLeft, ALuint alBuffer, bool report,
                int* frame)
{
    int chunk = file->m_format.channels != 2 ? 4096 : 0x2000;
    const unsigned int rate = (unsigned int) file->m_format.samplesPerSecond;
    if (rate < 12000)
        chunk /= 4;
    else if (rate < 25000)
        chunk /= 2;
    if (chunk <= 0)
        return false;
    int got = 0;
    int bitstream = 0;
    for (;;)
    {
        const long r = frame ? file->readPcm(buffer + got, chunk - got, frame)
                             : ov_read(vf, buffer + got, chunk - got, 0, 2, 1, &bitstream);
        if (r > 0)
        {
            got += (int) r;
        }
        else if (r == 0)
        {
            if (--*loopsLeft <= 0)
                break;
            if (frame)
                *frame = 0;
            else
                ov_pcm_seek(vf, 0);
        }
        else
        {
            if (!report)
                return false;
            g_soundTrace->warning(sndFormat("Failed to read from ogg file %s. Error: %s",
                                          file->m_name.c_str(), ovErrorString((int) r)), kFile, 924);
            return false;
        }
        if (got >= chunk)
            break;
    }
    if (!got)
        return false;
    al_BufferData(alBuffer, file->m_format.channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16,
                  buffer, got, (ALsizei) rate);
    if (report)
        return checkOpenALError("StreamingHelper::bufferData");
    return true;
}

// "SoundFileOgg::updateSourceBuffers". Either queue one new buffer (the first
// four starts) or recycle up to two processed ones; then, if the source ran dry and stopped while
// buffers are queued, restart it. Answers whether a NEW buffer was queued.
bool updateSourceBuffers(OggVorbis_File* vf, SoundFile* file, char* buffer, int* loopsLeft,
                         ALuint source, ALuint newBuffer, bool report, int* frame)
{
    if (*loopsLeft <= 0)
        return false;
    bool queuedNew = false;
    ALuint b = 0;
    if (newBuffer)
    {
        b = newBuffer;
        queuedNew = true;
        if (bufferData(vf, file, buffer, loopsLeft, newBuffer, report, frame))
        {
            al_SourceQueueBuffers(source, 1, &b);
            if (report)
                checkOpenALError("SoundFileOgg::updateSourceBuffers::queue new");
        }
    }
    else
    {
        ALint processed = 0;
        al_GetSourcei(source, AL_BUFFERS_PROCESSED, &processed);
        int n = processed > 2 ? 2 : processed;
        while (n > 0)
        {
            --n;
            al_SourceUnqueueBuffers(source, 1, &b);
            if (report)
                checkOpenALError("SoundFileOgg::updateSourceBuffers::unqueue");
            if (!bufferData(vf, file, buffer, loopsLeft, b, report, frame))
                break;
            al_SourceQueueBuffers(source, 1, &b);
            if (report)
                checkOpenALError("SoundFileOgg::updateSourceBuffers::queue");
        }
    }
    ALint queued = 0;
    al_GetSourcei(source, AL_BUFFERS_QUEUED, &queued);
    ALint state = 0;
    al_GetSourcei(source, AL_SOURCE_STATE, &state);
    if (queued > 0 && state == AL_STOPPED)
    {
        al_SourcePlay(source);
        if (report)
            checkOpenALError("SoundFileOgg::updateSourceBuffers::restart");
    }
    return queuedNew;
}

namespace {
// Callbacks for SoundFile::MemoryFile storage.
size_t memRead(void* dst, size_t size, size_t count, void* source)
{
    SoundFile::MemoryFile* m = (SoundFile::MemoryFile*) source;
    unsigned int bytes = (unsigned int) (size * count);
    if (m->position >= m->size)
        return 0;
    if ((int) (m->position + bytes) >= m->size)
        bytes = m->size - m->position;
    std::memcpy(dst, m->data + m->position, bytes);
    m->position += bytes;
    return bytes;
}
int memSeek(void* source, ogg_int64_t offset, int whence)
{
    SoundFile::MemoryFile* m = (SoundFile::MemoryFile*) source;
    const int off = (int) offset;
    switch (whence)
    {
    case 0:  if (m->size < off) return -1; m->position = off; return 0;
    case 1:  if (m->size < m->position + off) return -1; m->position += off; return 0;
    case 2:  m->position = m->size - off; return 0;
    default: return 0;
    }
}
int memClose(void* source) { ((SoundFile::MemoryFile*) source)->position = 0; return 0; }
long memTell(void* source)  { return ((SoundFile::MemoryFile*) source)->position; }
}

// Open the decoder on the first call (the SoundFile's in-memory copy is the
// data source), seek on later ones, decode the first chunk into `alBuffer` and queue it.
bool streamStart(OggVorbis_File** vfHolder, SoundFile* file, char* buffer, int* loopsLeft,
                 int seekSample, ALuint source, ALuint alBuffer, bool report)
{
    bool opened = false;
    if (!*vfHolder)
    {
        opened = true;
        SoundFile::MemoryFile* m = file->createMemoryFile();
        *vfHolder = &m->vf;
        ov_callbacks callbacks = { memRead, memSeek, memClose, memTell };
        const int err = ov_open_callbacks(m, &m->vf, 0, 0, callbacks);
        if (err)
        {
            if (report)
                g_soundTrace->error(sndFormat("ov_open_callbacks failed (%d)", err), kFile, 761);
            return false;
        }
        // (retail: `if (report && !file->m_oggLoopInfo) vf->loopInfo = findOrCreateLoopInfo(file, vf)` -
        // the codebook/seek-table cache handed to its patched libvorbis; see the header block.)
    }
    al_Sourcei(source, AL_LOOPING, 0);
    // [CHOSEN, not recovered] A first start inside the file, which retail never asks for.
    if ((!opened && seekSample != -1) || (seekSample > 0 && seekSample < file->m_loopEnd))
        ov_pcm_seek(*vfHolder, seekSample);
    if (!bufferData(*vfHolder, file, buffer, loopsLeft, alBuffer, report))
        return false;
    al_SourceQueueBuffers(source, 1, &alBuffer);
    if (report)
        checkOpenALError("StreamingSample::startBuffers");
    return true;
}

// OpenALSample

// The EAX block's defaults are Creative's (occlusion LF ratio 0.25, room ratio
// 1.5, direct ratio 1, exclusion LF ratio 1, air absorption 1, flags directhf|room|roomhf auto).
OpenALSample::OpenALSample(const Vec3* position)
    : m_streaming(false), m_source(0), m_stopped(false), m_obstruction(0.0f), m_subSource(0),
      m_eaxKnown(false)
{
    if (position)
        m_position = *position;
    else
    {
        m_position.x = 0.0f; m_position.y = 0.0f; m_position.z = 0.0f;
    }
    m_eax.lDirect = 0;               m_eax.lDirectHF = 0;              m_eax.lRoom = 0;
    m_eax.lRoomHF = 0;               m_eax.lObstruction = 0;           m_eax.flObstructionLFRatio = 0.0f;
    m_eax.lOcclusion = 0;            m_eax.flOcclusionLFRatio = 0.25f; m_eax.flOcclusionRoomRatio = 1.5f;
    m_eax.flOcclusionDirectRatio = 1.0f; m_eax.lExclusion = 0;        m_eax.flExclusionLFRatio = 1.0f;
    m_eax.lOutsideVolumeHF = 0;      m_eax.flDopplerFactor = 0.0f;     m_eax.flRolloffFactor = 0.0f;
    m_eax.flRoomRolloffFactor = 0.0f; m_eax.flAirAbsorptionFactor = 1.0f; m_eax.ulFlags = 7;
    // [CHOSEN, not recovered] Retail sends a per-source Doppler factor of 0, which the shipped
    // Creative software renderer ignores and OpenAL Soft applies, silencing every Doppler shift.
    // The EAX default of 1 keeps the shift the global factor asks for (docs/retail-fixes.md,
    // "Sounds keep their Doppler shift with OpenAL Soft").
    m_eax.flDopplerFactor = 1.0f;
}

// nothing of its own - the subclasses give the source back first.
OpenALSample::~OpenALSample()
{
    releaseSub();           // [CHOSEN, not recovered]
}

void OpenALSample::releaseSource()
{
    releaseSub();           // [CHOSEN, not recovered]
    if (m_source)
    {
        al_SourceStop(m_source);
        releaseBuffers();
        releaseSourceToPool(m_source);
        m_source = 0;
    }
}

// initial = 2 (finished: never started, nothing queued), playing/paused = 4,
// stopped = 2 only if we stopped it - a source that ran dry on its own still reads as 4 so the
// buffer machinery gets to refill and restart it. Anything else 0.
int OpenALSample::getState()
{
    ALint state = 0;
    al_GetSourcei(m_source, AL_SOURCE_STATE, &state);
    switch (state)
    {
    case AL_INITIAL: return 2;
    case AL_PLAYING:
    case AL_PAUSED:  return 4;
    case AL_STOPPED: return isLoopingDone() ? 2 : 4;   // slot +0x38, not isStopped (+0x20)
    default:         return 0;
    }
}

const Vec3* OpenALSample::getPosition(Vec3* out)
{
    m_sound->computePosition(out, &m_position);
    return out;
}

// `stopType` comes from the template: 0 stop now, 1 finish the loop then play
// the outro, 2 cut to the outro now. `force` overrides it to 0. Answers true when the voice is
// silent on return.
bool OpenALSample::stop(bool force)
{
    if (m_stopped && !force)
        return false;
    SoundFile* file = getSoundFile();
    if (!(file && file->m_loaded && m_source))
        return true;
    bool stoppedNow = false;
    al_GetError();
    int stopType = m_sound->getTemplateImpl()->getStopType();
    if (force)
        stopType = 0;
    if (stopType == 0)
    {
        al_SourceStop(m_source);
        releaseBuffers();
        stoppedNow = true;
    }
    else if (stopType == 1)
    {
        endLoop();
    }
    else if (stopType == 2)
    {
        SoundFile* f = getSoundFile();
        if (f && f->m_loopEnd != f->m_numSamples)
        {
            al_SourceStop(m_source);
            releaseBuffers();
            if (endLoop())
            {
                al_SourcePlay(m_source);
                goto done;
            }
        }
        else
        {
            al_SourceStop(m_source);
            releaseBuffers();
        }
        stoppedNow = true;
    }
done:
    m_stopped = true;
    checkOpenALError("OpenALSample::stop");
#if !defined(_WIN32)
    if (soundTraceWants(file))                                         // [TEMP] BF2_SOUND_TRACE
    {
        ALint state = 0, queued = 0, processed = 0;
        al_GetSourcei(m_source, AL_SOURCE_STATE, &state);
        al_GetSourcei(m_source, AL_BUFFERS_QUEUED, &queued);
        al_GetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed);
        std::fprintf(stderr, "[SND] stop %p src=%u file=%s stopType=%d force=%d now=%d state=0x%x queued=%d processed=%d frame=%d\n",
                     (void*) this, m_source, file->m_name.c_str(), stopType, force ? 1 : 0, stoppedNow ? 1 : 0,
                     state, queued, processed, g_soundEngineInstance->m_frame);
        std::fflush(stderr);
    }
#endif
    return stoppedNow;
}

// EAX obstruction from the evaluator's answer, scaled by how much the listener's
// own 3D obstruction property leaves.
// BF2Audio.dll 0x100129F0.
void OpenALSample::setObstruction(float obstruction)
{
    m_obstruction = obstruction;
    if (g_eaxAvailable && is3D())
    {
        const float listenerFactor = 1.0f - clamp01(g_soundProperties->get(SoundProperties::Listener3dObstruction));
        m_eax.lObstruction = linearToMillibel((1.0f - clamp01(obstruction)) * listenerFactor);
    }
}

// BF2Audio.dll 0x10012A70.
void OpenALSample::setOcclusion(float occlusion)
{
    if (g_eaxAvailable)
        m_eax.lOcclusion = linearToMillibel(1.0f - clamp01(occlusion));
}

// BF2Audio.dll 0x10012AD0. [INFERRED] Name.
void OpenALSample::setAirAbsorption(float factor)
{
    if (g_eaxAvailable)
        m_eax.flAirAbsorptionFactor = factor * 5.0f;
}

// BF2Audio.dll 0x10012AF0. [INFERRED] Name.
void OpenALSample::setRoomLevel(float gain)
{
    if (g_eaxAvailable)
        m_eax.lRoom = linearToMillibel(gain);
}

// unqueue every processed buffer; answers how many there were. BF2Audio.dll 0x10012B50.
// Every caller has just stopped the source.
int OpenALSample::releaseBuffers()
{
    // [CHOSEN, not recovered] Retail runs on Creative's OpenAL (BF2OpenAL.dll), which reports the
    // buffers of a stopped source as processed and unqueues them even while AL_LOOPING is set.
    // OpenAL Soft, the provider the rebuilt Windows and Linux clients use (docs/ci-releases.md),
    // reports none processed for a looping source and refuses the unqueue ("Unqueueing from
    // looping source"). The loop block then stayed queued, and stopType 2 (stop) replayed it
    // before the outro it queues: a short horn tap, a helicopter engine stop and the M134
    // wind-down all ran a whole loop block late (B2BF #82, #84). The source is stopped here, so
    // clearing AL_LOOPING first restores retail's result on every provider.
    al_Sourcei(m_source, AL_LOOPING, 0);
    ALint processed = 0;
    al_GetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed);
    for (ALint n = processed; n > 0; --n)
    {
        ALuint b;
        al_SourceUnqueueBuffers(m_source, 1, &b);
    }
    return processed;
}

void OpenALSample::applyDistanceAndCone()
{
    SoundTemplate* t = m_sound->getTemplateImpl();
    // [CHOSEN, not recovered] rangeScale is 1 in retail.
    al_Sourcef(m_source, AL_REFERENCE_DISTANCE, t->getMinDistance() * rangeScale());
    al_Sourcef(m_source, AL_ROLLOFF_FACTOR, t->m_rolloff);
    float reverb = t->getReverbLevel();
    if (category() != soundmix::Interface)              // [CHOSEN, not recovered] docs/stun.md, "Who lies there"
        reverb *= 1.0f - 0.8f * t->getGlobalEffectLevel() * soundmix::value(soundmix::HearingShut);
    if (g_eaxAvailable)
        m_eax.lRoom = linearToMillibel(reverb);
    if (t->hasCone())
    {
        al_Sourcef(m_source, AL_CONE_INNER_ANGLE, t->getConeInnerAngle());
        al_Sourcef(m_source, AL_CONE_OUTER_ANGLE, t->getConeOuterAngle());
        al_Sourcef(m_source, AL_CONE_OUTER_GAIN,  t->getConeOuterVolume());
    }
    else
    {
        al_Sourcef(m_source, AL_CONE_INNER_ANGLE, 360.0f);
        al_Sourcef(m_source, AL_CONE_OUTER_ANGLE, 360.0f);
        al_Sourcef(m_source, AL_CONE_OUTER_GAIN,  0.0f);
    }
}

// Ask the Sound's obstruction evaluator (if any) at this sample's position,
// slew-limit the answer by 0.1 per update unless the sample is finished, scale by the template's
// global effect level, push it to EAX, and answer the gain multiplier the mixer applies: with EAX
// or for a 2D sound just (1 - obstruction); for a 3D sound on a software path the listener's 3D
// obstruction property and its factor shape it.
// BF2Audio.dll 0x10013130.
float OpenALSample::computeObstructionGain()
{
    float obstruction = 0.0f;
    const bool coverMode = is3D() && soundmix::enabled(soundmix::AcousticCover);
    float geometric = 0.0f;
    unsigned coverWord = 0;
    if (m_sound->getObstructionEvaluator())
    {
        ISoundObstructionEvaluator* evaluator = m_sound->getObstructionEvaluator();
        Vec3 pos;
        getPosition(&pos);
        float raw = evaluator->evaluate(m_sound, &pos);
        if (coverMode) {
            coverWord = static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(m_sound->getUserData(1)));
            geometric = acoustics::wall(coverWord, raw);
            raw = acoustics::unit(raw);
        }
        // [CHOSEN, not recovered] #16. start() calls update(0) before noteExplosion().
        // A pooled AL source may still report STOPPED at this point.
        if (coverMode) {
            const float scale = acoustics::unit(m_sound->getTemplateImpl()->getGlobalEffectLevel());
            const float target = raw * scale;
            obstruction = m_started ? acoustics::approach(m_obstruction, target, 0.10f) : target;
            const float partial = geometric * scale;
            m_screened = m_started ? acoustics::approach(m_screened, partial, 0.1f) : partial;
            if (!m_started || m_sound->getLoopOverride()==0)
                m_cover = m_screened;
        }
        else if (getState() == 2)
        {
            obstruction = raw;
        }
        else
        {
            obstruction = m_obstruction;
            float delta = raw - obstruction;
            if (bf2x87::greaterEqual(bf2x87::wide(delta), bf2x87::wide(0.1f))) delta = 0.1f;
            // 0x100131B3 FCMOVB selects -0.1 for unordered delta too.
            if (!bf2x87::greaterEqual(bf2x87::wide(delta), bf2x87::wide(-0.1f))) delta = -0.1f;
            obstruction += delta;
        }
    }
    if (!coverMode) obstruction *= m_sound->getTemplateImpl()->getGlobalEffectLevel();
    setObstruction(obstruction);
    if (coverMode && g_eaxAvailable) {
        // EAX already colours the highs. Leave weather's own broadband contribution alone.
        const float screened = m_screened < obstruction ? m_screened : obstruction;
        // [CHOSEN, not recovered] #16. EAX keeps its high-frequency filter.
        // Only a measured opening can restore part of the broadband loss.
        float gain = acoustics::direct(screened,true) - (obstruction-screened);
        const float amount = soundmix::value(soundmix::EdgeResponse);
        if (amount > 0.0f && !m_sound->getIs1PSound() && category()!=soundmix::Voice &&
            category()!=soundmix::Interface && category()!=soundmix::Ambience)
        {
            const float edge = acoustics::edgeGain(coverWord,screened,amount);
            m_edgeGain = m_started ? acoustics::approach(m_edgeGain,edge,0.01f) : edge;
            gain += m_edgeGain < 0.104f*screened ? m_edgeGain : 0.104f*screened;
        }
        else m_edgeGain = 0;
        return clamp01(gain);
    }
    if (g_eaxAvailable || !is3D())
        return clamp01(1.0f - obstruction);
    const float k = g_soundProperties->get(SoundProperties::Listener3dObstruction);
    const float f = g_soundProperties->get(SoundProperties::Listener3dObstructionFactor);
    return clamp01(1.0f - f * (k + obstruction));
}

// 0 = playing, 1 = no voice free (the scheduler retries), 2 = nothing to queue.
int OpenALSample::start(int startSample, int loops)
{
    al_GetError();
    getSoundFile();
    m_source = acquireSource();
    if (!m_source)
        return 1;
    m_eaxKnown = false;                 // the source comes from another voice
    al_Sourcef(m_source, AL_PITCH, 1.0f);
    al_Sourcef(m_source, AL_GAIN, 0.0f);
    al_Sourcei(m_source, AL_LOOPING, 0);
    // [CHOSEN, not recovered] Sound rework: a cut one-shot goes on at m_resumeAt. The streaming
    // decoder seeks there; a static voice queues its blocks from the top and skips ahead.
    const int resumeAt = m_resumeAt;
    m_resumeAt = -1;
    if (resumeAt > 0 && m_streaming)
        startSample = resumeAt;
    if (startBuffers(startSample, loops))
    {
        if (resumeAt > 0 && !m_streaming)
        {
            const SoundFile* file = getSoundFile();
            const int skipped = file->m_bufferIntro && !(m_sound->getSoundFlags() & 0x200) ? 0 : file->m_loopStart;
            if (resumeAt > skipped)
                al_Sourcei(m_source, 0x1025 /* AL_SAMPLE_OFFSET */, resumeAt - skipped);
        }
        ALfloat zero[3] = { 0.0f, 0.0f, 0.0f };
        ALfloat dir[3]  = { 0.0f, 0.0f, -1.0f };
        al_Sourcefv(m_source, AL_POSITION, zero);
        m_sideNow = 0.0f;
        placeAtSide();
        al_Sourcefv(m_source, AL_VELOCITY, zero);
        al_Sourcefv(m_source, AL_DIRECTION, dir);
        applyDistanceAndCone();
        update(0);
        al_SourcePlay(m_source);
        if (!m_started)
            startSub();     // [CHOSEN, not recovered]
        checkOpenALError("OpenALSample::start");
#if !defined(_WIN32)
        if (soundTraceWants(getSoundFile()))                           // [TEMP] BF2_SOUND_TRACE
        {
            SoundFile* f = getSoundFile();
            SoundTemplate* t = m_sound->getTemplateImpl();
            ALint looping = 0;
            al_GetSourcei(m_source, AL_LOOPING, &looping);
            std::fprintf(stderr, "[SND] start %p src=%u file=%s ch=%d rate=%d bits=%d samples=%d loop=[%d,%d) "
                         "buffers intro=%u loop=%u outro=%u startSample=%d loops=%d AL_LOOPING=%d 3d=%d "
                         "tmplLoopCount=%d stopType=%d frame=%d\n",
                         (void*) this, m_source, f->m_name.c_str(), f->m_format.channels, f->m_format.samplesPerSecond,
                         f->m_format.bitsPerSample, f->m_numSamples, f->m_loopStart, f->m_loopEnd,
                         f->m_bufferIntro, f->m_bufferLoop, f->m_bufferOutro, startSample, loops, looping,
                         is3D() ? 1 : 0, (int) t->getLoopCount(), t->getStopType(), g_soundEngineInstance->m_frame);
            std::fflush(stderr);
        }
#endif
        return 0;
    }
    releaseSourceToPool(m_source);
    m_source = 0;
    return 2;
}

// The placement half of the update below. [CHOSEN, not recovered] Split so that a rendered frame can
// run it alone; the source radius is the sound rework's (docs/retail-fixes.md).
void OpenALSample::placeSource(float* distance)
{
    SoundTemplate* t = m_sound->getTemplateImpl();
    Vec3 pos;
    getPosition(&pos);
    Vec3 vel = *m_sound->getParentVelocity();
    if (std::fabs(pos.x) >= 20000.0f || std::fabs(pos.y) >= 20000.0f || std::fabs(pos.z) >= 20000.0f || sndmath::hasNaN(pos))
    {
        pos.x = 20000.0f; pos.y = 20000.0f; pos.z = 20000.0f;
    }
    if (std::fabs(vel.x) >= 300.0f || std::fabs(vel.y) >= 300.0f || std::fabs(vel.z) >= 300.0f || sndmath::hasNaN(vel))
    {
        vel.x = 0.0f; vel.y = 0.0f; vel.z = 0.0f;
    }
    g_soundEngineInstance->toListenerSpace(m_sound, &pos, &vel);
    pos.z = -pos.z;
    vel.z = -vel.z;
    al_Sourcefv(m_source, AL_POSITION, &pos.x);
    al_Sourcefv(m_source, AL_VELOCITY, &vel.x);
    if (t->hasCone())
    {
        Vec3 dir;
        dir.x = 0.0f; dir.y = 0.0f; dir.z = 0.0f;
        sndmath::transformVector(*m_sound->getParentMatrix(), t->getDirection(), dir);
        if (std::fabs(dir.x) >= 1.1f || std::fabs(dir.y) >= 1.1f || std::fabs(dir.z) >= 1.1f || sndmath::hasNaN(dir))
        {
            dir.x = 1.0f; dir.y = 0.0f; dir.z = 0.0f;
        }
        sndmath::transformVectorInPlace(g_soundEngineInstance->m_listenerMatrix, dir);
        dir.z = -dir.z;
        al_Sourcefv(m_source, AL_DIRECTION, &dir.x);
    }
    *distance = std::sqrt(pos.z * pos.z + pos.y * pos.y + pos.x * pos.x);
    // A point source leaves the far speaker silent from 60 degrees on.
    const float width = soundmix::enabled() ? soundmix::width(category()) : 0.0f;
    al_Sourcef(m_source, 0x1031 /* AL_SOURCE_RADIUS */, width > 0.0f ? width * *distance : 0.0f);
    if (m_subSource)
        al_Sourcefv(m_subSource, AL_POSITION, &pos.x);
}

void OpenALSample::refreshPlacement()
{
    if (!m_source || !m_sound || !is3D() || m_sound->getIs1PSound())
        return;
    const SoundFile* file = getSoundFile();
    if (!file || !file->m_loaded)
        return;
    al_GetError();
    float distance = 0.0f;
    placeSource(&distance);
    al_GetError();
}

// [CHOSEN, not recovered] Sound rework: how far a sound steps back for the explosions.
float OpenALSample::mixGain(int category) const
{
    if (!soundmix::enabled(soundmix::MixDynamic))
        return 1.0f;
    float share = soundmix::yield(category);
    // The loud categories are what the room is for.
    const float room = soundmix::duck(category) > 0.0f ? share : 1.0f;
    if (category != soundmix::Voice && (m_sound->getIs1PSound() || !is3D()))
        share *= 0.6f;
    return soundmix::decibels(-soundmix::value(soundmix::MixHeadroom) * soundmix::strength() * room
                              - share * g_soundEngineInstance->m_mixDuck);
}

namespace {
int s_subVoices = 0;

// [CHOSEN, not recovered] #16. A bass layer has a separate OpenAL handle.
// Leave the provider enough handles for all direct sources and its spare.
bool bassFits(unsigned starting)
{
    const auto* engine = g_soundEngineInstance;
    const unsigned limit = acoustics::directLimit(g_maxSources,
        g_soundProperties->get(SoundProperties::UseSourcePool) >= 0.5f,
        static_cast<int>(g_soundProperties->get(SoundProperties::MinFreeSources)));
    const unsigned layers = static_cast<unsigned>(s_subVoices) + starting;
    return acoustics::layerFits(limit, static_cast<unsigned>(engine->m_playing.size()) + starting,
                                 static_cast<unsigned>(engine->m_waiting.size()), layers)
        && engine->m_activeProvider
        && engine->m_activeProvider->getMaxVoices() - g_maxSources > static_cast<int>(layers);
}
} // namespace

// The direct sample is added to the playing list only after start returns.
void OpenALSample::startSub()
{
    if (m_subSource || s_subVoices >= 8 || !is3D() || soundmix::bass(soundmix::Explosion) <= 0.0f
        || category() != soundmix::Explosion || m_sound->getTemplateImpl()->m_subLevel <= 0.0f)
        return;
    SoundFile* file = getSoundFile();
    if (!file->m_bufferSub || !bassFits(1))
        return;
    al_GenSources(1, &m_subSource);
    if (!m_subSource)
        return;
    ++s_subVoices;
    SoundTemplate* t = m_sound->getTemplateImpl();
    al_Sourcei(m_subSource, AL_BUFFER, (ALint) file->m_bufferSub);
    al_Sourcef(m_subSource, AL_REFERENCE_DISTANCE, t->getMinDistance() * rangeScale());
    al_Sourcef(m_subSource, AL_ROLLOFF_FACTOR, t->m_rolloff);
    al_Sourcef(m_subSource, AL_GAIN, 0.0f);
    float distance = 0.0f;
    placeSource(&distance);
    updateSub(clamp01(m_sound->computeVolume(0.0f, m_volumeSeed) * g_soundEngineInstance->m_gain3d
                      * m_sound->getTemplateImpl()->gainScale()
                      * soundmix::throughCamera(soundmix::value(soundmix::CameraLevel), category(), true)));
    al_SourcePlay(m_subSource);
}

void OpenALSample::updateSub(float gain)
{
    if (!m_subSource)
        return;
    if (!bassFits(0))
    {
        releaseSub();
        return;
    }
    ALint state = 0;
    al_GetSourcei(m_subSource, AL_SOURCE_STATE, &state);
    if (state == AL_STOPPED)
    {
        releaseSub();
        return;
    }
    const float level = soundmix::bass(soundmix::Explosion)
                      * m_sound->getTemplateImpl()->m_subLevel
                      * soundmix::power(m_sound->getTemplateImpl()->getHalfVolumeDistance());
    al_Sourcef(m_subSource, AL_GAIN, gain * (level < 1.0f ? level : 1.0f));
}

void OpenALSample::releaseSub()
{
    if (!m_subSource)
        return;
    al_SourceStop(m_subSource);
    al_Sourcei(m_subSource, AL_BUFFER, 0);
    al_DeleteSources(1, &m_subSource);
    m_subSource = 0;
    --s_subVoices;
}

// [CHOSEN, not recovered] Ryan1490/OpenBF2#21. Use a voice that has
// actually started, after the authored gain, cover and mix have been applied.
namespace {
ambience::Point pointOf(const Vec3& p) { return {p.x,p.y,p.z}; }

void observeActivity(OpenALSample& s, int kind, float gain, float distance)
{
    const bool aircraft = kind == soundmix::Jet || kind == soundmix::Heli;
    if (!aircraft && kind != soundmix::Explosion &&
        !(kind >= soundmix::Weapon && kind <= soundmix::Launcher)) return;
    if (!s.m_started || s.isStopped() || !(gain > 0.015f) || !(distance < 125.0f)) return;
    BfSoundEngine& engine = *g_soundEngineInstance;
    const unsigned tick = engine.m_frame;
    const bool loop = s.m_sound->getLoopOverride() == 0;
    if (s.m_noted && ((!loop && !aircraft) || tick - s.m_lastNote < (aircraft ? 15u : 6u))) return;
    const bool local = s.m_sound->getIs1PSound() || (s.m_sound->getSoundFlags() & soundmix::OwnShot);
    if (!s.is3D() && !local) return;
    const auto ear = pointOf(*engine.getListenerPosition());
    auto source = ear;
    if (!local && s.is3D()) {
        Vec3 pos;
        source = pointOf(*s.getPosition(&pos));
        SoundTemplate* t = s.m_sound->getTemplateImpl();
        const float ref = t->getMinDistance() * s.rangeScale();
        if (ref > 0 && distance > ref)
            gain /= 1.0f + (distance-ref)*t->m_rolloff/ref;
    }
    ambience::Event event = ambience::Shot;
    if (aircraft) {
        if (local || !loop || source.y - ear.y < 6.0f) return;
        const Vec3* v = s.m_sound->getParentVelocity();
        if (!v || !(v->x*v->x + v->z*v->z > 20*20)) return;
        event = ambience::Overflight;
    } else if (kind == soundmix::Explosion) {
        if (loop || !s.is3D()) return;
        event = ambience::Blast;
    } else if (loop && s.m_noted) {
        event = ambience::Burst;
    }
    if (engine.m_activity.hear(tick, event, source, ear, gain)) {
        s.m_lastNote = tick;
        s.m_noted = true;
    }
}

float localGain(OpenALSample& s, ambience::Control role, int steps)
{
    BfSoundEngine& engine = *g_soundEngineInstance;
    const unsigned tick = engine.m_frame;
    const unsigned seed = s.m_ambienceSeed;
    float target;
    if (role == ambience::MapWind || role == ambience::Leaves) {
        const float level = soundmix::value(soundmix::ListenerAir);
        target = ambience::air(tick, seed, 0, role == ambience::Leaves)
               * (level > 0 && level <= 1.2f ? level : 1.0f);
    } else {
        Vec3 p;
        const auto at = pointOf(s.is3D() ? *s.getPosition(&p) : *engine.getListenerPosition());
        target = engine.m_activity.gain(tick, role, at, seed);
        // Keep authored timing and the original random stream. Different
        // plays have distinct seeds, including on a one-file playlist.
        target *= 1.0f - (seed % 17u) * 0.0025f;
    }
    if (!s.m_started || s.m_localGeneration != engine.m_localGeneration) {
        s.m_localGeneration = engine.m_localGeneration;
        s.m_localGain = target;
    } else s.m_localGain = ambience::approach(s.m_localGain, target, steps);
    return s.m_localGain;
}
}

// The per-frame voice update: buffers, position/velocity/direction in
// listener space (with the DLL's sanity clamps: |pos| >= 20000 or NaN -> (20000,20000,20000),
// |vel| >= 300 or NaN -> 0, |dir| >= 1.1 or NaN -> (1,0,0)), air absorption, tinnitus occlusion,
// obstruction, the template/evaluator volume and pitch, and the EAX block.
// [CHOSEN, not recovered] docs/hud-extended.md. A sound without a place lies on the head of the listener; ISound::setSide sets it on a circle around it.
void OpenALSample::placeAtSide()
{
    const float side = m_sound->side() < -1.0f ? -1.0f : m_sound->side() > 1.0f ? 1.0f : m_sound->side();
    if (side == m_sideNow)
        return;
    m_sideNow = side;
    const ALfloat at[3] = { side, 0.0f, side == 0.0f ? 0.0f : -std::sqrt(1.0f - side * side) };
    al_Sourcefv(m_source, AL_POSITION, at);
}

void OpenALSample::update(int steps)
{
    (void) steps;
    al_GetError();
    SoundFile* file = getSoundFile();
    if (!file || !file->m_loaded)
        return;
    updateBuffers();
    SoundTemplate* t = m_sound->getTemplateImpl();
    float airFactor = 1.0f;
    float layer = 1.0f;                 // [CHOSEN, not recovered] Sound rework
    float distance = 0.0f;
    if (!is3D())
        placeAtSide();
    if (is3D())
    {
        placeSource(&distance);
        layer = layerGain(distance);
        if (file->m_numSamples <= 0)
            return;                     // a loaded 3D file with no samples skips the gain update
        const float air = g_soundEngineInstance->airAbsorption(distance);
        if (g_eaxAvailable)
            m_eax.flAirAbsorptionFactor = air * 5.0f;
        // [CHOSEN, not recovered] Sound rework: an explosion loses its highs with every doubling of
        // the distance.
        m_eax.lDirectHF = 0;
        const float reference = t->getMinDistance() * rangeScale();
        al_Sourcef(m_source, AL_REFERENCE_DISTANCE, reference);     // a range rule may have changed
        if (soundmix::enabled(soundmix::ExplosionMuffle) && category() == soundmix::Explosion
            && reference > 0.0f && distance > reference)
        {
            const float lost = soundmix::value(soundmix::ExplosionMuffle) * std::log(distance / reference) / 0.6931472f;
            m_eax.lDirectHF = -(std::int32_t) (100.0f * (lost < 24.0f ? lost : 24.0f));
        }
    }
    else
    {
        m_eax.lDirectHF = 0;
    }
    // [CHOSEN, not recovered] Sound rework: the hearing dulled by a close blast.
    const int kind = category();
    if (g_soundEngineInstance->m_blast.level > 0.0f && kind != soundmix::Explosion && kind != soundmix::Interface)
        m_eax.lDirectHF -= (std::int32_t) (2400.0f * g_soundEngineInstance->m_blast.level);
    // [CHOSEN, not recovered] docs/stun.md: a bomb has burst beside him. What rings in his ears has no global effect level, as the ringing of the original.
    const float heard = kind == soundmix::Interface ? 0.0f : t->getGlobalEffectLevel(), dull = heard * soundmix::value(soundmix::HearingDull);
    if (dull > 0.0f)
        m_eax.lDirectHF -= (std::int32_t) (3400.0f * dull);
    // docs/stun.md, "Who lies there". The filter reaches down to one kilohertz only when it takes 60 dB of the highs, and an echo would put him into a building.
    const float shut = heard * soundmix::value(soundmix::HearingShut), away = heard * soundmix::value(soundmix::HearingFar);
    m_eax.lDirectHF = (std::max)(-10000, m_eax.lDirectHF - (std::int32_t) (6000.0f * shut));
    float tinnitus = t->getGlobalEffectLevel() * g_soundEngineInstance->m_tinnitusLevel;
    if (g_eaxAvailable && (is3D() || 0.0f != g_soundProperties->get(SoundProperties::Use2dOcclusion)))
        setOcclusion(tinnitus);
    else
        airFactor = 1.0f - tinnitus * 0.9f;
    float gain = computeObstructionGain();
    const int   blockStart = getCurrentBlockStart();
    // [CHOSEN, not recovered] Passes rendered one by one already carry the envelopes.
    const bool  perShot    = variesPerShot();
    const float progress   = perShot ? 0.0f
                           : loopProgress(blockStart, g_soundEngineInstance->m_frame - m_startFrame);
    const float groupGain  = is3D() ? g_soundEngineInstance->m_gain3d : g_soundEngineInstance->m_gain2d;
    const float volume     = perShot ? g_soundEngineInstance->getVolumeForGroup(t->getVolumeGroup()) * t->getVolume()
                           : m_sound->computeVolume(progress, m_volumeSeed);
    // [CHOSEN, not recovered] Sound rework: the level of the category and of this template, after the
    // authored one is clamped - OpenAL caps the result at full scale once the distance is in.
    const float boost = t->gainScale() * layer;
    gain = clamp01(volume * groupGain) * boost * gain * airFactor * mixGain(kind)
         * soundmix::throughCamera(soundmix::value(soundmix::CameraLevel), kind, is3D());      // docs/cameras.md
    gain *= (1.0f - (g_eaxAvailable ? 0.55f : 0.85f) * dull) * (1.0f - heard * soundmix::value(soundmix::HearingGone))       // docs/stun.md
         * std::pow(10.0f, -1.2f * away) * (g_eaxAvailable ? 1.0f : 1.0f - 0.5f * shut);
    if (g_soundEngineInstance->m_localActive) {
        if (kind == soundmix::Ambience) {
            if (t->m_localRole != ambience::Preserve)
                gain *= localGain(*this, t->m_localRole, steps);
        } else if (steps > 0) {
            observeActivity(*this, kind, gain, distance);
        }
    }
    al_Sourcef(m_source, AL_GAIN, gain);
#if defined(_WIN64)
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Sample at start and once per
    // second for long loops. This is the source gain, not the listener's SPL.
    if (soundtrace::channel() && (!steps || (g_soundEngineInstance->m_frame - m_startFrame) % 30 == 0))
        soundtrace::emit(soundtrace::Level, g_soundEngineInstance->m_frame, m_sound->getTemplate(), this,
                         m_index, file->m_name.c_str(), -1, is3D() ? distance : -1, layer, gain,
                         rangeScale(), soundmix::bass(kind) * (kind == soundmix::Explosion ? t->m_subLevel : 1.0f),
                         m_obstruction, t->getReverbLevel(), m_priority);
#endif
    updateSub(clamp01(gain));
    float pitch = perShot ? t->getPitch() : m_sound->computePitch(progress, m_pitchSeed);
    if (m_naturalTiming && g_soundEngineInstance->m_localActive && ambience::wildlife(t->m_localRole)
        && !isStopped() && blockStart == file->m_loopStart) {
        const float varied = pitch * ambience::interval(m_ambienceSeed);
        pitch = varied < 0.3f ? 0.3f : varied > 3.0f ? 3.0f : varied;
    }
    al_Sourcef(m_source, AL_PITCH, pitch * (1.0f - heard * (1.0f - soundmix::value(soundmix::HearingSpeed))));               // docs/stun.md
#if !defined(_WIN32)
    if (soundTraceWants(file))                                         // [TEMP] BF2_SOUND_TRACE
    {
        const int age = g_soundEngineInstance->m_frame - m_startFrame;
        if (age <= 3 || age % 15 == 0)
        {
            ALint state = 0, queued = 0, processed = 0;
            al_GetSourcei(m_source, AL_SOURCE_STATE, &state);
            al_GetSourcei(m_source, AL_BUFFERS_QUEUED, &queued);
            al_GetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed);
            std::fprintf(stderr, "[SND] update %p src=%u age=%d progress=%.3f volume=%.3f gain=%.3f pitch=%.3f state=0x%x queued=%d processed=%d\n",
                         (void*) this, m_source, age, progress, volume, gain, pitch, state, queued, processed);
            std::fflush(stderr);
        }
    }
#endif
    if (g_soundEngineInstance->getInteractiveMode())
        applyDistanceAndCone();
    // [CHOSEN, not recovered] #16. Colour only the existing outdoor wet
    // signal, once per audio update (never on the placement-only pass).
    if (g_eaxAvailable && is3D())
    {
        int loss = 0;
        if (soundmix::enabled(soundmix::FacadeDirection) && soundmix::enabled(soundmix::RoomResponse)
            && !m_sound->getIs1PSound() && kind != soundmix::Voice && kind != soundmix::Interface
            && kind != soundmix::Ambience && t->getReverbLevel() > 0.0f
            && soundmix::value(soundmix::FacadeReturn) > g_soundEngineInstance->getListenerReverb())
        {
            Vec3 p;
            getPosition(&p);
            const Vec3& ear = *g_soundEngineInstance->getListenerPosition();
            const int mb = acoustics::facadeLoss(soundmix::value(soundmix::FacadeAxis),
                soundmix::value(soundmix::FacadeDiagonal),p.x-ear.x,p.y-ear.y,p.z-ear.z);
            loss = static_cast<int>(mb * acoustics::unit(soundmix::value(soundmix::FacadeDirection)));
            if (m_started) loss = static_cast<int>(acoustics::approach(-float(m_eax.lRoomHF + m_shutRoom),float(loss),25));
        }
        m_shutRoom = (std::int32_t) (6000.0f * shut);               // docs/stun.md: the echo loses its highs as well
        m_eax.lRoomHF = (std::max)(-10000, -loss - m_shutRoom);
    }
    if (g_eaxAvailable && !(m_eaxKnown && !std::memcmp(&m_eax, &m_eaxSent, sizeof(m_eax))))
    {
        eax_Set(&g_eaxBufferGuid, EAX_ALLPARAMETERS, m_source, &m_eax, sizeof(EAXBUFFERPROPERTIES));
        m_eaxSent  = m_eax;
        m_eaxKnown = true;
    }
    checkOpenALError("OpenALSample::update");
}

// StaticSample

StaticSample::StaticSample(const Vec3* position)
    : OpenALSample(position), m_loopPending(false), m_perShot(false), m_passPosition(0.0),
      m_passGain(-1.0f), m_passFile(0)
{
    m_passLast[0] = m_passLast[1] = 0.0f;
}

// BF2Audio.dll 0x10013E80.
StaticSample::~StaticSample()
{
    if (m_source)
    {
        al_SourceStop(m_source);
        releaseBuffers();
        releaseSourceToPool(m_source);
        m_source = 0;
    }
}

int StaticSample::getCurrentBlockStart()
{
    if (m_loopPending)
        return 0;
    if (isStopped())
        return getSoundFile()->m_loopEnd;
    return getSoundFile()->m_loopStart;
}

// Queue the intro (only from sample 0, only if the Sound's flag 0x200 does not
// suppress it), the loop block `loops` times - or once with AL_LOOPING when loops is 0, deferred
// behind the intro when there is one - and the outro when the start position allows.
bool StaticSample::startBuffers(int startSample, int loops)
{
    m_loopPending = false;
    SoundFile* file = getSoundFile();
    // [CHOSEN, not recovered] Sound rework: per-shot variation (docs/retail-fixes.md).
    m_perShot = false;
    if (!loops && !m_stopped && startSample <= file->m_loopStart && canVaryPerShot())
    {
        m_perShot      = true;
        m_passPosition = 0.0;
        m_passGain     = -1.0f;
        m_passFile     = file;
        fillPasses();
        ++g_soundEngineInstance->m_shotLoops;
        return true;
    }
    int queued = 0;
    if (!startSample && file->m_bufferIntro && !(m_sound->getSoundFlags() & 0x200))
    {
        al_SourceQueueBuffers(m_source, 1, &file->m_bufferIntro);
        queued = 1;
    }
    if (startSample <= file->m_loopStart)
    {
        if (file->m_bufferLoop)
        {
            if (loops)
            {
                queued += loops;
                for (int n = loops; n; --n)
                    al_SourceQueueBuffers(m_source, 1, &file->m_bufferLoop);
            }
            else
            {
                if (queued)
                    m_loopPending = true;
                else
                    al_Sourcei(m_source, AL_LOOPING, 1);
                al_SourceQueueBuffers(m_source, 1, &file->m_bufferLoop);
                ++queued;
            }
        }
    }
    if (file->m_bufferOutro)
    {
        if (startSample <= file->m_loopEnd && (loops || startSample == file->m_loopEnd))
        {
            al_SourceQueueBuffers(m_source, 1, &file->m_bufferOutro);
            ++queued;
        }
    }
    return queued > 0;
}

// Once the intro has been consumed, drop it and switch the loop block to
// AL_LOOPING - restarting the source, which stopped when its queue ran out.
int StaticSample::updateBuffers()
{
    const bool stopped = isStopped();
    if (!stopped && m_perShot)                  // [CHOSEN, not recovered]
    {
        recyclePasses();
        fillPasses();
        ALint state = 0;
        al_GetSourcei(m_source, AL_SOURCE_STATE, &state);
        if (state == AL_STOPPED)
            al_SourcePlay(m_source);            // a long hitch ran the queue dry
        return stopped;
    }
    if (!stopped && m_loopPending)
    {
        ALint processed = 0;
        al_GetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed);
        if (processed > 0)
        {
            ALuint b;
            al_SourceUnqueueBuffers(m_source, 1, &b);
            al_Sourcei(m_source, AL_LOOPING, 1);
            al_SourcePlay(m_source);
            m_loopPending = false;
        }
    }
    return stopped;
}

// [CHOSEN, not recovered] From here to endLoop: the per-shot variation of the sound rework
// (docs/retail-fixes.md). Retail moves the pitch and volume of the looping source when its 30 Hz
// estimate of the loop wraps, which falls anywhere inside a shot.

// Only where the sound itself asks for it: a random envelope, read along the loop and not from a
// parameter of the game (an engine's speed), or several recordings of one shot.
bool StaticSample::canVaryPerShot()
{
    SoundFile* file = getSoundFile();
    SoundTemplate* t = m_sound->getTemplateImpl();
    const SoundEvaluator* pitch  = static_cast<const SoundEvaluator*>((ISoundEvaluator*) t->getPitchEvaluator());
    const SoundEvaluator* volume = static_cast<const SoundEvaluator*>((ISoundEvaluator*) t->getVolumeEvaluator());
    const bool random = (pitch && pitch->m_randomize) || (volume && volume->m_randomize);
    if (!random && t->getSampleCount() < 2)
        return false;
    const bool can = soundmix::enabled(soundmix::ShotVariationExact) && !file->m_loopPcm.empty()
        && !m_sound->m_pitchParam && !m_sound->m_volumeParam
        && m_sound->getPitchEvaluator() == (ISoundEvaluator*) t->getPitchEvaluator()
        && m_sound->getVolumeEvaluator() == (ISoundEvaluator*) t->getVolumeEvaluator();
    if (!can)
    {
        ++g_soundEngineInstance->m_plainLoops;
        static std::FILE* log = std::getenv("BF2_SOUND_LOG") ? std::fopen("SoundPlainLoops.log", "w") : 0;
        if (log && !file->m_plainNoted)
        {
            file->m_plainNoted = true;
            std::fprintf(log, "%s loop=%d..%d of %d rate=%d pcm=%d pitchparam=%d volumeparam=%d own=%d\n",
                         file->m_name.c_str(), file->m_loopStart, file->m_loopEnd, file->m_numSamples,
                         file->m_format.samplesPerSecond, (int) file->m_loopPcm.size(),
                         m_sound->m_pitchParam != 0, m_sound->m_volumeParam != 0,
                         m_sound->getPitchEvaluator() != (ISoundEvaluator*) t->getPitchEvaluator()
                         || m_sound->getVolumeEvaluator() != (ISoundEvaluator*) t->getVolumeEvaluator());
            std::fflush(log);
        }
    }
    return can;
}

// One pass of the loop, resampled by its pitch row and scaled by its volume row. The read position
// carries over, so the passes join without a gap; the gain glides over two milliseconds.
void StaticSample::renderPass()
{
    SoundTemplate* t = m_sound->getTemplateImpl();
    const int channels = getSoundFile()->m_blockAlign / 2;
    const int rate     = getSoundFile()->m_format.samplesPerSecond;
    SoundFile* from = m_passFile;
    SoundFile* file = from;
    // Another recording, when the sound has several of the same single shot.
    const int count = t->getSampleCount();
    if (count > 1 && m_passGain >= 0.0f && (double) from->m_loopEnd / rate <= 0.35)
    {
        const int first = bf2crt::rand() % count;
        for (int i = 0; i < count; ++i)
        {
            SoundFile* other = t->getSoundFile((first + i) % count);
            if (other && other != from && other->m_loaded && !other->m_loopPcm.empty()
                && other->m_blockAlign == from->m_blockAlign && other->m_format.samplesPerSecond == rate
                && std::abs(other->m_loopEnd - from->m_loopEnd) * 10 <= from->m_loopEnd)
            {
                file = other;
                break;
            }
        }
    }
    m_passFile = file;
    const std::vector<short>& pcm = file->m_loopPcm;
    const int length = (int) pcm.size() / channels;
    SoundEvaluator* pitch  = static_cast<SoundEvaluator*>((ISoundEvaluator*) t->getPitchEvaluator());
    SoundEvaluator* volume = static_cast<SoundEvaluator*>((ISoundEvaluator*) t->getVolumeEvaluator());
    const int pitchRow  = m_pitchSeed++;
    const int volumeRow = m_volumeSeed++;
    static std::vector<short> out;
    float want = 1.0f;
    float gain = m_passGain;
    const float glide = 1.0f / (0.002f * (float) rate);
    float jump[2] = { 0.0f, 0.0f };
    const int   joinFrames = 64;
    const short* const in  = &pcm[0];
    // The read position in 32.32 fixed point; blocks of 64 frames share one pitch and one gain slope.
    const std::int64_t end = (std::int64_t) length << 32;
    std::int64_t at = (std::int64_t) (m_passPosition * 4294967296.0);
    int frames = 0;
    while (at < end)
    {
        const float x = (float) ((double) at / (double) end);
        double step = pitch ? (double) pitch->getValue(x, pitchRow) : 1.0;
        if (!(step > 0.3)) step = 0.3;
        if (step > 2.0)    step = 2.0;
        const std::int64_t move = (std::int64_t) (step * 4294967296.0);
        want = volume ? clamp01(volume->getValue(x, volumeRow)) : 1.0f;
        if (gain < 0.0f)
            gain = want;
        const std::int64_t left = (end - at + move - 1) / move;
        const int   block = left < 64 ? (int) left : 64;
        const float most  = glide * (float) block;
        const float goal  = want > gain + most ? gain + most : want < gain - most ? gain - most : want;
        const float slope = (goal - gain) / (float) block;
        if (out.size() < (size_t) ((frames + block) * channels))
            out.resize((size_t) ((frames + block) * channels * 2));
        short* to = &out[(size_t) (frames * channels)];
        for (int n = 0; n < block; ++n)
        {
            const int   i = (int) (at >> 32);
            const int   j = i + 1 < length ? i + 1 : 0;
            const float f = (float) (std::int32_t) ((at >> 1) & 0x7FFFFFFF) * (1.0f / 2147483648.0f);
            const float g = gain + slope * (float) (n + 1);
            for (int c = 0; c < channels; ++c)
            {
                const float p = (float) in[i * channels + c];
                float v = (p + ((float) in[j * channels + c] - p) * f) * g;
                if (file != from && frames + n < joinFrames)
                {
                    if (frames + n == 0)
                        jump[c] = m_passLast[c] - v;
                    v += jump[c] * (float) (joinFrames - n) / (float) joinFrames;
                    if (v > 32767.0f)  v = 32767.0f;
                    if (v < -32768.0f) v = -32768.0f;
                }
                *to++ = (short) v;              // |v| <= 32768: the gain never passes one
            }
            at += move;
        }
        gain    = goal;
        frames += block;
    }
    for (int c = 0; c < channels && frames > 0; ++c)
        m_passLast[c] = (float) out[(size_t) ((frames - 1) * channels + c)];
    m_passPosition = (double) (at - end) / 4294967296.0;
    m_passGain     = gain;
    Pass pass;
    pass.buffer = allocateStreamingBuffer();
    pass.frames = frames;
    al_BufferData(pass.buffer, channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, &out[0],
                  (ALsizei) ((size_t) (frames * channels) * sizeof(short)), rate);
    al_SourceQueueBuffers(m_source, 1, &pass.buffer);
    m_passes.push_back(pass);
}

// Four tenths of a second ahead, so an ordinary hitch does not reach the end of the queue.
void StaticSample::fillPasses()
{
    const int wanted = getSoundFile()->m_format.samplesPerSecond * 2 / 5;
    int ahead = 0;
    for (std::list<Pass>::iterator it = m_passes.begin(); it != m_passes.end(); ++it)
        ahead += it->frames;
    while (ahead < wanted || m_passes.size() < 2)
    {
        renderPass();
        ahead += m_passes.back().frames;
    }
}

void StaticSample::recyclePasses()
{
    ALint processed = 0;
    al_GetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed);
    for (; processed > 0 && !m_passes.empty(); --processed)
    {
        ALuint b = 0;
        al_SourceUnqueueBuffers(m_source, 1, &b);
        releaseStreamingBufferToPool(m_passes.front().buffer);
        m_passes.pop_front();
    }
}

// Every caller has just stopped the source.
int StaticSample::releaseBuffers()
{
    const int processed = OpenALSample::releaseBuffers();
    if (!m_passes.empty())
    {
        al_Sourcei(m_source, AL_BUFFER, 0);
        for (std::list<Pass>::iterator it = m_passes.begin(); it != m_passes.end(); ++it)
            releaseStreamingBufferToPool(it->buffer);
        m_passes.clear();
    }
    return processed;
}

// The trigger was released: the shot that is sounding finishes, the ones behind it go, the outro
// follows. The queue can only be cut while the source is stopped, so it stops and goes on at the
// same frame.
bool StaticSample::endPasses()
{
    recyclePasses();
    ALint at = 0;
    al_GetSourcei(m_source, 0x1025 /* AL_SAMPLE_OFFSET */, &at);
    al_SourceStop(m_source);
    al_Sourcei(m_source, AL_BUFFER, 0);
    while (!m_passes.empty() && at >= m_passes.front().frames)
    {
        at -= m_passes.front().frames;
        releaseStreamingBufferToPool(m_passes.front().buffer);
        m_passes.pop_front();
    }
    while (m_passes.size() > 1)
    {
        releaseStreamingBufferToPool(m_passes.back().buffer);
        m_passes.pop_back();
    }
    if (!m_passes.empty())
        al_SourceQueueBuffers(m_source, 1, &m_passes.front().buffer);
    const bool outro = getSoundFile()->m_bufferOutro != 0;
    if (outro)
        al_SourceQueueBuffers(m_source, 1, &getSoundFile()->m_bufferOutro);
    if (!m_passes.empty() && at > 0)
        al_Sourcei(m_source, 0x1025 /* AL_SAMPLE_OFFSET */, at);
    if (outro || !m_passes.empty())
        al_SourcePlay(m_source);
    return outro;
}

bool StaticSample::endLoop()
{
    if (m_perShot && !m_passes.empty())         // [CHOSEN, not recovered]
        return endPasses();
    bool queued = false;
    if (getSoundFile()->m_bufferOutro)
    {
        al_SourceQueueBuffers(m_source, 1, &getSoundFile()->m_bufferOutro);
        queued = true;
    }
    al_Sourcei(m_source, AL_LOOPING, 0);
    return queued;
}

// StreamingSample

StreamingSample::StreamingSample(const Vec3* position)
    : OpenALSample(position), m_vorbisFile(0), m_loopsLeft(0), m_bufferIndex(0), m_shared(false), m_frame(0),
      m_bufferCount(RetailBuffers)
{
    std::memset(m_buffers, 0, sizeof(m_buffers));
    m_streaming = true;
}

// Give the voice back, park the buffers, close the decoder.
// BF2Audio.dll 0x10013ED0.
StreamingSample::~StreamingSample()
{
    if (m_source)
    {
        al_SourceStop(m_source);
        releaseBuffers();
        releaseSourceToPool(m_source);
        m_source = 0;
    }
    for (int i = 0; i < m_bufferCount; ++i)
        if (m_buffers[i])
            s_streamingBufferPool.push_front(m_buffers[i]);    // _Insert(begin()) - the front
    if (m_vorbisFile)
    {
        ov_clear(m_vorbisFile);
        SoundFile::destroyMemoryFile(m_vorbisFile);
    }
}

// Four buffers are a fifth of a second, and a longer hitch tears a hole in the rain or in the wind of a
// map. A short recording keeps them: the loop of an engine or of a gun would sound on after its end.
int StreamingSample::buffersFor(int loops)
{
    SoundFile* const file = getSoundFile();
    const bool isLong = file->m_format.samplesPerSecond > 0
                        && file->m_numSamples / 10 >= (int) file->m_format.samplesPerSecond;
    return !loops && isLong && soundmix::enabled() ? MostBuffers : RetailBuffers;
}

// Two buffers at a time, or four while more than half of them are empty, so the work stays even. A source
// that ran dry gives all of them back first: started again, it would play once more what it still holds.
int StreamingSample::refill()
{
    ALint processed = 0;
    al_GetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed);
    for (; processed > 0; --processed)
    {
        ALuint b = 0;
        al_SourceUnqueueBuffers(m_source, 1, &b);
        if (b)
            m_idle.push_back(b);
    }
    int filled = 0;
    const int most = (int) m_idle.size() * 2 > m_bufferCount ? 4 : 2;
    while (filled < most && !m_idle.empty() && m_loopsLeft > 0)
    {
        ALuint b = m_idle.back();
        if (!bufferData(m_vorbisFile, getSoundFile(), s_streamBuffer, &m_loopsLeft, b, true, m_shared ? &m_frame : 0))
            break;
        al_SourceQueueBuffers(m_source, 1, &b);
        m_idle.pop_back();
        ++filled;
    }
    checkOpenALError("StreamingSample::refill");
    ALint queued = 0, state = 0;
    al_GetSourcei(m_source, AL_BUFFERS_QUEUED, &queued);
    al_GetSourcei(m_source, AL_SOURCE_STATE, &state);
    if (queued > 0 && state == AL_STOPPED)
        al_SourcePlay(m_source);
    return filled;
}

bool StreamingSample::startBuffers(int startSample, int loops)
{
    m_loopsLeft = loops ? loops : INT_MAX;
    m_bufferCount = buffersFor(loops);
    for (int i = 0; i < m_bufferCount; ++i)
        m_buffers[i] = allocateStreamingBuffer();
    m_bufferIndex = 0;
    SoundFile* const file = getSoundFile();
    const bool again = m_shared || m_vorbisFile;
    m_shared = !m_vorbisFile && file->sharesPcm();
    if (m_shared)
    {
        // As streamStart: a voice that starts over seeks, a new one only inside the file.
        m_frame = startSample > 0 && (again || startSample < file->m_loopEnd) ? startSample : 0;
        al_Sourcei(m_source, AL_LOOPING, 0);
        if (bufferData(0, file, s_streamBuffer, &m_loopsLeft, m_buffers[0], true, &m_frame))
        {
            al_SourceQueueBuffers(m_source, 1, &m_buffers[0]);
            checkOpenALError("StreamingSample::startBuffers");
            ++m_bufferIndex;
        }
    }
    else if (streamStart(&m_vorbisFile, getSoundFile(), s_streamBuffer, &m_loopsLeft, startSample,
                    m_source, m_buffers[m_bufferIndex], true))
        ++m_bufferIndex;
    if (m_bufferCount > RetailBuffers)
    {
        m_idle.assign(m_buffers + m_bufferIndex, m_buffers + m_bufferCount);
        refill();
        return true;
    }
    // [CHOSEN, not recovered] Sound rework: retail starts on one buffer of 46 ms and adds one per
    // tick, so a hitch right after an explosion starts tears a hole in it. All four go in now.
    if (soundmix::enabled())
        for (int i = 0; i < 3 && m_bufferIndex < 4; ++i)
            updateBuffers();
    return true;
}

// The first four updates each queue one more pooled buffer; from then on the
// helper recycles processed ones.
int StreamingSample::updateBuffers()
{
    if (m_bufferCount > RetailBuffers)
        return refill();
    const ALuint next = m_bufferIndex < 4 ? m_buffers[m_bufferIndex] : 0;
    const bool queuedNew = updateSourceBuffers(m_vorbisFile, getSoundFile(), s_streamBuffer, &m_loopsLeft,
                                               m_source, next, true, m_shared ? &m_frame : 0);
    if (queuedNew)
        ++m_bufferIndex;
    return queuedNew;
}

int StreamingSample::releaseBuffers()
{
    const int processed = OpenALSample::releaseBuffers();
    for (int i = 0; i < m_bufferCount; ++i)
    {
        if (m_buffers[i])
            s_streamingBufferPool.push_front(m_buffers[i]);   // _Insert(begin()) - the front
        m_buffers[i] = 0;
    }
    m_idle.clear();
    return processed;
}

} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_BF2AUDIO
