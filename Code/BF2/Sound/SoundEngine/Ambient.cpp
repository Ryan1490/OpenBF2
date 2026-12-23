// BF2Audio image only: its engine, exports, and null instances must not be linked into the host.
// Build with Code/Build/bf2audio.cmd.
#if defined(BF2_IMAGE_BF2AUDIO)
#include "Ambient.h"
#include "Sound.h"
#include "SoundFile.h"
#include "SoundEvaluator.h"
#include "BfSoundEngine.h"
#include "SoundMix.h"
#include "../../Platform/X87Compat.h"

#include <cmath>
#include <algorithm>

namespace dice {
namespace hfe {

// BF2Audio.dll 0x10001170.
void AmbientSmoother::update(int steps)
{
    if (!target)
        return;
    const float gap = *target - value;
    if (bf2x87::less(bf2x87::wide(std::fabs(gap)), bf2x87::wide(0.0000099999997f)))
        return;
    const bool positive = bf2x87::greater(bf2x87::wide(gap), bf2x87::wide(0.0f));
    if (!positive && !bf2x87::less(bf2x87::wide(gap), bf2x87::wide(0.0f)))
        return;
    float move = (float) steps * speed * gap;
    if (!positive)
    {
        if (!bf2x87::less(bf2x87::wide(gap), bf2x87::wide(move)))
            move = gap;
    }
    else
    {
        if (bf2x87::less(bf2x87::wide(gap), bf2x87::wide(move)))
            move = gap;
    }
    value += move;
    if (bf2x87::less(bf2x87::wide(std::fabs(value)), bf2x87::wide(0.001f)))
        value = 0.0f;
}

// The two built-in envelopes: fade-in (0,0)->(1,1) and fade-out (0,1)->(1,0),
// both over x 0..1, y 0..1, not randomised.
// BF2Audio.dll 0x10001630. Retail also handles null allocation results explicitly.
AmbientPlayer::AmbientPlayer()
    : m_current(0), m_next(0), m_pending(0), m_fadeStart(0), m_fadeEnd(-1), m_pendingFade(0.0f),
      m_t(0.0f), m_obstructionTarget(1.0f), m_fadeIn(0), m_fadeOut(0)
{
    m_smoother.target = &m_obstructionTarget;
    m_smoother.value  = m_obstructionTarget;
    m_smoother.speed  = g_soundProperties->get(SoundProperties::AmbientIndoorObstructionSpeed);
    EnvelopePoint fadeIn[2]  = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } };
    assignEvaluator(m_fadeIn,  new SoundEvaluator(0.0f, 1.0f, 0.0f, 1.0f, false, 2, fadeIn));
    EnvelopePoint fadeOut[2] = { { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
    assignEvaluator(m_fadeOut, new SoundEvaluator(0.0f, 1.0f, 0.0f, 1.0f, false, 2, fadeOut));
}

// BF2Audio.dll 0x10001770.
AmbientPlayer::~AmbientPlayer()
{
    for (ISound* layer : m_layers)
        if (layer) layer->release();
    if (m_current) m_current->release();
    if (m_next)    m_next->release();
    if (m_pending) m_pending->release();
    deleteEvaluator(m_fadeOut);
    deleteEvaluator(m_fadeIn);
}

// once a fade is over, a sound driven by one of the built-in envelopes gets its
// evaluator cleared again.
// BF2Audio.dll 0x10001270.
void AmbientPlayer::finishFade(ISound* sound)
{
    ISoundEvaluator* e = sound->getVolumeEvaluator();
    if (e == m_fadeIn || e == m_fadeOut)
        sound->setVolumeEvaluator(0, 0);
}

// BF2Audio.dll 0x100012A0.
void AmbientPlayer::stopSlot(ISound** slot)
{
    if (!*slot)
        return;
    ISound* s = *slot;
    ISoundEvaluator* e = s->getVolumeEvaluator();
    // [CHOSEN, not recovered] #16. At the end of our own fade-out the
    // sound is silent. A normal stop can finish the loop after its gain
    // evaluator is removed, reviving the old bed at full volume.
    if (e == m_fadeOut && m_fadeOut && soundmix::enabled(soundmix::StableZones))
        s->forceStop();
    else
        s->stop();
    if (e == m_fadeIn || e == m_fadeOut)
        s->setVolumeEvaluator(0, 0);
    (*slot)->setObstructionEvaluator(0);
    (*slot)->release();
    *slot = 0;
}

// BF2Audio.dll 0x100010F0. [INFERRED] Helper name; the same operation is inlined in play.
void AmbientPlayer::queuePending(ISound* sound, float fadeSeconds)
{
    if (sound != m_next)
    {
        if (sound)
            sound->addRef();
        if (m_pending)
            m_pending->release();
        m_pending = sound;
        m_pendingFade = fadeSeconds;
    }
}

// BF2Audio.dll 0x10001210. [INFERRED] Helper name; the second argument is tested as a byte.
void AmbientPlayer::configureFade(ISound* sound, bool fadeIn)
{
    ISoundEvaluator* e = sound->getVolumeEvaluator();
    if (!e || e == m_fadeIn || e == m_fadeOut)
    {
        if (fadeIn)
            sound->setVolumeEvaluator(m_fadeIn, &m_t);
        else
            sound->setVolumeEvaluator(m_fadeOut, &m_t);
        sound->setObstructionEvaluator(this);
    }
}

// Start fading from m_current to `sound`: nothing when it is the current sound
// or plays the same file; the smoother's speed is refreshed from the property; a sound already
// driven by a foreign evaluator keeps it and just switches. The new sound's first file is preloaded
// through checkSampleAvailable(0) before play(). A null `sound` stops both slots.
// BF2Audio.dll 0x10001300: compares full file pointers at 0x10001366.
void AmbientPlayer::crossfadeTo(ISound* sound, float fadeSeconds)
{
    if (sound)
    {
        if (sound == m_current)
            return;
        if (m_current)
        {
            ISoundTemplate* tn = sound->getTemplate();
            ISoundTemplate* tc = m_current->getTemplate();
            SoundFile* nextFile = tn->checkSampleAvailable(0);
            SoundFile* currentFile = tc->checkSampleAvailable(0);
            if (nextFile == currentFile)
                return;
        }
        m_smoother.speed = g_soundProperties->get(SoundProperties::AmbientIndoorObstructionSpeed);
        if (m_current)
        {
            if (fadeSeconds > 0.0f)
            {
                ISoundEvaluator* e = m_current->getVolumeEvaluator();
                if (!e || e == m_fadeIn || e == m_fadeOut)
                {
                    m_current->setVolumeEvaluator(m_fadeOut, &m_t);
                    m_current->setObstructionEvaluator(this);
                }
            }
        }
        m_next = sound;
        sound->addRef();
        if (fadeSeconds > 0.0f)
        {
            ISoundEvaluator* e = m_next->getVolumeEvaluator();
            if (!e || e == m_fadeIn || e == m_fadeOut)
            {
                m_next->setVolumeEvaluator(m_fadeIn, &m_t);
                m_next->setObstructionEvaluator(this);
            }
        }
        m_next->getTemplate()->checkSampleAvailable(0);
        m_next->play();
    }
    else
    {
        stopSlot(&m_current);
        stopSlot(&m_next);
    }
    if (m_current || m_next)
    {
        m_fadeStart = g_soundEngineInstance->m_frame;
        m_t = 0.0f;
        m_fadeEnd = bf2x87::lowWord(static_cast<std::int64_t>(m_fadeStart)
            - bf2x87::toIntTruncate(bf2x87::mul(bf2x87::wide(fadeSeconds), bf2x87::wide(-30.0f))));
    }
}

// [CHOSEN, not recovered] #16. Only borrow already loaded loops. Never
// load a new file, pick a random variant or replace a mod's evaluator.
static SoundFile* bedFile(Sound* sound)
{
    if (!sound || sound->getVolumeEvaluator()) return nullptr;
    SoundTemplate* t = sound->getTemplateImpl();
    if (!t->m_zoneReferences || t->getSampleCount()!=1 || t->getLoopCount()!=0) return nullptr;
    SoundFile* file = t->getSoundFile(0);
    return file && file->m_loaded ? file : nullptr;
}

void AmbientPlayer::dropLayer(int i)
{
    ISound* s=m_layers[i];
    m_layers[i]=nullptr;
    m_weights[i]=0;
    if (!s) return;
    s->forceStop();
    s->setObstructionEvaluator(nullptr);
    s->release();
}

void AmbientPlayer::dropLayers()
{
    dropLayer(0);
    dropLayer(1);
    m_lastBlend=-1;
}

float AmbientPlayer::gain(const ISound* sound) const
{
    if (sound==m_current) return (std::max)(0.0f,1.0f-m_weights[0]-m_weights[1]);
    for (int i=0;i<2;++i)
        if (sound==m_layers[i]) return m_weights[i];
    return 1.0f;
}

void AmbientPlayer::blend(Sound* primary, Sound* local, Sound* bed, float a, float b, float c, float fade)
{
    SoundFile* mainFile=bedFile(primary);
    if (!mainFile || m_next || m_pending || !m_current)
    {
        dropLayers();
        return;
    }
    // A removed or edited template must never retain a live secondary voice.
    for (int i=0;i<2;++i)
        if (m_layers[i] && !bedFile(static_cast<Sound*>(m_layers[i]))) dropLayer(i);
    // Keep the playheads when two nested zones exchange roles. A previously
    // inaudible primary can enter on top of a playing parent without a restart.
    if (primary!=m_current)
    {
        int slot=-1;
        if (secondary(primary))
            slot=m_layers[0]==primary ? 0 : 1;
        else if ((!m_layers[0] || !m_layers[1]) && (m_current==local || m_current==bed))
        {
            SoundFile* old=bedFile(static_cast<Sound*>(m_current));
            if (!old || old==mainFile || bedFile(static_cast<Sound*>(m_layers[0]))==mainFile ||
                bedFile(static_cast<Sound*>(m_layers[1]))==mainFile)
            {
                dropLayers();
                return;
            }
            slot=m_layers[0] ? 1 : 0;
            primary->addRef();
            primary->setObstructionEvaluator(this);
            primary->play();
        }
        if (slot<0) { dropLayers(); return; }
        const float carry=gain(m_current);
        m_weights[slot]=carry;
        m_layers[slot]=m_current;
        m_current=primary;
    }

    Sound* choices[2]={local,bed};
    const float exposure=1.0f-(std::min)(1.0f,(std::max)(0.0f,m_smoother.value));
    const float mix=(std::min)(1.0f,soundmix::value(soundmix::ZoneBlend))*exposure;
    float target[2]={0,0};
    const float amounts[2]={0.55f*b*mix,0.25f*c*mix};
    const float direct=0.2f+0.8f*a;
    for (int j=0;j<2;++j)
    {
        Sound* s=choices[j];
        SoundFile* file=bedFile(s);
        if (!file || file==mainFile || amounts[j]<=0.001f) continue;
        int slot=-1;
        for (int i=0;i<2;++i)
        {
            if (!m_layers[i]) slot=i;
            else if (bedFile(static_cast<Sound*>(m_layers[i]))==file) { slot=i; break; }
        }
        if (slot<0) continue; // wait until the outgoing loop is silent
        if (!m_layers[slot])
        {
            m_layers[slot]=s;
            s->addRef();
            s->setObstructionEvaluator(this);
            s->play();
            soundmix::count(soundmix::StatZoneLayers);
        }
        target[slot]=(std::max)(target[slot],amounts[j]);
    }

    const int frame=g_soundEngineInstance->m_frame;
    const int steps=m_lastBlend<0 || frame<m_lastBlend ? 1 : frame-m_lastBlend;
    m_lastBlend=frame;
    const float duration=(std::max)(2.0f,(std::min)(15.0f,fade*10.0f));
    const float rate=(std::min)(1.0f,steps/duration);
    const float sum=direct+target[0]+target[1];
    // One interpolation factor preserves the sum, including on reversals.
    for (int i=0;i<2;++i)
    {
        m_weights[i]+=rate*(target[i]/sum-m_weights[i]);
        if (m_layers[i] && !target[i] && m_weights[i]<0.001f) dropLayer(i);
    }
}

// A null sound means the engine's null sound (silence). While a fade is running
// the request waits behind it - only the latest one.
// BF2Audio.dll 0x10001480. Retail guards addRef even if the shared null sound is absent.
void AmbientPlayer::play(ISound* sound, float fadeSeconds)
{
    if (!sound)
        sound = g_nullSound;
    if (layered() && sound!=m_current) dropLayers();
    if (m_next)
    {
        // [CHOSEN, not recovered] #16. Turn back at a boundary without
        // restarting either loop. These two linear envelopes are complements.
        // Only reverse our own fades while the old bed is still audible.
        const int frame = g_soundEngineInstance->m_frame;
        if (sound && sound == m_current && sound != g_nullSound && m_next != g_nullSound &&
            fadeSeconds > 0 && frame >= m_fadeStart && frame < m_fadeEnd &&
            soundmix::enabled(soundmix::StableZones) && !g_soundEngineInstance->getInteractiveMode() &&
            !g_soundEngineInstance->m_triggers.getTrigger() && m_fadeIn && m_fadeOut &&
            m_current->getVolumeEvaluator() == m_fadeOut && m_next->getVolumeEvaluator() == m_fadeIn)
        {
            const std::int64_t mirror = 2 * static_cast<std::int64_t>(frame);
            if (mirror - m_fadeStart <= 2147483647 && mirror - m_fadeEnd >= -2147483648LL)
            {
                if (m_pending) m_pending->release();
                m_pending = 0;
                ISound* old = m_current;
                m_current = m_next;
                m_next = old;
                m_t = 1.0f - m_t;
                const int start = m_fadeStart;
                m_fadeStart = static_cast<int>(mirror - m_fadeEnd);
                m_fadeEnd = static_cast<int>(mirror - start);
                configureFade(m_current, false);
                configureFade(m_next, true);
                return;
            }
        }
        // [CHOSEN, not recovered] #16. A -> B, briefly request C, then return
        // to B before its fade ends. The queued C must not play at completion.
        if (sound == m_next && m_pending && soundmix::enabled(soundmix::StableZones))
        {
            m_pending->release();
            m_pending = 0;
        }
        queuePending(sound, fadeSeconds);
    }
    else
    {
        crossfadeTo(sound, fadeSeconds);
    }
}

// BF2Audio.dll 0x100014E0.
void AmbientPlayer::stopAll(float /*fadeSeconds - unused, as shipped*/)
{
    dropLayers();
    stopSlot(&m_current);
    stopSlot(&m_next);
    stopSlot(&m_pending);
    m_fadeEnd = -1;
    m_t = 0.0f;
    m_obstructionTarget = m_smoother.value = 0.0f;
}

// Advance the fade parameter; when the window ends, retire the old sound,
// promote the new one, and start the queued request if it differs. Then the indoor obstruction:
// zero for the current trigger zone or outdoors, the property's amount otherwise, smoothed.
// BF2Audio.dll 0x10001510: FILD/FIDIV at 0x10001590/0x10001598.
void AmbientPlayer::update()
{
    const int frame = g_soundEngineInstance->m_frame;
    if (m_fadeEnd >= 0)
    {
        if (frame < m_fadeEnd)
        {
            if (frame >= m_fadeStart)
                m_t = bf2x87::store(bf2x87::div(
                    bf2x87::wideExact(bf2x87::lowWord(static_cast<std::int64_t>(frame) - m_fadeStart)),
                    bf2x87::wideExact(bf2x87::lowWord(static_cast<std::int64_t>(m_fadeEnd) - m_fadeStart))));
        }
        else
        {
            if (m_current)
                stopSlot(&m_current);
            if (m_next)
            {
                ISound* n = m_next;
                m_current = n;
                m_next = 0;
                finishFade(n);
            }
            m_fadeEnd = -1;
            m_t = 0.0f;
            if (m_pending)
            {
                if (m_pending != m_current)
                    crossfadeTo(m_pending, m_pendingFade);
                m_pending->release();
                m_pending = 0;
            }
        }
    }
    const bool indoors = g_soundEngineInstance->getListenerReverb() > 0.0f
                      || g_soundProperties->get(SoundProperties::Listener3dObstruction) > 0.0f;
    if ((ISound*) g_soundEngineInstance->m_triggers.getTrigger() == m_current || !indoors)
    {
        m_obstructionTarget = 0.0f;
        m_smoother.update(1);
    }
    else
    {
        m_obstructionTarget = g_soundProperties->get(SoundProperties::AmbientIndoorObstruction);
        m_smoother.update(1);
    }
}

} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_BF2AUDIO
