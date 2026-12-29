// Path: attested by BF2.exe 0x642DFA: Game/Objects/Fx/EffectBundle.cpp.
// Runtime recovered from complete client PE 0x641360..0x643632 and symbolized ELF

#include "EffectBundle.h"
#include "../../Effects/EffectRounds.h"
#include "../Projectiles/SmokeClouds.h"          // [CHOSEN, not recovered] docs/smoke-volume.md
#include "../../Effects/EffectEngine.h"        // [CHOSEN, not recovered] docs/effects.md
#include "../../../RendMisc/EffectLines.h"
#include "../../Lamps/FireLamps.h"             // [CHOSEN, not recovered] docs/lamps.md
#include "../Base/Wreck.h"
#include "EffectMotionArithmetic.h"
#include "../../../Platform/X87Compat.h"
#include "../ActiveObjectArithmetic.h"
#include "EffectBundleTemplate.h"
#include "ParticleSystemTemplates.h"
#include "Emitter.h"                                  // init's LOD cap - Emitter::m_lodDistance
#include "../TemplateLeaves.h"
#include "../ObjectLayoutAccess.h"
#include "../Visual/LightSource.h"                    // [CHOSEN, not recovered] scaleLamps
#include "../Visual/LightSourceTemplate.h"
#include "../GeometryPartAccess.h"
#include "../IPlayer.h"
#include "../Game/EngineBase.h"
#include "../GameLogicComp/FunctionalDamage.h" // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
#include "../../../Core/ClassManager.h"
#include "../../../Core/Debug.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../../Sound/NullSound.h"
#include "../../../Sound/SoundEngine/SoundCategory.h"
#include "../../Main/Game.h"
#include "FxTrace.h"                                  // [TEMP] BF2_TRACE_FX - the timed-bundle path
#include <cmath>
#include <cfloat>
#include <cstring>

namespace dice { namespace hfe {
extern ClassManager* classManager;
#if DEDICATED
// Native carrier for Random::getNormal's extended return; shared float cache.
bf2x87::Real randomNormalExtended(Random& random);
#endif
namespace world {
bool g_effectsDisabled = false;
extern IBase* heightmapCluster;

bool EffectBundleTemplate::physicsUsed() const
{
    return m_byte338 || effectPropertiesUsed(); // short-circuit retained
}

namespace {
typedef object_detail::LayoutAccess L;
IPhysicsNode* physics(IObject* object)
{
    return static_cast<IPhysicsNode*>(L::physicsNode(object));
}
IHeightmapCluster* heights() { return static_cast<IHeightmapCluster*>(heightmapCluster); }
geom::IParticleSystemManager* particleManager()
{
    return static_cast<geom::IParticleSystemManager*>(classManager->getSingleton("ParticleSystemManager"));
}
float length(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::store(effect_motion_arithmetic::length(value));
#elif DEDICATED
    // ELF 0x081FB3ED..0x081FB418: extended products, sum and square root.
    using namespace bf2x87;
    return store(squareRoot(add(add(mul(wide(value.y), wide(value.y)),
                                    mul(wide(value.x), wide(value.x))),
                                mul(wide(value.z), wide(value.z)))));
#else
    return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
#endif
}
void normalize(Vec3& value)
{
#if DEDICATED
    using namespace bf2x87;
    // ELF 0x081FA197..0x081FA277: only squared-1 spills before the tests;
    // the reciprocal stays extended through all three component stores.
    const Real squared = add(add(mul(wide(value.y), wide(value.y)),
                                 mul(wide(value.x), wide(value.x))),
                             mul(wide(value.z), wide(value.z)));
    // JA at 0x081FA1DE skips only an ordered epsilon > abs(squared-1).
    if (!quietGreater(wide(FLT_EPSILON), wide(std::fabs(store(sub(squared, wide(1.0f)))))))
    {
        if (quietLess(bf2x87::abs(squared), wide(FLT_EPSILON)))
            value = Vec3{0, 0, 0};
        else
        {
#if !defined(_MSC_VER)
            const Real inverse = div(wide(1.0f), rootFloat(squared));
#else
            const Real inverse = div(wide(1.0f), squareRoot(squared));
#endif
            value.x = store(mul(wide(value.x), inverse));
            value.y = store(mul(wide(value.y), inverse));
            value.z = store(mul(wide(value.z), inverse));
        }
    }
#else
    const float squared = value.x * value.x + value.y * value.y + value.z * value.z;
    if (std::fabs(squared - 1.0f) >= FLT_EPSILON)
    {
        if (std::fabs(squared) < FLT_EPSILON)
            value = Vec3{0, 0, 0};
        else
        {
            const float inverse = 1.0f / std::sqrt(squared);
            value.x *= inverse; value.y *= inverse; value.z *= inverse;
        }
    }
#endif
}
float unitRandom()
{
    // sign draw / Random helpers: signed shift after setting bit 7.
    return static_cast<float>((static_cast<int>(Rand.getRaw() | 0x80u) >> 7) + 1)
        * 0.000000059604645f;
}
#if DEDICATED
using DistributionValue = bf2x87::Real;
#else
using DistributionValue = float;
#endif
DistributionValue sampleValue(const RandomDistribution& distribution)
{
    // BF2.exe 0x5E74B0..0x5E7508 draws the relative sign before the sample.
#if !DEDICATED
    const float sign = distribution.relative && unitRandom() <= 0.5f ? -1.0f : 1.0f;
#endif
    DistributionValue result;
    switch (distribution.distribution)
    {
    case CRD_NONE: result = distribution.value; break;
    case CRD_UNIFORM:
#if DEDICATED
        // ELF 0x081F942A..0x081F944B (C1 twin 0x081F987A): one final store.
        result = bf2x87::add(bf2x87::mul(
            bf2x87::sub(bf2x87::wide(distribution.variation), bf2x87::wide(distribution.value)),
            bf2x87::wide(unitRandom())), bf2x87::wide(distribution.value));
#else
        result = distribution.value + (distribution.variation - distribution.value) * unitRandom();
#endif
        break;
    case CRD_EXPONENTIAL:
#if DEDICATED
        // ELF 0x081F9400..0x081F9408: float argument; live library return through FMUL.
        result = bf2x87::mul(-bf2x87::wide(distribution.value), bf2x87::wide(
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libLogf // ELF calls 081F9325 / 081F9403 / 081F9775 / 081F9853 / 081FC278 / 081FC396
#else
std::log
#endif
(unitRandom())));
#else
        // BF2.exe 0x00642587 / 0x00642CC8 -> 0x005E7360.
        result = static_cast<float>(-static_cast<double>(distribution.value)
            * std::log(static_cast<double>(unitRandom())));
#endif
        break;
    case CRD_NORMAL:
#if DEDICATED
        // ELF 0x081F93BF/0x081F93C2 keeps the normal product before addition.
        result = bf2x87::add(
            bf2x87::mul(randomNormalExtended(Rand), bf2x87::wide(distribution.variation)),
            bf2x87::wide(distribution.value));
#else
        result = distribution.value + Rand.getNormal() * distribution.variation;
#endif
        break;
    default: result = 0.0f; break;
    }
#if DEDICATED
    if (distribution.relative)
    {
        // ELF C2 0x081F9130/0x081F913A (C1 +0x450), and age scale
        // 0x081FBF50/0x081FBF5D: store the sample before drawing its sign.
        const float sampled = bf2x87::store(result);
        return bf2x87::wide(unitRandom() <= 0.5f ? -sampled : sampled);
    }
    return result;
#else
    return result * sign;
#endif
}
float sample(const RandomDistribution& distribution)
{
#if DEDICATED
    return bf2x87::store(sampleValue(distribution));
#else
    return sampleValue(distribution);
#endif
}
float geometryFov(void* geometry)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    typedef float (__thiscall* Function)(void*);
#else
    typedef float (*Function)(void*);
#endif
    // BF2.exe 0x64160E / ELF 0x81FA5D0: float-returning geometry slot +14/+18.
    return geometry_part::slot<Function>(geometry, 0x14, 0x18)(geometry);
}
}

// The dedicated ELF factory (0x081FBE00) remains in EffectBundleTemplate.cpp.
// The runtime class below exists in that image even though this factory refuses it.
#if !DEDICATED
IObject* EffectBundleTemplate::createObject() const
{
    if (isDedicated())
        return 0;
    bool meshes = false, unseen = false;                                // [CHOSEN, not recovered] docs/effects.md
    if (IObjectTemplate* const other = effects::insteadOf(*this, meshes, unseen))
    {
        IObject* const made = other->createObject();
        if (made && other->getClassID() == CID_EffectBundleTemplate)
            static_cast<EffectBundle*>(made)->standFor(this, meshes);
        return made;
    }
    if ((getFlags() & 0x20) == 0)
        preCacheGeoms();
    EffectBundle* const made = new EffectBundle(this);
#if !DEDICATED
    if (unseen) made->hide();
#endif
    return made;
}
#endif
// ELF 0x081FBDF0 is empty in the dedicated image; BF2.exe 0x006417B0 warms client meshes.
void EffectBundleTemplate::preCacheGeoms() const
{
#if !DEDICATED
    if (!isDedicated())
        for (std::vector<TemplateInfo*>::const_iterator i = m_templateInfos.begin(); i != m_templateInfos.end(); ++i)
        {
            IObjectTemplate* child = objectTemplateManager->getTemplate((*i)->m_templateName);
            if (child && child->getClassID() == CID_MeshParticleSystemTemplate)
                child->preCache();
        }
#endif
}
void EffectBundleTemplate::addBundleInstances(EffectBundle* bundle) const
{
    geom::IParticleSystemManager* manager = particleManager();
    if (!isDedicated() || manager)
    {
        const float ageScale = sample(m_dist2F4);
#if !DEDICATED
        // [CHOSEN, not recovered] docs/effects.md, fx.scale: of this effect and of those that it is a part of.
        float scale = effects::scaleOf(getName());
        for (IObject* over = bundle->getParent(); over && L::objectTemplate(over)->getClassID() == CID_EffectBundleTemplate; over = over->getParent())
            scale *= effects::scaleOf(L::objectTemplate(over)->getName());
        const effects::Large large(scale);
        bundle->scaleLamps(scale);
        bool walled = false;                                    // fx.walls: some part of it stays on this side of a wall
#endif
        for (std::vector<TemplateInfo*>::const_iterator i = m_templateInfos.begin(); i != m_templateInfos.end(); ++i)
        {
            IObjectTemplate* child = objectTemplateManager->getTemplate((*i)->m_templateName);
            if (child)
            {
                const unsigned int cid = child->getClassID();
                if (cid == CID_SpriteParticleSystemTemplate || cid == CID_MeshParticleSystemTemplate ||
                    cid == CID_TrailSystemTemplate || cid == CID_ParticleSystemEmitterTemplate ||
                    cid == CID_NonScreenAlignedParticleSystemTemplate)
                {
                    ParticleSystemTemplateBase* system = static_cast<ParticleSystemTemplateBase*>(child);
                    geom::IParticleSystemInstance* instance = manager->createInstance(system->m_impl);
                    // [TEMP] [RETIRE-WHEN: fx-explosion-diagnosed] - FxTrace.h
                    if (!instance)
                        BF2_FX_TRACE("addBundleInstances: %s child %s (cid %u) impl=%d -> createInstance NULL",
                                     getName().c_str(), (*i)->m_templateName.c_str(), cid,
                                     system->m_impl ? 1 : 0);
                    if (instance)
                    {
                        unsigned char viewMask = system->m_byte40 ? 1 : 0;
                        if (system->m_byte41) viewMask |= 2;
#if !DEDICATED
                        Mat4 place = (*i)->m_transformation;    // [CHOSEN, not recovered] docs/effects.md
                        for (int k = 12; k < 15 && scale != 1.0f; ++k) place.m[k] *= scale;
                        const EffectLines* const lines = effects::linesOf((*i)->m_templateName);
                        if (lines && lines->walls > 0.0f)
                        {
                            const float share = effects::partOfWay(*bundle, place.m + 12);
                            for (int k = 12; k < 15 && share != 1.0f; ++k) place.m[k] *= share;
                            walled = true;
                        }
                        instance->reserved14(&place);
#else
                        instance->reserved14(&(*i)->m_transformation);
#endif
                        bundle->addParticleSystemInstance(instance, viewMask);
#if DEDICATED && !defined(_MSC_VER)
                        instance->reserved30(bf2x87::store(bf2x87::mul(bf2x87::wide(instance->reserved31()),bf2x87::wide(ageScale))));
#else
                        instance->reserved30(instance->reserved31() * ageScale);
#endif
                        instance->setEffectController(bundle ? static_cast<IEffectController*>(bundle) : 0);
                    }
                }
            }
            else
                Debug(DebugTypeError, "Game/Objects/Fx/EffectBundle.cpp", 1274, "")
                    << getName() << " addBundleChilds() template not found:" << (*i)->m_templateName;
        }
#if !DEDICATED
        // [CHOSEN, not recovered] docs/effects.md: its light comes from where its fire is.
        for (IObject* child = walled || scale != 1.0f ? bundle->getChild() : 0; child; child = child->getSibling())
        {
            const int id = static_cast<signed char>(child->getChildId());
            if (L::objectTemplate(child)->getClassID() != CID_LightSourceTemplate || id < 0 || id >= static_cast<int>(m_templateInfos.size()))
                continue;
            Mat4 place = m_templateInfos[id]->m_transformation;
            for (int k = 12; k < 15; ++k) place.m[k] *= scale;
            const float share = walled ? effects::partOfWay(*bundle, place.m + 12) : 1.0f;
            for (int k = 12; k < 15; ++k) place.m[k] *= share;
            child->setRelativeTransformation(place);
        }
#endif
    }
}

#if !DEDICATED
// [CHOSEN, not recovered] docs/effects.md
void EffectBundleTemplate::addMeshInstances(EffectBundle* bundle) const
{
    geom::IParticleSystemManager* const manager = particleManager();
    for (std::vector<TemplateInfo*>::const_iterator i = m_templateInfos.begin(); manager && i != m_templateInfos.end(); ++i)
    {
        IObjectTemplate* const child = objectTemplateManager->getTemplate((*i)->m_templateName);
        if (!child || child->getClassID() != CID_MeshParticleSystemTemplate)
            continue;
        ParticleSystemTemplateBase* const system = static_cast<ParticleSystemTemplateBase*>(child);
        geom::IParticleSystemInstance* const instance = manager->createInstance(system->m_impl);
        if (!instance)
            continue;
        instance->reserved14(&(*i)->m_transformation);
        bundle->addParticleSystemInstance(instance, static_cast<unsigned char>((system->m_byte40 ? 1 : 0) | (system->m_byte41 ? 2 : 0)));
        instance->setEffectController(static_cast<IEffectController*>(bundle));
    }
}

// Light reaches farther from a larger fire, but not as many times as far.
void EffectBundle::scaleLamps(float scale)
{
    if (scale == 1.0f)
        return;
    for (IObject* child = getChild(); child; child = child->getSibling())
        if (L::objectTemplate(child)->getClassID() == CID_LightSourceTemplate)
        {
            const LightSourceTemplate* const made = static_cast<const LightSourceTemplate*>(L::objectTemplate(child));
            LightSource* const lamp = static_cast<LightSource*>(child);
            const float far = std::pow(scale, 0.6f);
            lamp->setAttenuationRange1(made->getAttenuationRange1() * far);
            lamp->setAttenuationRange2(made->getAttenuationRange2() * far);
        }
}

static bool isSeen(unsigned int cid)
{
    return cid == CID_SpriteParticleSystemTemplate || cid == CID_NonScreenAlignedParticleSystemTemplate || cid == CID_TrailSystemTemplate || cid == CID_MeshParticleSystemTemplate
        || cid == CID_ParticleSystemEmitterTemplate || cid == CID_EmitterTemplate || cid == CID_LightSourceTemplate || cid == CID_DecalTemplate;
}

bool EffectBundleTemplate::nothingToSee() const
{
    for (std::vector<TemplateInfo*>::const_iterator i = m_templateInfos.begin(); i != m_templateInfos.end(); ++i)
    {
        IObjectTemplate* const child = objectTemplateManager->getTemplate((*i)->m_templateName);
        if (!child || child == this)
            continue;
        const unsigned int cid = child->getClassID();
        if (isSeen(cid) || (cid == CID_EffectBundleTemplate && !static_cast<const EffectBundleTemplate*>(child)->nothingToSee()))
            return false;
    }
    return true;
}

// Once its own parts are there: those of the old one that are no pictures. Sounds have effects of their own in many mods, one for each distance.
void EffectBundle::keepOfOld()
{
    bool acts = false;
    for (const auto* const part : m_old->m_templateInfos)
    {
        IObjectTemplate* const made = objectTemplateManager->getTemplate(part->m_templateName);
        if (!made || made == m_old || isSeen(made->getClassID()) || (made->getClassID() == CID_EffectBundleTemplate && !static_cast<const EffectBundleTemplate*>(made)->nothingToSee()))
            continue;
        IObject* const child = made->createObject();        // 0 for a sound: that one is taken by standFor
        if (!child)
            continue;
        child->setChildId(0);                               // it begins and ends with the others
        addChild(child);
        child->setRelativeTransformation(part->m_transformation);
        child->init();
        acts = true;
    }
    if (acts) lives(sample(m_old->m_dist2E0));              // what heals, burns or supplies does it as long as it always did
}

// What an explosion shows is shown by another effect: this one keeps its sounds, those of its parts, and what does something in the game.
void EffectBundle::dropSeen()
{
    m_unseen = true;
    for (IObject* child = getChild(); child; )
    {
        IObject* const next = child->getSibling();
        const unsigned int cid = L::objectTemplate(child)->getClassID();
        if (cid == CID_EffectBundleTemplate)
            static_cast<EffectBundle*>(child)->dropSeen();
        else if (isSeen(cid))
        {
            removeChild(child);
            objectManager->destroyObject(child);
        }
        child = next;
    }
}

void EffectBundle::lives(float seconds)
{
    const EffectBundleTemplate* const made = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    m_timeToLive = seconds;
    m_keepUpdating = seconds > 0.0f || made->m_field2D8 >= 0.0f || made->physicsUsed();         // as the constructor does
    if (!m_keepUpdating) return;
    updateFlags(0, 1);
    updateFlags(0x800, 0);
}

void EffectBundle::standFor(const EffectBundleTemplate* old, bool meshes)
{
    m_old = old;
    m_oldMeshes = meshes;
    // A fire of half a minute is not one that burns until it is told to stop, nor the other way round. Of two that end by themselves the longer one counts: the smoke of a new one may stay.
    const float before = sample(old->m_dist2E0);
    if ((before > 0.0f) != (m_timeToLive > 0.0f) || before > m_timeToLive) lives(before);
    if (m_startSound)
        return;
    m_startSound = static_cast<ISound*>(old->createSoundFromTemplate("Start", this));
    if (m_startSound)
    {
        m_startSound->setParent(this);
        m_startSound->setVolumeEvaluator(0, &m_soundIntensity);
        m_startSound->setPitchEvaluator(0, &m_soundIntensity);
    }
}
#endif

EffectBundle::EffectBundle(const EffectBundleTemplate* objectTemplate)
    : Bundle(objectTemplate), m_startOnNextUpdate(false), m_keepUpdating(false),
      m_effectsPlaying(false), m_numEmittersPlaying(0),
#if !DEDICATED
      m_timeToLive(sample(objectTemplate->m_dist2E0)),
#endif
      m_startSound(0), m_paused(false), m_speed{0, 0, 0}, m_hasSpeed(false),
      m_maxAcceleration(0), m_overrideTimeToLive(false), m_soundIntensity(0),
      m_fovOverride(false), m_firstPerson(false)
{
#if DEDICATED
    // ELF C1 0x081F95DE/0x081F95EC (C2 0x081F918E/0x081F919C):
    // FSTS publishes the float TTL but the subsequent comparison retains ST(0).
    const bf2x87::Real timeToLive = sampleValue(objectTemplate->m_dist2E0);
    m_timeToLive = bf2x87::store(timeToLive);
    if (bf2x87::quietGreater(timeToLive, bf2x87::wide(0.0f)) || objectTemplate->m_field2D8 >= 0.0f || objectTemplate->physicsUsed())
#else
    if (m_timeToLive > 0.0f || objectTemplate->m_field2D8 >= 0.0f || objectTemplate->physicsUsed())
#endif
    {
        Object::updateFlags(0x800, 0);
        m_keepUpdating = true;
    }
    else
        Object::updateFlags(1, 0);
    m_startSound = static_cast<ISound*>(objectTemplate->createSoundFromTemplate("Start", this));
    if (m_startSound)
    {
        m_startSound->setParent(this);
        m_startSound->setVolumeEvaluator(0, &m_soundIntensity);
        m_startSound->setPitchEvaluator(0, &m_soundIntensity);
    }
}
EffectBundle::~EffectBundle()
{
#if !DEDICATED
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#3
    auto& effects=wreck::registry<Vec3>().effects;
    if (!effects.empty()) effects.erase(static_cast<IObject*>(this));
    lamps::fireEnds(*this);                                             // [CHOSEN, not recovered] docs/lamps.md
#endif
    removeInstances();
    if (m_startSound)
    {
        m_startSound->setVolumeEvaluator(0, 0);
        m_startSound->setPitchEvaluator(0, 0);
        m_startSound->release();
    }
}
void EffectBundle::enableCachedObject()
{
    Bundle::enableCachedObject();
    m_numEmittersPlaying = 0;
    m_effectsPlaying = false;
    const EffectBundleTemplate* t = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    if (t->m_byte314)
    {
        updateFlags(0, 1);
        updateFlags(0x800, 0);
        m_startOnNextUpdate = true;
    }
    else m_startOnNextUpdate = false;
}
void EffectBundle::disableCachedObject()
{
    stopEffects();
    SimpleObject::disableCachedObject();
}
// ELF 0x081FB9E0 / Bf2_w32ded.exe 0x005F91A0: template at +0x14, vector at +0x318 / +0x3C8.
// [INFERRED] Reference and constness; the instructions expose only its address.
const std::vector<unsigned int>& EffectBundle::getWorkOnMaterials()
{
    return static_cast<const EffectBundleTemplate*>(L::objectTemplate(this))->m_vec318;
}

void EffectBundle::init()
{
    Bundle::init();
#if !DEDICATED
    if (m_unseen) dropSeen();                                           // [CHOSEN, not recovered] docs/effects.md
    if (m_old) keepOfOld();                                             // [CHOSEN, not recovered] docs/effects.md
#endif
    const EffectBundleTemplate* t = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    if (!m_overrideTimeToLive && m_timeToLive < 0.0f && !getParent())
    {
        m_timeToLive = 0.5f;
        updateFlags(0, 1);
        updateFlags(0x800, 0);
        m_keepUpdating = true;
    }
    // BF2.exe 0x6413B0 / ELF 0x81F9C00: the cap is a raw store into the emitter child (PE +0x178 /
    // ELF +0x160) - typed since the Emitter was published.
    for (IObject* child = getChild(); child; child = child->getSibling())
        if (L::objectTemplate(child)->getClassID() == CID_EmitterTemplate &&
            static_cast<const EmitterTemplate*>(L::objectTemplate(child))->m_lodDistance > t->m_field308)
            static_cast<Emitter*>(child)->m_lodDistance = t->m_field308;
    if (t->m_byte314)
    {
        updateFlags(0, 1);
        updateFlags(0x800, 0);
        m_startOnNextUpdate = true;
    }
    else m_startOnNextUpdate = false;
}
void EffectBundle::addNumEmittersPlaying()
{
    if (!m_keepUpdating)
    {
        if (m_numEmittersPlaying == 0)
            updateFlags(0, 1);
        ++m_numEmittersPlaying;
        IObject* parent = getParent();
        if (parent && L::objectTemplate(parent)->getClassID() == CID_EffectBundleTemplate)
            static_cast<EffectBundle*>(parent)->addNumEmittersPlaying();
    }
}
void EffectBundle::decNumEmittersPlaying()
{
    if (!m_keepUpdating)
    {
        if (--m_numEmittersPlaying <= 0)
        {
            m_numEmittersPlaying = 0;
            updateFlags(1, 0);
        }
        IObject* parent = getParent();
        if (parent && L::objectTemplate(parent)->getClassID() == CID_EffectBundleTemplate)
            static_cast<EffectBundle*>(parent)->decNumEmittersPlaying();
    }
}
const Mat4& EffectBundle::getTransform() { return getAbsoluteTransformation(); }
const Math::Vec3* EffectBundle::getVelocity() { return 0; } // genuine ELF 0x81FBA10 null
void EffectBundle::addParticleSystemInstance(geom::IParticleSystemInstance* instance, unsigned char viewMask)
{
    m_instances.push_back(instance);
    m_viewMasks.push_back(viewMask);
#if !DEDICATED
    effects::carried(instance, *this);                              // [CHOSEN, not recovered] docs/effects.md, fx.beam
#endif
}
void EffectBundle::removeParticleSystemInstance(geom::IParticleSystemInstance* instance)
{
    std::vector<unsigned char>::iterator mask = m_viewMasks.begin();
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i, ++mask)
        if (*i == instance)
        {
            m_instances.erase(i);
            m_viewMasks.erase(mask);
            return;
        }
}
void EffectBundle::removeInstances()
{
    geom::IParticleSystemManager* manager = particleManager();
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
        manager->removeInstance(*i);
    m_instances.resize(0);
    m_viewMasks.resize(0);
}
bool EffectBundle::getIsFirstPerson(bool* fovOverride)
{
    *fovOverride = false;
    IPlayer* player = playerManager->getLocalHumanPlayer();
    if (player && player->hasFirstPersonView())
    {
        IPlayerControlObject* vehicle = findOwningPlayerControlObject(player->getVehicle());
        if (vehicle && !vehicle->getNeverDrawAs1p())
        {
            IPlayerControlObject* owner = findOwningPlayerControlObject(this);
            if (owner && !owner->getNeverDrawAs1p() &&
                getRootParent(player->getVehicle()) == getRootParent(this))
            {
                if (getParent() && L::geometry(getParent()))
                    *fovOverride = geometryFov(L::geometry(getParent())) != -1.0f;
                m_fovOverride = *fovOverride;
                m_firstPerson = true;
                return true;
            }
        }
    }
    m_fovOverride = false;
    m_firstPerson = false;
    return false;
}
void EffectBundle::updateFirstPerson(bool forceThirdPerson)
{
    bool fovOverride = false, firstPerson = false;
    if (!forceThirdPerson)
        firstPerson = getIsFirstPerson(&fovOverride);
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
    {
        (*i)->setFovOverride(fovOverride && firstPerson);
        (*i)->reserved42(firstPerson);
    }
}
void EffectBundle::startEffects()
{
    const EffectBundleTemplate* t = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    if (m_timeToLive > 0.0f)
    {
        Mat4 camera = Mat4::getIdentity();
        float farDistance;
        objectManager->getCameraInfo(&camera, &farDistance, 0);
        const Vec3& position = getAbsolutePosition();
        const float x = position.x - camera.m[12], y = position.y - camera.m[13], z = position.z - camera.m[14];
        // [TEMP] [RETIRE-WHEN: fx-explosion-diagnosed] - FxTrace.h; timed bundles only
        BF2_FX_TRACE("startEffects: %s ttl=%.2f pos=(%.1f %.1f %.1f) camera=(%.1f %.1f %.1f) "
                     "dist=%.1f far=%.1f -> %s", t->getName().c_str(), m_timeToLive,
                     position.x, position.y, position.z, camera.m[12], camera.m[13], camera.m[14],
                     std::sqrt(x*x + y*y + z*z), farDistance,
                     x*x + y*y + z*z > farDistance * farDistance ? "REFUSED (beyond far)" : "go");
#if DEDICATED
        // ELF 0x081FA86E..0x081FA8AB retains differences after FSTS and
        // compares extended squared distance against extended farDistance^2.
        using namespace bf2x87;
        const Real dx = sub(wide(position.x), wide(camera.m[12]));
        const Real dy = sub(wide(position.y), wide(camera.m[13]));
        const Real dz = sub(wide(position.z), wide(camera.m[14]));
        if (quietGreater(add(add(mul(dx, dx), mul(dy, dy)), mul(dz, dz)),
                    mul(wide(farDistance), wide(farDistance))))
#else
        if (x*x + y*y + z*z > farDistance * farDistance)
#endif
            return;
    }
#if !DEDICATED
    if (m_instances.empty() && !m_unseen)                               // [CHOSEN, not recovered] docs/effects.md: another one is shown in its place
#else
    if (m_instances.empty())
#endif
    {
        t->addBundleInstances(this);
#if !DEDICATED
        if (m_old && m_oldMeshes) m_old->addMeshInstances(this);    // [CHOSEN, not recovered] docs/effects.md
#endif
    }
#if !DEDICATED
    // [CHOSEN, not recovered] docs/effects.md: the game gives a floor to what strikes something and to wheels. Whatever else an effect throws fell through the ground.
    Plane3 floor;
    if (!m_planeGiven && effects::floorUnder(*this, floor))
        for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
            (*i)->reserved18(&floor);
    if (!m_unseen) effects::leaves(*this);                            // [CHOSEN, not recovered] docs/effects.md, fx.mark
    if (!m_unseen) lamps::fireStarts(*this, m_timeToLive);            // [CHOSEN, not recovered] docs/lamps.md
#endif
    updateEffectProperties();
    for (IObject* child = getChild(); child; child = child->getSibling())
    {
        const int id = static_cast<signed char>(child->getChildId());
#if !DEDICATED
        const unsigned int cid = L::objectTemplate(child)->getClassID();
        if (m_unseen && (isSeen(cid) || (cid == CID_EffectBundleTemplate && !static_cast<const EffectBundleTemplate*>(L::objectTemplate(child))->nothingToSee())))
            continue;
#endif
        if (id >= 0 && id < static_cast<int>(t->m_templateInfos.size()))
            child->handleMessage(static_cast<TemplateMessage>(0), 0, false);
    }
    if (m_startSound)
    {
#if !DEDICATED
        // [CHOSEN, not recovered] Sound rework: a shot of the local player's own soldier or vehicle.
        IPlayer* const listener = playerManager ? playerManager->getLocalHumanPlayer() : 0;
        IObject* const seat = listener ? listener->getVehicle() : 0;
        const bool own = seat && getRootParent(seat) == getRootParent(this);
        m_startSound->setSoundFlags((m_startSound->getSoundFlags() & ~(unsigned int) soundmix::OwnShot)
                                    | (own ? (unsigned int) soundmix::OwnShot : 0u));
#endif
        m_startSound->play();
    }
    bool fovOverride = false;
    const bool firstPerson = getIsFirstPerson(&fovOverride);
    int startedInstances = 0;   // [TEMP] counted for the trace below only
    std::vector<unsigned char>::iterator mask = m_viewMasks.begin();
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i, ++mask)
#if !DEDICATED
        if (!m_unseen && ((firstPerson && (*mask & 1)) || (!firstPerson && (*mask & 2))))
#else
        if ((firstPerson && (*mask & 1)) || (!firstPerson && (*mask & 2)))
#endif
        {
            (*i)->setFovOverride(fovOverride && firstPerson);
            (*i)->reserved03(firstPerson);
#if !DEDICATED
            if (WithShot::now()) (*i)->goesWithShot();
            if (fxtrace::armed())
                ++startedInstances;
#endif
        }
    // [TEMP] [RETIRE-WHEN: fx-explosion-diagnosed] - FxTrace.h; timed bundles only
    if (m_timeToLive > 0.0f)
        BF2_FX_TRACE("startEffects: %s children=%d instances=%d started=%d firstPerson=%d sound=%d",
                     t->getName().c_str(), static_cast<int>(t->m_templateInfos.size()),
                     static_cast<int>(m_instances.size()), startedInstances, firstPerson ? 1 : 0,
                     m_startSound ? 1 : 0);
}
void EffectBundle::stopEffects()
{
#if !DEDICATED
    lamps::fireEnds(*this);                                             // [CHOSEN, not recovered] docs/lamps.md
#endif
    const EffectBundleTemplate* t = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    for (IObject* child = getChild(); child; child = child->getSibling())
    {
        const int id = static_cast<signed char>(child->getChildId());
        if (id >= 0 && id < static_cast<int>(t->m_templateInfos.size()))
            child->handleMessage(static_cast<TemplateMessage>(1), 0, false);
    }
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
        (*i)->reserved04();
    if (m_startSound) m_startSound->stop();
    m_soundIntensity = 0;
    removeInstances();
}
void EffectBundle::togglePause()
{
    m_paused = !m_paused;
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
        (*i)->setPaused(m_paused);
}
// Also present in dedicated PE 5F9470..5F95B0 / 5F9710 and ELF 81FA310..81FA4A0 /
// 81FAA00. WheelEffectBundle uses these shared instance forwarders.
#define EFFECT_SETTER(name, slot, type) \
void EffectBundle::name(type value) { \
    for (std::vector<geom::IParticleSystemInstance*>::iterator i=m_instances.begin(); i!=m_instances.end(); ++i) \
        (*i)->slot(value); }
EFFECT_SETTER(setAlphaIntensityForAllEffects, reserved22, float)
EFFECT_SETTER(setEmitScaleFactorForAllEffects, reserved24, float)
EFFECT_SETTER(setEmitSpeedScaleFactorForAllEffects, reserved26, float)
EFFECT_SETTER(setEmitDirectionScaleFactorForAllEffects, reserved28, const Vec3&)
EFFECT_SETTER(setAgeScaleFactorForAllEffects, reserved30, float)
EFFECT_SETTER(setStartAgeForAllEffects, reserved32, float)
#undef EFFECT_SETTER
#if !DEDICATED
bool EffectBundle::bounces() const
{
    for (std::vector<geom::IParticleSystemInstance*>::const_iterator i = m_instances.begin(); i != m_instances.end(); ++i)
        if ((*i)->getTemplate()->getCollisionEnable()) return true;
    return false;
}
#endif
void EffectBundle::setCollisionPlane(const Plane3& value)
{
#if !DEDICATED
    m_planeGiven = m_planeGiven || !m_instances.empty();            // [CHOSEN, not recovered] docs/effects.md: one that comes before its sources are made is lost
#endif
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
        (*i)->reserved18(&value);
}
void EffectBundle::setPlayerForGasCloudType(IPlayer* player, int material, int gasCloudType)
{
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
        if ((*i)->getTemplate()->getGasCloudType() == gasCloudType)
        {
            (*i)->setPlayer(player);
            (*i)->setMaterial(material);
        }
}
void EffectBundle::setSpeedForAllEffects()
{
    Vec3 speed = {0, 0, 0};
    if (m_hasSpeed) speed = m_speed;
    else
    {
        IObject* root = getRootParent(this);
        if (root && root != this && physics(root))
#if DEDICATED && !defined(_MSC_VER)
        {
            const Vec3& position=getAbsolutePosition(); // ELF 081FA2DD precedes the node reload
            speed=physics(root)->getTangentSpeed(position);
        }
#else
            speed = physics(root)->getTangentSpeed(getAbsolutePosition());
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    const float magnitude=effect_motion_arithmetic::magnitude(speed);
    effect_motion_arithmetic::normalize(speed);
#else
#if DEDICATED
    using namespace bf2x87;
    // ELF 0x081FA152..0x081FA183: both FSQRTs precede the first float store.
    const float magnitude = store(squareRoot(squareRoot(add(
        add(mul(wide(speed.y), wide(speed.y)), mul(wide(speed.x), wide(speed.x))),
        mul(wide(speed.z), wide(speed.z))))));
#else
    const float magnitude = std::sqrt(length(speed)); // shipped fourth root, not ordinary speed
#endif
    normalize(speed);
#endif
    for (std::vector<geom::IParticleSystemInstance*>::iterator i = m_instances.begin(); i != m_instances.end(); ++i)
    {
        (*i)->reserved19(magnitude);
        (*i)->reserved16(speed);
    }
}
void EffectBundle::handleMessage(TemplateMessage message, IPlayer*, bool)
{
    // [TEMP] [RETIRE-WHEN: fx-explosion-diagnosed] - FxTrace.h; timed bundles only
    if (m_timeToLive > 0.0f)
        BF2_FX_TRACE("bundle message: %s msg=%d effectsDisabled=%d startOn=%u stopOn=%u "
                     "minDepth=%.2f playing=%d",
                     L::objectTemplate(this)->getName().c_str(), static_cast<int>(message),
                     g_effectsDisabled ? 1 : 0,
                     static_cast<const EffectBundleTemplate*>(L::objectTemplate(this))->m_field330,
                     static_cast<const EffectBundleTemplate*>(L::objectTemplate(this))->m_field334,
                     static_cast<const EffectBundleTemplate*>(L::objectTemplate(this))->m_field2D8,
                     m_effectsPlaying ? 1 : 0);
    if (g_effectsDisabled) return;
    const EffectBundleTemplate* t = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    const unsigned int starts = t->m_field330, stops = t->m_field334;
    bool start = false, stop = false;
    unsigned int mask = 0;
    switch (static_cast<int>(message))
    {
    case 0: start = starts == 0; break;
    case 1: stop = stops == 0; break;
    case 2:
        if (starts & 8) start = true; else if (stops & 8) stop = true;
        updateFirstPerson(false); break;
    case 3:
        if (starts & 16) start = true; else if (stops & 16) stop = true;
        updateFirstPerson(true); break;
    case 4:
        if (getObjectCacheID()) updateFlags(0, 1);
        mask = 32; break;
    case 5: mask = 64; break;
    case 6:
        if (starts & 1) start = true;
        else if (stops & 1) stop = false; // deliberate shipped quirk
        break;
    case 28: updateFirstPerson(false); break;
    case 42: mask = 128; break;
    case 43: mask = 256; break;
    case 64: start = true; break;
    case 65: stop = true; break;
    case 68: case 69: break;
    default:
        if (static_cast<int>(message) >= 44 && static_cast<int>(message) <= 53)
            mask = 1u << (static_cast<int>(message) - 35);
        break;
    }
    if (mask)
    {
        if (starts & mask) start = true;
        else if (stops & mask) stop = true;
    }
#if !DEDICATED
    if (m_held && static_cast<int>(message) != 64 && static_cast<int>(message) != 65) start = stop = false;    // [CHOSEN, not recovered]
#endif
    if (start && static_cast<int>(message)==4 && getParent() &&
        getParent()->getTemplate()->getClassID()==CID_EngineTemplate) {
        const auto fd=functional::feedback(getParent());
        if (fd.effects && fd.stalled) start=false;
    }
    if (t->m_byte339)
    {
        const float water = heights()->getWaterLevelInWorldCoords(getAbsolutePosition());
#if DEDICATED
        // ELF 0x081FAC7B..0x081FAC8F: compare before narrowing the depth.
        const bf2x87::Real depth = bf2x87::sub(bf2x87::wide(water), bf2x87::wide(getAbsolutePosition().y));
#else
        const float depth = water - getAbsolutePosition().y;
#endif
        float threshold;
        std::memcpy(&threshold, &t->m_field33C, sizeof(threshold));
        if ((depth > threshold && !t->m_byte33A) || (depth <= threshold && t->m_byte33A))
            start = false;
    }
    if (t->m_field2D8 < 0.0f)
    {
        if (start) startEffects();
        else if (stop) stopEffects();
    }
    else if (start)
    {
        if (!m_effectsPlaying) { m_effectsPlaying = true; startEffects(); }
    }
    else if (stop && m_effectsPlaying)
    {
        m_effectsPlaying = false;
        stopEffects();
    }
}
void EffectBundle::handleUpdate(float deltaTime, unsigned int flags)
{
    const EffectBundleTemplate* t = static_cast<const EffectBundleTemplate*>(L::objectTemplate(this));
    if (flags & 4) return;
    if (m_startOnNextUpdate)
    {
        handleMessage(static_cast<TemplateMessage>(0), 0, false);
        m_startOnNextUpdate = false;
    }
    if (!m_keepUpdating)
    {
        if (!t->m_byte314) updateFlags(1, 0);
        updateFlags(0, 0x800);
    }
    if (m_timeToLive > 0) m_timeToLive -= deltaTime;
    if (getObjectCacheID())
    {
        m_timeToLive = -1;
        if (m_numEmittersPlaying == 0)
        {
            IObject* root = getRootParent(this);
            IPhysicsNode* node = physics(root);
            IPlayerControlObject* control = findOwningPlayerControlObject(root);
            if (control && !control->isOccupied() && node->getIsSleeping())
                updateFlags(1, 0);
        }
    }
    else if (m_timeToLive != -1.0f && m_timeToLive < 0)
    {
        // [TEMP] [RETIRE-WHEN: fx-explosion-diagnosed] - FxTrace.h
        BF2_FX_TRACE("bundle expired: %s instances=%d -> stopEffects + destroy", t->getName().c_str(),
                     static_cast<int>(m_instances.size()));
        if (m_startSound) m_startSound->stop();
        stopEffects();
        destroy(true);
        return;
    }
    if (t->m_field2D8 >= 0)
    {
        bool outside = getParent() && L::objectTemplate(getParent()) &&
            L::objectTemplate(getParent())->getClassID() == CID_SoldierTemplate && getParent()->getParent();
        if (!outside)
        {
            const float water = heights()->getWaterLevelInWorldCoords(getAbsolutePosition());
#if DEDICATED
            // ELF 0x081FAEC6..0x081FAEE7 retains the depth for all three tests.
            const bf2x87::Real depth = bf2x87::sub(bf2x87::wide(water), bf2x87::wide(getAbsolutePosition().y));
#else
            const float depth = water - getAbsolutePosition().y;
#endif
            outside = depth < 0 || depth < t->m_field2D8 || depth > t->m_field2DC;
        }
        if (outside)
        {
            if (m_effectsPlaying) { m_effectsPlaying = false; stopEffects(); }
        }
        else if (!m_effectsPlaying)
        {
            m_effectsPlaying = true;
            (void)getChild(); // shipped unused virtual query
            startEffects();
        }
    }
    if (t->m_byte338) setSpeedForAllEffects();
    updateEffectProperties();
}
void EffectBundle::updateEffectProperties()
{
    EffectBundleTemplate* t = const_cast<EffectBundleTemplate*>(static_cast<const EffectBundleTemplate*>(L::objectTemplate(this)));
    if (!t->effectPropertiesUsed())
    {
        for (unsigned int i = 0; i != 6; ++i)
            if (t->getPropertyUsed(static_cast<EffectProperty>(i)))
            {
                const float value =
#if DEDICATED && !defined(_MSC_VER)
                    effect_motion_arithmetic::load(t->getPropertyRange(static_cast<EffectProperty>(i)).x); // ELF 081FB135
#else
                    t->getPropertyRange(static_cast<EffectProperty>(i)).x;
#endif
                switch (i)
                {
                case 0: setAlphaIntensityForAllEffects(value); break;
                case 1: setEmitScaleFactorForAllEffects(value); break;
                case 2: setEmitSpeedScaleFactorForAllEffects(value); break;
                case 3: setAgeScaleFactorForAllEffects(value); break;
                case 4: setStartAgeForAllEffects(value); break;
                case 5:
#if DEDICATED && !defined(_MSC_VER)
                    m_soundIntensity=bf2x87::store(effect_motion_arithmetic::clampUnit(bf2x87::wide(value))); // ELF 081FB1A6..081FB1BB
#else
                    m_soundIntensity = value >= 0 ? (value <= 1 ? value : 1) : 0;
#endif
                    break;
                }
            }
        return;
    }
    Vec3 speed = Vec3::getZero(), acceleration = Vec3::getZero(), rotational = Vec3::getZero();
    (void)Vec3::getZero(); (void)Vec3::getZero();
    if (m_hasSpeed) speed = m_speed;
    else
    {
        IObject* root = getRootParent(this);
        if (root && root != this && physics(root))
        {
#if DEDICATED && !defined(_MSC_VER)
            const Vec3& speedPosition=getAbsolutePosition();
            speed=physics(root)->getTangentSpeed(speedPosition); // ELF 081FB948 before node reload
            const Vec3& accelerationPosition=getAbsolutePosition();
            acceleration=physics(root)->getTangentAcceleration(accelerationPosition); // ELF 081FB976
#else
            speed = physics(root)->getTangentSpeed(getAbsolutePosition());
            acceleration = physics(root)->getTangentAcceleration(getAbsolutePosition());
#endif
            const Vec3& positional = physics(root)->getPositionalSpeed();
#if DEDICATED && !defined(_MSC_VER)
            rotational=Vec3{bf2x87::store(bf2x87::sub(bf2x87::wide(speed.x),bf2x87::wide(positional.x))),
                            bf2x87::store(bf2x87::sub(bf2x87::wide(speed.y),bf2x87::wide(positional.y))),
                            bf2x87::store(bf2x87::sub(bf2x87::wide(speed.z),bf2x87::wide(positional.z)))}; // ELF 081FB9CF..081FB9D5
#else
            rotational = Vec3{speed.x - positional.x, speed.y - positional.y, speed.z - positional.z};
#endif
        }
    }
    const Mat4& transform = getAbsoluteTransformation();
#if DEDICATED
    using namespace bf2x87;
    // ELF 0x081FB295..0x081FB2DA: store x product, store y product+x,
    // then store z product+that sum. The individual y/z products stay extended.
    float forward = store(mul(wide(speed.x), wide(transform.m[8])));
    forward = store(add(mul(wide(speed.y), wide(transform.m[9])), wide(forward)));
    forward = store(add(mul(wide(speed.z), wide(transform.m[10])), wide(forward)));
#else
    float forward = speed.x*transform.m[8] + speed.y*transform.m[9] + speed.z*transform.m[10];
#endif
    float speedMagnitude = -100000, accelerationMagnitude = -100000, rotationMagnitude = -100000;
#if DEDICATED && !defined(_MSC_VER)
    const float oldMaximum=effect_motion_arithmetic::load(m_maxAcceleration); // ELF 081FB2E6
    const Real accelerationLength=effect_motion_arithmetic::length(acceleration);
    m_maxAcceleration=store(greater(accelerationLength,wide(oldMaximum)) ? accelerationLength : wide(oldMaximum)); // ELF 081FB319..081FB321
    float altitude=effect_motion_arithmetic::load(getAbsolutePosition().y); // ELF 081FB337
#else
    const float accelerationLength = length(acceleration);
    m_maxAcceleration = accelerationLength > m_maxAcceleration ? accelerationLength : m_maxAcceleration;
    float altitude = getAbsolutePosition().y;
#endif
    if (t->m_field2D8 >= 0)
    {
#if DEDICATED && !defined(_MSC_VER)
        const Vec3& position=getAbsolutePosition();
        const float water=heights()->getWaterLevelInWorldCoords(position);
        const Real delta=sub(wide(water),wide(altitude));
        altitude=store(delta); // ELF 081FB8F4; comparison still uses the live delta
        if (less(delta,wide(0))) altitude=0;
#else
        altitude = heights()->getWaterLevelInWorldCoords(getAbsolutePosition()) - altitude;
        if (altitude < 0) altitude = 0;
#endif
    }
    else if (heightmapCluster)
#if DEDICATED && !defined(_MSC_VER)
    {
        const Vec3& position=getAbsolutePosition(); // ELF 081FB88C before the heightmap reload
        const auto terrain=heights()->getHeightInWorldCoords(position);
        altitude=store(sub(wide(altitude),terrain)); // ELF 081FB8A9..081FB8AF
    }
#else
        altitude = static_cast<float>(altitude - heights()->getHeightInWorldCoords(getAbsolutePosition()));
#endif
    float engineIntensity = 0;
#if DEDICATED && !defined(_MSC_VER)
    IObject* const parent=L::parent(this); // ELF 081FB362
    if (parent && L::objectTemplate(parent)->getClassID()==CID_EngineTemplate)
    {
        EngineBase* const engine=static_cast<EngineBase*>(parent);
        if (engine->m_engineRunning) engineIntensity=engine->getEngineIntensity();
    }
#else
    if (getParent() && L::objectTemplate(getParent())->getClassID() == CID_EngineTemplate)
    {
        EngineBase* engine = static_cast<EngineBase*>(getParent());
        if (engine->m_engineRunning) engineIntensity = engine->getEngineIntensity();
    }
#endif
    if (engineIntensity!=0) {
        const auto fd=functional::feedback(getParent());
        if (fd.effects) engineIntensity*=fd.power;
    }
    for (unsigned int i = 0; i != 6; ++i)
    {
        float factors[6] = {1,1,1,1,1,1};
        bool used = false;
        const int order[6] = {0,3,4,2,1,5};
        for (int index = 0; index != 6; ++index)
        {
            const int a = order[index];
            const Vec2& stored = t->m_property[i][a];
            if (stored.x == 0 && stored.y == 0) continue;
            float value;
            switch (a)
            {
            case 0:
                if (speedMagnitude < -1000) speedMagnitude = length(speed);
                value = speedMagnitude; break;
            case 3: value = altitude; break;
            case 4: value = engineIntensity; break;
            case 2:
                if (accelerationMagnitude < -1000)
#if DEDICATED && !defined(_MSC_VER)
                    accelerationMagnitude=length(acceleration); // ELF 081FB580..081FB5AB recomputes after preceding callbacks
#else
                    accelerationMagnitude = accelerationLength;
#endif
                value = accelerationMagnitude; break;
            case 1:
                if (rotationMagnitude < -1000) rotationMagnitude = length(rotational);
                value = rotationMagnitude; break;
            default:
                if (forward < 0) forward = 0;
                value = forward; break;
            }
#if DEDICATED && !defined(_MSC_VER)
            const Vec2 range=t->getProperty(static_cast<EffectProperty>(i),static_cast<EffectAffector>(a));
            factors[a]=store(t->updateVar(effect_motion_arithmetic::load(value),range)); // ELF 081FB467 / 081FB4D6 / 081FB545 / 081FB5FD / 081FB6B5 / 081FB736
#else
            factors[a] = t->updateVar(value, t->getProperty(static_cast<EffectProperty>(i), static_cast<EffectAffector>(a)));
#endif
            used = true;
        }
#if DEDICATED && !defined(_MSC_VER)
        const Real liveValue=effect_motion_arithmetic::property(t->m_range[i],factors);
        if (used)
            switch(i)
            {
            case 0:setAlphaIntensityForAllEffects(store(liveValue));break;
            case 1:setEmitScaleFactorForAllEffects(store(liveValue));break;
            case 2:setEmitSpeedScaleFactorForAllEffects(store(liveValue));break;
            case 3:setAgeScaleFactorForAllEffects(store(liveValue));break;
            case 4:setStartAgeForAllEffects(store(liveValue));break;
            case 5:m_soundIntensity=store(effect_motion_arithmetic::clampUnit(liveValue));break;
            }
#else
#if DEDICATED
        // ELF 0x081FB744..0x081FB776 uses the affector evaluation order,
        // retaining the range subtraction and all six products until the sum.
        Real scaled = sub(wide(t->m_range[i].y), wide(t->m_range[i].x));
        for (int index = 0; index != 6; ++index)
            scaled = mul(scaled, wide(factors[order[index]]));
        const float value = store(add(scaled, wide(t->m_range[i].x)));
#else
        // PE multiplication order is right-to-left across the six factors.
        const float value = t->m_range[i].x + (t->m_range[i].y-t->m_range[i].x)
            * factors[5]*factors[1]*factors[2]*factors[4]*factors[3]*factors[0];
#endif
        if (used)
            switch (i)
            {
            case 0: setAlphaIntensityForAllEffects(value); break;
            case 1: setEmitScaleFactorForAllEffects(value); break;
            case 2: setEmitSpeedScaleFactorForAllEffects(value); break;
            case 3: setAgeScaleFactorForAllEffects(value); break;
            case 4: setStartAgeForAllEffects(value); break;
            case 5: m_soundIntensity = value >= 0 ? (value <= 1 ? value : 1) : 0; break;
            }
#endif
    }
}
} } }
