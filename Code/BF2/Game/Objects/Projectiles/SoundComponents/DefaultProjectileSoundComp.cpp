// Projectile flight and impact sound handling.

#include "DefaultProjectileSoundComp.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

#include "../ProjectileCompTemplates.h"
#include "../../Base/SimpleObjectTemplate.h"
#include "../../IObject.h"
#include "../../IObjectTemplate.h"
#include "../../../../Core/Ids.h"
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../../Sound/ISoundNode.h"
#include "../../../../Sound/NullSound.h"
#include "../../../../Sound/SoundObjectTemplate.h"
#if !DEDICATED
#include "../../ObjectLayoutAccess.h"
#include "../../../../Physics/IPhysicsNode.h"
#include "../../../../Physics/BasicPhysicsSystem.h"
#include "../../../../Sound/ApproachTiming.h"
#endif

namespace dice {
namespace hfe {
namespace world {

namespace {

// THE sound name, and it is the only string this class touches. A projectile template with no
// sound registered under "Looping" gets a null sound and every body below becomes a no-op.
const char* const kLoopingSoundName = "Looping";

} // namespace

// Construction / destruction - 0x82923D0 / 0x8292450, 62 B each.
// The destructor releases the sound but does not null it; the object is going away, so the
// shipped code does not bother. Reproduced.
DefaultProjectileSoundComp::DefaultProjectileSoundComp(
        DefaultProjectileSoundCompTemplate* objectTemplate)
    : m_refCount(1)
    , m_sound(0)
    , m_template(objectTemplate)
{
    ProjectileComp::m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
#if !DEDICATED
    m_impact.x = m_impact.y = m_impact.z = 0.0f;
    m_listenerOffset = m_impact;
    m_offsetKnown = m_listenerRides = false;
    m_untilImpact = -1.0f;
    m_untilPrediction = 0.0f;
    m_decided = m_loopStarted = m_loopLeaves = false;
    m_trace = Trace();
#endif
}

// BF2.exe 0x00619780; dedicated PE 0x005B8C50: deleting form with member/base cleanup inlined.
DefaultProjectileSoundComp::~DefaultProjectileSoundComp()
{
    if (m_sound)
        m_sound->release();
}

void DefaultProjectileSoundComp::addRef() { ++m_refCount; }
int  DefaultProjectileSoundComp::getRef() { return m_refCount; }

int DefaultProjectileSoundComp::release()
{
    const int remaining = m_refCount - 1;
    const bool last = (m_refCount == 1);
    m_refCount = remaining;
    if (last && this)
        delete this;
    return remaining;
}

// . Two ids to the primary pointer, two to the +0x10 face.
void* DefaultProjectileSoundComp::queryInterface(unsigned int iid) const
{
    DefaultProjectileSoundComp* const self = const_cast<DefaultProjectileSoundComp*>(this);

    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IProjectileComp || iid == IID_IProjectileSoundComp)
        return static_cast<IProjectileSoundComp*>(self);
    return 0;
}

unsigned int DefaultProjectileSoundComp::getInterfaceID() const
{
    return IID_IProjectileSoundComp;
}

// Both inert in the shipped image. The sound is driven by the engine through the ISoundNode this
// component bound to it, not by a per-tick call from here.
// [CHOSEN, not recovered] docs/retail-fixes.md: Sounds timed on an approach. Those need the ticks.
bool DefaultProjectileSoundComp::hasUpdate() const
{
#if !DEDICATED
    return m_template->timing.used();
#else
    return false;
#endif
}
// [CHOSEN, not recovered] The projectile calls this one itself, for the timed sounds only.
void DefaultProjectileSoundComp::updateComponent(float dt, unsigned int)
{
#if !DEDICATED
    const DefaultProjectileSoundCompTemplate::Timing& timing = m_template->timing;
    if (!m_initObject || !timing.used())
        return;
    IPhysicsNode* const node =
        static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(m_initObject));
    if (!node)
        return;
    const Vec3 velocity = node->getPositionalSpeed();
    const Vec3 position = m_initObject->getAbsolutePosition();
    m_trace.age += dt;
    if (m_incoming.isPlaying())
        m_trace.heard += dt;
    if (m_sound && m_sound->isPlaying())
        m_trace.loopHeard = true;

    if (timing.incomingPeak > 0.0f)
    {
        Vec3 listener = { 0.0f, 0.0f, 0.0f };
        const bool heard = listenerPosition(listener);
        m_untilImpact -= dt;
        m_untilPrediction -= dt;
        if (m_untilPrediction <= 0.0f)
        {
            m_untilPrediction = 0.25f;
            const float gravity = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()
                                * node->getGravityModifier();
            const Vec3 offset = { listener.x - position.x, listener.y - position.y, listener.z - position.z };
            const float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
            m_listenerRides  = heard && m_offsetKnown
                            && approach::travelsAlong(offset, m_listenerOffset, speed, 0.25f);
            m_listenerOffset = offset;
            m_offsetKnown    = heard;
            if (!m_decided && !predictImpact(m_initObject, static_cast<GenericProjectile*>(m_initObject)->getLauncherVehicle(),
                               velocity, gravity, m_untilImpact, m_impact))
                m_untilImpact = -1.0f;
            ++m_trace.predictions;
            if (!m_decided && m_untilImpact < 0.0f)
                ++m_trace.misses;
        }
        if (!m_decided && m_untilImpact >= 0.0f && !heard)
            ++m_trace.deaf;                                                     // [TEMP]
        if (!m_decided && m_untilImpact >= 0.0f && heard)
        {
            // A listener that flies along is at the impact when the shell is.
            const Vec3& from  = m_listenerRides ? position : m_impact;
            const Vec3 source = { from.x - listener.x, from.y - listener.y, from.z - listener.z };
            const float distance = std::sqrt(source.x * source.x + source.y * source.y + source.z * source.z);
            const float wait = approach::startsIn(m_untilImpact, timing.incomingPeak, blastDelay(distance),
                                                  soundDelay(distance));
            if (m_trace.closest <= 0.0f || distance < m_trace.closest)
                m_trace.closest = distance;
            if (!m_trace.inside && distance <= timing.incomingRadius)          // [TEMP]
            {
                m_trace.inside     = true;
                m_trace.insideWait = wait;
                m_trace.insideAge  = m_trace.age;
            }
            // Asked again until the impact: the listener may come close in the meantime, or the sound
            // engine have no voice for it at first.
            if (distance <= timing.incomingRadius && approach::startsNow(wait, timing.incomingPeak))
            {
                const SimpleObjectTemplate* const owner = static_cast<const SimpleObjectTemplate*>(
                    object_detail::LayoutAccess::objectTemplate(m_initObject));
                m_decided = m_incoming.start(owner, "Incoming", m_initObject, from, -wait);
                if (m_decided)
                {
                    m_loopLeaves = timing.loopFadeOut > 0.0f;
                    m_trace.startDistance = distance;
                    m_trace.startWait     = wait;
                }
                else
                    ++m_trace.refused;
            }
        }
    }
    if (m_decided && m_listenerRides)
    {
        m_incoming.place(position);
        if (const Vec3* own = listenerVelocity())
            m_incoming.setVelocity(*own);               // no Doppler shift between the two
    }
    else if (m_decided)
    {
        const Vec3 still = { 0.0f, 0.0f, 0.0f };
        m_incoming.setVelocity(still);
        // Heard from where the shell comes, but no farther than sixty metres from the impact: at its
        // true place it would be out of earshot until the last moment.
        const Vec3 away = { position.x - m_impact.x, position.y - m_impact.y, position.z - m_impact.z };
        const float length = std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z);
        const float scale  = length > 60.0f ? 60.0f / length : 1.0f;
        const Vec3 from = { m_impact.x + away.x * scale, m_impact.y + away.y * scale, m_impact.z + away.z * scale };
        m_incoming.place(from);
    }

    if (!m_sound)
        return;
    if (!m_loopStarted && !m_loopLeaves && velocity.y <= 0.0f)
        startLoop();
    if (m_loopStarted)
    {
        const float seconds = m_loopLeaves ? timing.loopFadeOut : timing.loopFadeIn;
        m_loopGain.m_scale = approach::fade(m_loopGain.m_scale, !m_loopLeaves, seconds, dt);
        if (m_loopLeaves && m_loopGain.m_scale <= 0.0f && m_sound->isPlaying())
            m_sound->stop();
    }
#else
    (void) dt;
#endif
}

#if !DEDICATED
void DefaultProjectileSoundComp::startLoop()
{
    const DefaultProjectileSoundCompTemplate::Timing& timing = m_template->timing;
    m_loopStarted = true;
    m_loopGain.m_sound = m_sound;
    m_loopGain.m_scale = timing.loopOnDescent && timing.loopFadeIn > 0.0f ? 0.0f : 1.0f;
    m_sound->setVolumeEvaluator(&m_loopGain, 0);
    m_sound->play();
}
#endif

#if !DEDICATED
void DefaultProjectileSoundComp::writeTrace() const
{
    static std::FILE* const log = std::getenv("BF2_SOUND_LOG") ? std::fopen("SoundTimed.log", "w") : 0;
    if (!log || !m_initObject)
        return;
    const DefaultProjectileSoundCompTemplate::Timing& timing = m_template->timing;
    std::fprintf(log, "%s flight=%.1f predictions=%d misses=%d closest=%.0f/%.0f rides=%d incoming=%s at=%.0fm "
                 "skip=%.1f refused=%d heard=%.1fs loop=%s inside=%s wait=%.2f age=%.1f deaf=%d peak=%.2f\n",
                 m_initObject->getTemplate()->getName().c_str(), m_trace.age, m_trace.predictions, m_trace.misses,
                 m_trace.closest, timing.incomingRadius, m_listenerRides ? 1 : 0, m_decided ? "started" : "no",
                 m_trace.startDistance, -m_trace.startWait, m_trace.refused, m_trace.heard,
                 !m_sound ? "none" : m_trace.loopHeard ? "played" : m_loopStarted ? "refused" : "no",
                 m_trace.inside ? "yes" : "no", m_trace.insideWait, m_trace.insideAge, m_trace.deaf,
                 timing.incomingPeak);
    std::fflush(log);
}
#endif

// initSoundComp - 0x8292520, 158 B. THE whole class, really: fetch the "Looping" sound off the
// projectile's own template and bind it to the projectile's ISoundNode face.
// THE owner passed TO createSoundFromTemplate IS m_initObject - the projectile - and so is the
// node. Two different uses of the same pointer, one as an owner and one as a motion source, and
// the ELF derives the second by adding the ISoundNode base offset to the first.
// A NULL projectile yields A NULL node, not a crash: the shipped code cmovs the offset away when
// the object pointer is zero. Reproduced by the conditional below.
void DefaultProjectileSoundComp::initSoundComp(const SimpleObjectTemplate* soundTemplate)
{
    const std::string name(kLoopingSoundName);
    m_sound = static_cast<ISound*>(
        soundTemplate->createSoundFromTemplate(name, m_initObject));

    if (m_sound)
    {
        ISoundNode* const node = m_initObject
            ? static_cast<ISoundNode*>(static_cast<GenericProjectile*>(m_initObject))
            : 0;
        m_sound->setParent(node);
    }
}

void DefaultProjectileSoundComp::activate()
{
#if !DEDICATED
    if (m_template->timing.used())
    {
        m_incoming.letGo();
        m_untilImpact = -1.0f;
        m_untilPrediction = 0.0f;
        m_decided = m_loopStarted = m_loopLeaves = false;
        m_offsetKnown = m_listenerRides = false;
        m_trace = Trace();
        if (m_sound && !m_template->timing.loopOnDescent)
            startLoop();
        return;
    }
#endif
    if (m_sound)
        m_sound->play();
}

void DefaultProjectileSoundComp::reset()
{
#if !DEDICATED
    if (m_template->timing.used())
        writeTrace();
    m_incoming.letGo();                 // its last tenths of a second sound where the shell landed
#endif
    if (m_sound)
        m_sound->stop();
}

// DefaultProjectileSoundCompTemplate - complete 12-slot template contract.
// ELF: ctor 0x8292600, createComponent 0x8292640, setTemplate 0x8292670, initTemplates
// makeScript 0x8292780, quartet/ids/hooks 0x8293030..0x8293140.
// PE cross-check: initTemplates 0x5B89D0. It reaches the same "Looping" child through the active
// SimpleObjectTemplate and applies the same three ISoundTemplate operations in the same order.

// BF2.exe 0x00619840; bf2_w32ded.exe 0x005B8B90.
DefaultProjectileSoundCompTemplate::DefaultProjectileSoundCompTemplate()
    : m_refCount(1)
{
}

void DefaultProjectileSoundCompTemplate::addRef() { ++m_refCount; }
int DefaultProjectileSoundCompTemplate::getRef() { return m_refCount; }

int DefaultProjectileSoundCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        ::operator delete(this);
    return remaining;
}

void* DefaultProjectileSoundCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultProjectileSoundCompTemplate* const self =
        const_cast<DefaultProjectileSoundCompTemplate*>(this);
    if (iid == IID_IBase
        || iid == IID_IObjectTemplateComponent
        || iid == IID_IProjectileCompTemplate)
    {
        return self;
    }
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultProjectileSoundCompTemplate::getClassID() const
{
    return CID_DefaultProjectileSoundCompTemplate;
}

unsigned int DefaultProjectileSoundCompTemplate::getInterfaceID()
{
    return IID_IProjectileSoundCompTemplate;
}

IObjectComponent* DefaultProjectileSoundCompTemplate::createComponent()
{
    return new DefaultProjectileSoundComp(this);
}

void DefaultProjectileSoundCompTemplate::objectCreated(IObject*) {}
void DefaultProjectileSoundCompTemplate::objectDestroyed(IObject*) {}

void DefaultProjectileSoundCompTemplate::setTemplate(IObjectTemplate* objectTemplate)
{
    initTemplates(static_cast<SimpleObjectTemplate*>(objectTemplate), 0u);
}

void DefaultProjectileSoundCompTemplate::initTemplates(
    SimpleObjectTemplate* objectTemplate, unsigned int)
{
    const IObjectTemplate* const active = objectTemplateManager->getActiveObjectTemplate();
    SoundObjectTemplate* const looping = static_cast<SoundObjectTemplate*>(
        objectTemplate->addSoundTemplate(std::string(kLoopingSoundName)));
    looping->impl()->setIs3dSound(true);
    looping->impl()->setLoopCount(0);
    looping->impl()->setMinDistance(0.5f);
    objectTemplateManager->setActiveObjectTemplate(active);
}

void* DefaultProjectileSoundCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == getClassID() ? this : 0;
}

bool DefaultProjectileSoundCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    // [CHOSEN, not recovered] docs/retail-fixes.md: Sounds timed on an approach.
    if (timing.used())
    {
        if (timing.incomingPeak > 0.0f)
            script << "ObjectTemplate.projSound.incomingPeak " << timing.incomingPeak << std::endl
                   << "ObjectTemplate.projSound.incomingRadius " << timing.incomingRadius << std::endl;
        if (timing.loopOnDescent)
            script << "ObjectTemplate.projSound.loopOnDescent 1" << std::endl;
        script << "ObjectTemplate.projSound.loopFadeIn " << timing.loopFadeIn << std::endl
               << "ObjectTemplate.projSound.loopFadeOut " << timing.loopFadeOut << std::endl;
    }
    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
