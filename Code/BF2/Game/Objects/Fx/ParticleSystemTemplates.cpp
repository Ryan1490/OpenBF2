// Particle-system template creation and configuration.

#include "ParticleSystemTemplates.h"

#include "../../../Core/ClassManager.h"            // classManager->getSingleton("ParticleSystemManager")
#include "../../../Core/Ids.h"
#include "../../../Core/StringUtil.h"              // compareIgnoreCase - the name-table parsers
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"
#include "../../Effects/EffectEngine.h"            // [CHOSEN, not recovered] docs/effects.md
#include "../../Effects/EffectVeils.h"             // the same, "What hides"
#include "../IObject.h"                            // createObject's (always null) product type
#if !DEDICATED
#include "../../../Geom/GeometryTemplateManager.h"
#include "../../../Geom/IGeometryTemplate.h"
#endif

#include <cstdio>                                  // sscanf - the GasCloudType reader
#include <istream>
#include <ostream>
#include "../../../IO/Stream/IStream.h"
#include <sstream>

namespace dice {
namespace hfe {

// hfe scope, NOT world - an extern declared inside world would mint a wrong-scope twin of the
// global (the SimpleObject.cpp lesson). Core/Globals.cpp:137 defines it.
extern ClassManager* classManager;                   // ds:0x8AC85A0
#if !DEDICATED
extern IBase* g_geometryTemplateManager;              // BF2.exe ds:0x009A5578
#endif

namespace world {

// THE NAME tables - .rodata at 0x8988844..0x8988870 and 0x8988924, adjacent in the shipped image.
// ParticleDrawOrderNames carries Mesh's adjacency overrun as an explicit third entry: that
// leaf's shipped setDrawOrder loop probes indices 0..2 over what the linker laid out as a two-entry
// table followed immediately by ParticleEmitPrioNames, so Mesh accepts "Low" as draw order 2.
// Sprite's distinct body probes only indices 0..1. Making the adjacent entry explicit reproduces
// the Mesh behavior without retaining an out-of-bounds read.
const char* const SpriteParticleEmitterTypeNames[4] = { "Standard", "RadialDirection", "Radial", "Box" };
const char* const ParticleBlendModeNames[2]         = { "AlphaBlend", "Additive" };
const char* const ParticleDrawOrderNames[3]         = { "Front", "Back", "Low" };
const char* const ParticleEmitPrioNames[3]          = { "Low", "Medium", "High" };
const char* const SpriteParticleSystemTypeNames[3]  = { "Sorted", "PointSprite", "Additive" };

// operator<< (geom::GasCloudType) - ELF 0x8211340, 58 B. Every value other than 1 writes "None".
// The literals are the tails of two merged .rodata strings ("ABNone"+2, "S_TearGas"+2).
std::ostream& operator<<(std::ostream& stream, geom::GasCloudType type)
{
    if (static_cast<int>(type) == 0 || static_cast<int>(type) != 1)
        stream << "None";
    else
        stream << "TearGas";
    return stream;
}

// operator>> (geom::GasCloudType) - ELF 0x8211380, 883 B. A token of at most three characters that
// scans as an integer is first spelled through operator<<; the raw token and that spelling are then
// each compared (case-sensitive) with "None" before "TearGas". Anything else selects 0 ("None").
std::istream& operator>>(std::istream& stream, geom::GasCloudType& type)
{
    std::string token;
    stream >> token;
    std::ostringstream spelled;
    if (token.length() <= 3)
    {
        int numeric;
        if (std::sscanf(token.c_str(), "%d", &numeric) == 1)
            spelled << static_cast<geom::GasCloudType>(numeric);
    }
    if (token.compare("None") != 0 && spelled.str().compare("None") != 0
        && (token.compare("TearGas") == 0 || spelled.str().compare("TearGas") == 0))
        type = static_cast<geom::GasCloudType>(1);
    else
        type = static_cast<geom::GasCloudType>(0);
    return stream;
}

// ParticleSystemTemplateBase - the root. Constructor 0x820DF10 (C2) / 0x820E000 (C1), 239 B, read
// at the instruction level: ObjectTemplate(); both vptrs; the two strings default-constructed
// (+0x34/+0x38); m_impl = 0; the two bytes at +0x40/+0x41 = true; then the two self-calls that
// seed the defaults - setEmitPrio("High") (which parses and, with no impl, drops the result) and
// setEmitterType("Standard") (which stores enum 0 and the name).
// m_emitterType (+0x30) is deliberately not in the init list - the ELF's constructor never
// stores it directly either; setEmitterType's tail is its one deterministic writer.
ParticleSystemTemplateBase::ParticleSystemTemplateBase()
    : m_impl(0)
    , m_byte40(true)
    , m_byte41(true)
{
    effects::cardsGone(this);                       // [CHOSEN, not recovered] docs/effects.md
    setEmitPrio(std::string("High"));
    setEmitterType(std::string("Standard"));
}

// D2/D1 0x820E0F0/0x820E170, 126 B: revector, the two strings destroy (their own destructors
// here), ~ObjectTemplate. Nothing manual survives the translation.
ParticleSystemTemplateBase::~ParticleSystemTemplateBase()
{
    effects::cardsGone(this);                       // [CHOSEN, not recovered] docs/effects.md
}

// setEmitterType - 0x820F300, 131 B. Parse the token against SpriteParticleEmitterTypeNames[0..3]
// (case-insensitive); ON match store the index (+0x30) and copy the token (+0x34); NO match skips
// both stores. THE impl push runs either WAY and pushes the stored enum - so an unknown token
// re-pushes the previous value (render-template ELF +0x44 / PE +0x40, no derived-state refresh).
void ParticleSystemTemplateBase::setEmitterType(const std::string& name)
{
    for (int i = 0; i <= 3; ++i)
    {
        if (compareIgnoreCase(name.c_str(), SpriteParticleEmitterTypeNames[i]) == 0)
        {
            m_emitterType = i;                       // +0x30
            m_emitterTypeName = name;                // +0x34
            break;
        }
    }
    effects::cardsOf(this).shape = m_emitterType;    // [CHOSEN, not recovered] docs/effects.md
    if (m_impl)
        m_impl->setEmitterType(m_emitterType);       // ELF +0x44 / PE +0x40, no derived-state call
}

const std::string& ParticleSystemTemplateBase::getEmitterType() const
{
    return m_emitterTypeName;
}

int ParticleSystemTemplateBase::getEmitterTypeEnum() const
{
    return m_emitterType;
}

// setEmitPrio / setLodDistance / setQualityLevel - 0x820F3B0 / 0x820F460 / 0x820F510, 91 B each.
// All three parse against ParticleEmitPrioNames[0..2] (including LodDistance - the "distance"
// is spelled Low/Medium/High, as shipped), store nothing locally, and on a match push the loop
// index to the impl (vslots +0x14 / +0x1C / +0x24, no dirty poke). An unknown token returns
// without touching the impl. Dedicated has no render manager; a client forwards through the
// evidence-scoped render-template view.
void ParticleSystemTemplateBase::setEmitPrio(const std::string& name)
{
    for (int i = 0; i <= 2; ++i)
    {
        if (compareIgnoreCase(name.c_str(), ParticleEmitPrioNames[i]) == 0)
        {
            if (m_impl)
                m_impl->setEmitPrio(i);                     // ELF +0x14 / PE +0x10
            return;
        }
    }
}

void ParticleSystemTemplateBase::setLodDistance(const std::string& name)
{
    for (int i = 0; i <= 2; ++i)
    {
        if (compareIgnoreCase(name.c_str(), ParticleEmitPrioNames[i]) == 0)
        {
            if (m_impl)
                m_impl->setLodDistance(i);                  // ELF +0x1C / PE +0x18
            return;
        }
    }
}

void ParticleSystemTemplateBase::setQualityLevel(const std::string& name)
{
    for (int i = 0; i <= 2; ++i)
    {
        if (compareIgnoreCase(name.c_str(), ParticleEmitPrioNames[i]) == 0)
        {
            if (m_impl)
                m_impl->setQualityLevel(i);                 // ELF +0x24 / PE +0x20
            return;
        }
    }
}

// . The Vec3 is passed by value into this world wrapper, copied to a local,
// forwarded by value to the render template (ELF +0x2C / PE +0x28), then the render template's
// derived state is recomputed through ELF +0x0C / PE +0x08.
void ParticleSystemTemplateBase::setEmitRadius(Vec3 radius)
{
    { float* const wide = effects::cardsOf(this).wide; wide[0] = radius.x; wide[1] = radius.y; wide[2] = radius.z; }
    if (m_impl)
    {
        m_impl->setEmitRadius(radius);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

// Forwards particle template properties to the renderer implementation.
// Getters require m_impl; dedicated templates normally have no renderer handle. Keep each setter's
// specific refresh behavior and repeated member reads.

// / 0x82105D0, 67 B / 30 B. Impl ELF +0x118 / +0x11C, PE +0x114 / +0x118.
void ParticleSystemTemplateBase::setIsLocalSystem(bool value)
{
    if (m_impl)
    {
        m_impl->setIsLocalSystem(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

bool ParticleSystemTemplateBase::getIsLocalSystem() const
{
    return m_impl->getIsLocalSystem();
}

// / 0x820F5F0, 37 B / 24 B. Impl ELF +0x34 / +0x38, PE +0x30 / +0x34.
// NO derived-state poke - one of the four the header names, confirmed by the read: the shipped
// body issues a single call and returns.
void ParticleSystemTemplateBase::setRadialDirection(float value)
{
    if (m_impl)
        m_impl->setRadialDirection(value);
}

float ParticleSystemTemplateBase::getRadialDirection() const
{
    return m_impl->getRadialDirection();
}

// / 0x820F640, 37 B / 24 B. Impl ELF +0x3C / +0x40, PE +0x38 / +0x3C.
// NO derived-state poke either. And note the impl slot +0x3C is numerically the same as this
// class's OWN m_impl member offset - a coincidence of two unrelated layouts, not a relationship.
void ParticleSystemTemplateBase::setRandomRadialDirection(float value)
{
    if (m_impl)
        m_impl->setRandomRadialDirection(value);
}

float ParticleSystemTemplateBase::getRandomRadialDirection() const
{
    return m_impl->getRandomRadialDirection();
}

namespace {
// [CHOSEN, not recovered] docs/effects.md: from where to where.
void keep(const RandomDistribution& value, int axis, effects::Cards& cards)
{
    const bool spread = value.distribution != CRD_NONE;
    cards.least[axis] = spread && value.distribution == CRD_NORMAL ? value.value - 1.7f * value.variation : value.value;
    cards.most[axis] = !spread ? value.value : value.distribution == CRD_NORMAL ? value.value + 1.7f * value.variation : value.variation;
}
}

// / 0x8210130, 64 B / 24 B. Impl ELF +0x48 / +0x4C, PE +0x44 / +0x48.
void ParticleSystemTemplateBase::setEmitRangeX(const RandomDistribution& value)
{
    keep(value, 0, effects::cardsOf(this));
    if (m_impl)
    {
        m_impl->setEmitRangeX(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

const RandomDistribution& ParticleSystemTemplateBase::getEmitRangeX() const
{
    return m_impl->getEmitRangeX();
}

// / 0x8210190, 64 B / 24 B. Impl ELF +0x50 / +0x54, PE +0x4C / +0x50.
void ParticleSystemTemplateBase::setEmitRangeY(const RandomDistribution& value)
{
    keep(value, 1, effects::cardsOf(this));
    if (m_impl)
    {
        m_impl->setEmitRangeY(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

const RandomDistribution& ParticleSystemTemplateBase::getEmitRangeY() const
{
    return m_impl->getEmitRangeY();
}

// / 0x82101F0, 64 B / 24 B. Impl ELF +0x58 / +0x5C, PE +0x54 / +0x58.
void ParticleSystemTemplateBase::setEmitRangeZ(const RandomDistribution& value)
{
    keep(value, 2, effects::cardsOf(this));
    if (m_impl)
    {
        m_impl->setEmitRangeZ(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

const RandomDistribution& ParticleSystemTemplateBase::getEmitRangeZ() const
{
    return m_impl->getEmitRangeZ();
}

// SpriteParticleSystemTemplateBase - 40-byte constructor: base + the two vptr stores, nothing
// else. The +0x44 dword is left exactly as the ELF leaves it: unwritten.
SpriteParticleSystemTemplateBase::SpriteParticleSystemTemplateBase()
{
}

// Sprite-branch properties narrow m_impl to IParticleSpriteSystemTemplate.
// Getters require a valid implementation; setters recheck it before refreshing derived state.
void SpriteParticleSystemTemplateBase::setDirectionalScale(float value)
{
    if (m_impl)
    {
        static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->setDirectionalScale(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

float SpriteParticleSystemTemplateBase::getDirectionalScale() const
{
    return static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getDirectionalScale();
}

void SpriteParticleSystemTemplateBase::setIsStaticSystem(bool value)
{
    if (m_impl)
    {
        static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->setIsStaticSystem(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

bool SpriteParticleSystemTemplateBase::getIsStaticSystem() const
{
    return static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getIsStaticSystem();
}

// BF2.exe 0x64F650/0x64F690; ELF 0x8210EC0/0x8210F10.
// The setter rechecks the descriptor after forwarding; the getter requires a descriptor.
void SpriteParticleSystemTemplateBase::setLightAffectionFactor(float value)
{
    if (m_impl)
    {
        static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->setLightAffectionFactor(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

float SpriteParticleSystemTemplateBase::getLightAffectionFactor() const
{
    return static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getLightAffectionFactor();
}

// BF2.exe 0x64C260/0x64C280: only the setter guards the renderer descriptor.
void SpriteParticleSystemTemplate::setNearCullingEnable(bool value)
{
    if (m_impl)
        static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->setNearCullingEnable(value);
}

bool SpriteParticleSystemTemplate::getNearCullingEnable() const
{
    return static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getNearCullingEnable();
}

SpriteParticleSystemTemplateBase::~SpriteParticleSystemTemplateBase()
{
}

// Particle template lifecycle: initialization creates the renderer descriptor and pushes virtual defaults.
// Destruction re-fetches the manager and returns the descriptor only when both exist.
// Dedicated creation marks precached and returns null; mesh creation also guards its one-time precache.

#define BF2_PARTICLE_LEAF_COMMON(cls, typeCode, ctorAddr)                                          \
cls::~cls()                                                                                        \
{                                                                                                  \
    geom::IParticleSystemManager* const manager = geom::asParticleSystemManager(                    \
        classManager->getSingleton(std::string("ParticleSystemManager")));                         \
    if (manager && m_impl)                                                                         \
        manager->removeParticleSystem(m_impl);                                                   \
}                                                                                                  \
void cls::addRef()  { ++m_refCount; }                                                              \
int  cls::getRef()  { return m_refCount; }                                                         \
int  cls::release()                                                                                \
{                                                                                                  \
    const int r = --m_refCount;                                                                    \
    if (r == 0)                                                                                    \
        delete this;                                                                               \
    return r;                                                                                      \
}                                                                                                  \
void* cls::queryInterface(unsigned int iid) const                                                  \
{                                                                                                  \
    cls* self = const_cast<cls*>(this);                                                            \
    if (iid == IID_IBase || iid == IID_IObjectTemplate)                                            \
        return static_cast<IObjectTemplate*>(self);                                                \
    if (iid == io::IID_IConsoleSaveable)                                                           \
        return static_cast<io::IConsoleSaveable*>(self);                                           \
    return 0;                                                                                      \
}                                                                                                  \
unsigned int cls::getClassID() const { return CID_##cls; }                                         \
void* cls::queryImplementation(unsigned int classId)                                               \
{                                                                                                  \
    if (classId == CID_##cls)                                                                      \
        return this;                                                                               \
    if (classId == CID_ObjectTemplate)                                                             \
        return this;                                                                               \
    return 0;                                                                                      \
}

// SpriteParticleSystemTemplate (type code 0) - ctor 0x82122F0
SpriteParticleSystemTemplate::SpriteParticleSystemTemplate()
    : m_refCount(1)                                  // +0x48
{
}
BF2_PARTICLE_LEAF_COMMON(SpriteParticleSystemTemplate, 0, 0x82122F0)

// . The manager lookup/create is followed by a separately guarded default replay;
// keep that split, including the final second derived-state refresh.
void SpriteParticleSystemTemplate::templateInitialize()
{
    geom::IParticleSystemManager* const manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_impl = manager->createParticleSystem(0, getName());

    if (m_impl)
    {
        setParticleType(std::string("Sorted"));
        setEmitterType(std::string("Standard"));
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

IObject* SpriteParticleSystemTemplate::createObject() const
{
    const_cast<SpriteParticleSystemTemplate*>(this)->updateFlags(0x20, 0);
    return 0;
}

// setParticleType - 0x8212FE0, 151 B: parse against SpriteParticleSystemTypeNames[0..2]; on a
// match keep the token (+0x4C); the impl push (ELF +0x1CC / PE +0x1C8, followed by derived-state
// refresh at ELF +0x0C / PE +0x08) runs either WAY and pushes 0 for an unknown token, as shipped.
void SpriteParticleSystemTemplate::setParticleType(const std::string& name)
{
    int particleType = 0;
    for (int i = 0; i <= 2; ++i)
    {
        if (compareIgnoreCase(name.c_str(), SpriteParticleSystemTypeNames[i]) == 0)
        {
            particleType = i;
            m_particleTypeName = name;               // +0x4C
            break;
        }
    }
    effects::cardsOf(this).solid = particleType == 0 ? effects::Cards().solid : 0.0f;        // [CHOSEN, not recovered] docs/effects.md: fire and sparks only add light
    if (m_impl)
    {
        static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->setParticleType(particleType);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

// setDrawOrder - ELF 0x8213100, 126 B (vslot +0x138). Sprite probes only the two authored
// ParticleDrawOrderNames entries; unlike Mesh it does not reach the adjacent "Low". No local
// store; the impl arm (ELF +0x1D4 / PE +0x1D0 plus refresh) runs either way with zero on a miss.
void SpriteParticleSystemTemplate::setDrawOrder(const std::string& name)
{
    int drawOrder = 0;
    for (int i = 0; i <= 1; ++i)
    {
        if (compareIgnoreCase(name.c_str(), ParticleDrawOrderNames[i]) == 0)
        {
            drawOrder = i;
            break;
        }
    }
    if (m_impl)
    {
        static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->setDrawOrder(drawOrder);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

// MeshParticleSystemTemplate (type code 1) - ctor 0x82038E0
MeshParticleSystemTemplate::MeshParticleSystemTemplate()
    : m_refCount(1)                                  // +0x48
{
}
BF2_PARTICLE_LEAF_COMMON(MeshParticleSystemTemplate, 1, 0x82038E0)

// . Unlike Sprite, every operation remains inside the manager-present arm and the
// final refresh is unguarded after create/default replay.
void MeshParticleSystemTemplate::templateInitialize()
{
    geom::IParticleSystemManager* const manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
    {
        m_impl = manager->createParticleSystem(1, getName());
        setEmitterType(std::string("Standard"));
        setBlendMode(std::string("AlphaBlend"));
        m_impl->refreshDerivedState();
    }
}

IObject* MeshParticleSystemTemplate::createObject() const
{
    if ((getFlags() & 0x20) == 0)
    {
        MeshParticleSystemTemplate* self = const_cast<MeshParticleSystemTemplate*>(this);
        self->updateFlags(0x20, 0);
        preCache();                                  // through the virtual, as shipped
    }
    return 0;
}

void MeshParticleSystemTemplate::preCache() const
{
    if ((getFlags() & 0x20) == 0)
    {
        ObjectTemplate::preCache();
#if !DEDICATED
        // BF2.exe 0x0064CDB3..0x0064CDFD warms geometry with a temporary instance.
        // Preserve both virtual name reads and all three resource null guards.
        if (g_geometryTemplateManager && !getGeometry().empty())
        {
            geom::IGeometryTemplate* const geometryTemplate =
                static_cast<geom::IGeometryTemplateManager*>(g_geometryTemplateManager)
                    ->getTemplate(getGeometry());
            if (geometryTemplate)
            {
                IBase* const instance = static_cast<IBase*>(geometryTemplate->createInstance());
                if (instance)
                    instance->release();
            }
        }
#endif
    }
}

// setBlendMode - 0x8203D50, 151 B: ParticleBlendModeNames[0..1]; a match keeps the token (+0x4C);
// the impl arm (ELF +0x1E4 / PE +0x1E0 plus derived-state refresh) runs either way with 0 for an
// unknown token.
void MeshParticleSystemTemplate::setBlendMode(const std::string& name)
{
    int blendMode = 0;
    for (int i = 0; i <= 1; ++i)
    {
        if (compareIgnoreCase(name.c_str(), ParticleBlendModeNames[i]) == 0)
        {
            blendMode = i;
            m_blendModeName = name;                  // +0x4C
            break;
        }
    }
    if (m_impl)
    {
        static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->setBlendMode(blendMode);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

// setDrawOrder - 0x8204560, 126 B: ParticleDrawOrderNames[0..2] (index 2 is the adjacency entry
// "Low" - see the table note), NO local store; the impl arm (vslot +0x1D4 + poke) runs either way.
void MeshParticleSystemTemplate::setDrawOrder(const std::string& name)
{
    int drawOrder = 0;
    for (int i = 0; i <= 2; ++i)
    {
        if (compareIgnoreCase(name.c_str(), ParticleDrawOrderNames[i]) == 0)
        {
            drawOrder = i;
            break;
        }
    }
    if (m_impl)
    {
        static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->setDrawOrder(drawOrder);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

// NonScreenAlignedParticleSystemTemplate (type code 4) - ctor 0x8204D30
NonScreenAlignedParticleSystemTemplate::NonScreenAlignedParticleSystemTemplate()
    : m_refCount(1)                                  // +0x48
{
}
BF2_PARTICLE_LEAF_COMMON(NonScreenAlignedParticleSystemTemplate, 4, 0x8204D30)

// manager lookup and create only; this leaf replays no defaults here.
void NonScreenAlignedParticleSystemTemplate::templateInitialize()
{
    geom::IParticleSystemManager* const manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_impl = manager->createParticleSystem(4, getName());
}

IObject* NonScreenAlignedParticleSystemTemplate::createObject() const
{
    const_cast<NonScreenAlignedParticleSystemTemplate*>(this)->updateFlags(0x20, 0);
    return 0;
}

// TrailSystemTemplate (type code 2) - ctor 0x8213E10
TrailSystemTemplate::TrailSystemTemplate()
    : m_refCount(1)                                  // +0x48
{
}
BF2_PARTICLE_LEAF_COMMON(TrailSystemTemplate, 2, 0x8213E10)

// . setEmitRadius itself refreshes the render template, and the body performs one
// additional guarded refresh afterwards; the duplicate call is shipped and preserved.
void TrailSystemTemplate::templateInitialize()
{
    geom::IParticleSystemManager* const manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
    {
        m_impl = manager->createParticleSystem(2, getName());
        setEmitterType(std::string("Standard"));
        Vec3 radius = { 1.0f, 1.0f, 0.0f };
        setEmitRadius(radius);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

IObject* TrailSystemTemplate::createObject() const
{
    const_cast<TrailSystemTemplate*>(this)->updateFlags(0x20, 0);
    return 0;
}

// ParticleSystemEmitterTemplate (type code 3) - ctor 0x820D190
ParticleSystemEmitterTemplate::ParticleSystemEmitterTemplate()
    : m_refCount(1)                                  // +0x44 the direct-branch offset
{
}
BF2_PARTICLE_LEAF_COMMON(ParticleSystemEmitterTemplate, 3, 0x820D190)

// create, replay Standard, then unconditionally refresh within manager-present.
void ParticleSystemEmitterTemplate::templateInitialize()
{
    geom::IParticleSystemManager* const manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
    {
        m_impl = manager->createParticleSystem(3, getName());
        setEmitterType(std::string("Standard"));
        m_impl->refreshDerivedState();
    }
}

IObject* ParticleSystemEmitterTemplate::createObject() const
{
    const_cast<ParticleSystemEmitterTemplate*>(this)->updateFlags(0x20, 0);
    return 0;
}

#undef BF2_PARTICLE_LEAF_COMMON

// Renderer-forwarding leaf accessors retain their individual null policies.
// Enum getters default to zero; sprite particle type returns through a const-int reference.
// Mesh geometry defaults to the empty string, while emitter template-name access is unguarded.
// Preserve setter-specific refresh calls; geometry/template-name setters skip them.

// MeshParticleSystemTemplate
// Impl is the type-1 descriptor. ELF 0x8204660 / 0x8204690, 40 B / 39 B; impl ELF +0x1CC / +0x1D0.
void MeshParticleSystemTemplate::setGeometry(const std::string& name)
{
    if (m_impl)
        static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->setGeometry(name);
}

const std::string& MeshParticleSystemTemplate::getGeometry() const
{
    if (!m_impl)
        return getEmptyString();                  // the family's only null fallback - shipped
    return static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->getGeometry();
}

// setWriteZ / getWriteZ - ELF 0x82048A0 / 0x82048F0, 67 B / 30 B, every instruction
// (G1). The impl-forward / impl-pull pair of this family: impl ELF +0x1DC (the byte, `movzx`) then
// the derived-state refresh (+0x0C) behind a RE-read of the impl, and ELF +0x1E0 for the getter.
// The getter is unguarded, as shipped. The mesh-only `writeZ` console binding (ConsoleClass311)
// is their one caller.
void MeshParticleSystemTemplate::setWriteZ(bool value)
{
    if (m_impl)
    {
        static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->setWriteZ(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

bool MeshParticleSystemTemplate::getWriteZ() const
{
    return static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->getWriteZ();
}

// / 0x8204630, 35 B each; impl ELF +0x1E8 / +0x1D8. Guarded, zero on a null impl.
int MeshParticleSystemTemplate::getParticleBlendModeEnum() const
{
    if (!m_impl)
        return 0;
    return static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->getBlendMode();
}

int MeshParticleSystemTemplate::getParticleDrawOrderEnum() const
{
    if (!m_impl)
        return 0;
    return static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->getDrawOrder();
}

// The rotation trio - ELF 0x82046C0/0x8204730, 0x8204760/0x82047D0, 0x8204800/0x8204870.
// setters (guarded + poke), 47 B getters (unguarded, sret). Impl ELF +0x1EC..+0x200.
#define BF2_PARTICLE_ROT_PAIR(CLS, IFACE, NAME)                                                   \
    void CLS::set##NAME(Vec3 value)                                                                \
    {                                                                                              \
        if (m_impl)                                                                                \
        {                                                                                          \
            static_cast<geom::IFACE*>(m_impl)->set##NAME(value);                                   \
            if (m_impl)                                                                            \
                m_impl->refreshDerivedState();                                                     \
        }                                                                                          \
    }                                                                                              \
    Vec3 CLS::get##NAME() const                                                                    \
    {                                                                                              \
        return static_cast<geom::IFACE*>(m_impl)->get##NAME();                                     \
    }

BF2_PARTICLE_ROT_PAIR(MeshParticleSystemTemplate, IParticleSystemTemplateType1, RandomRotation)
BF2_PARTICLE_ROT_PAIR(MeshParticleSystemTemplate, IParticleSystemTemplateType1, RandomRotationSpeed)
BF2_PARTICLE_ROT_PAIR(MeshParticleSystemTemplate, IParticleSystemTemplateType1, RotationSpeed)

// SpriteParticleSystemTemplate
// (37 B) / 0x82131D0 (35 B); impl ELF +0x1D0 / +0x1D8. Both guarded, zero on null.
// The two extra bytes in the first are its `mov eax, [eax]`: its slot returns `const int&`.
int SpriteParticleSystemTemplate::getParticleTypeEnum() const
{
    if (!m_impl)
        return 0;
    return static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getParticleTypeRef();
}

int SpriteParticleSystemTemplate::getParticleDrawOrderEnum() const
{
    if (!m_impl)
        return 0;
    return static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getDrawOrder();
}

// BF2.exe 0x64C200/0x64C220; ELF 0x82138F0/0x8213920.
// Setters tolerate an absent renderer descriptor; getters retain the shipped unguarded dispatch.
void SpriteParticleSystemTemplate::setWindSpeedAgeDistance(float value)
{
    if (m_impl)
        static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->setWindSpeedAgeDistance(value);
}
float SpriteParticleSystemTemplate::getWindSpeedAgeDistance() const
{
    return static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getWindSpeedAgeDistance();
}

// BF2.exe 0x64C230/0x64C250; ELF 0x8213940/0x8213970.
void SpriteParticleSystemTemplate::setWindAgingFactor(float value)
{
    if (m_impl)
        static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->setWindAgingFactor(value);
}
float SpriteParticleSystemTemplate::getWindAgingFactor() const
{
    return static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getWindAgingFactor();
}

// ParticleSystemEmitterTemplate
// Impl is the type-3 descriptor - which derives from the base interface, not the sprite one, the
// same way this class does. ELF 0x820DAE0 (40 B) / 0x820DB10 (27 B); impl ELF +0x168 / +0x16C.
// The setter has no poke; the getter has no guard.
void ParticleSystemEmitterTemplate::setParticleSystemTemplate(const std::string& name)
{
    if (m_impl)
        static_cast<geom::IParticleSystemEmitterTemplate*>(m_impl)->setParticleSystemTemplate(name);
}

const std::string& ParticleSystemEmitterTemplate::getParticleSystemTemplate()
{
    return static_cast<geom::IParticleSystemEmitterTemplate*>(m_impl)->getParticleSystemTemplate();
}

BF2_PARTICLE_ROT_PAIR(ParticleSystemEmitterTemplate, IParticleSystemEmitterTemplate, RandomRotation)
BF2_PARTICLE_ROT_PAIR(ParticleSystemEmitterTemplate, IParticleSystemEmitterTemplate, RandomRotationSpeed)
BF2_PARTICLE_ROT_PAIR(ParticleSystemEmitterTemplate, IParticleSystemEmitterTemplate, RotationSpeed)

#undef BF2_PARTICLE_ROT_PAIR

// / 0x820DC20, 67 B / 27 B; impl ELF +0x188 / +0x18C. Guarded setter with the poke,
// unguarded getter - the plain shape the family note describes.
void ParticleSystemEmitterTemplate::setSpeedFromParticle(float value)
{
    if (m_impl)
    {
        static_cast<geom::IParticleSystemEmitterTemplate*>(m_impl)->setSpeedFromParticle(value);
        if (m_impl)
            m_impl->refreshDerivedState();
    }
}

float ParticleSystemEmitterTemplate::getSpeedFromParticle() const
{
    return static_cast<geom::IParticleSystemEmitterTemplate*>(m_impl)->getSpeedFromParticle();
}

// Returns an owned string from the name table indexed by this object's virtual enum getter.
// Null implementations inherit enum zero. Keep by-value returns and the shared three-entry draw-order table;
// mesh setter probing retains its original adjacency overrun.
std::string MeshParticleSystemTemplate::getBlendMode() const
{
    return ParticleBlendModeNames[getParticleBlendModeEnum()];
}

std::string MeshParticleSystemTemplate::getDrawOrder() const
{
    return ParticleDrawOrderNames[getParticleDrawOrderEnum()];
}

std::string SpriteParticleSystemTemplate::getParticleType() const
{
    return SpriteParticleSystemTypeNames[getParticleTypeEnum()];
}

std::string SpriteParticleSystemTemplate::getDrawOrder() const
{
    return ParticleDrawOrderNames[getParticleDrawOrderEnum()];
}

// BF2.exe 0x0064FB30 / ELF 0x0820E2A0. Every value is emitted, in this order;
// descriptor getters intentionally have no blanket null fallback on save paths.
bool ParticleSystemTemplateBase::makeScript(io::IStream* stream)
{
    if (!ObjectTemplate::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.showInFirstPerson " << m_byte40 << std::endl;
    out << "ObjectTemplate.showInThirdPerson " << m_byte41 << std::endl;
    out << "ObjectTemplate.emitPrio " << getEmitPrio() << std::endl;
    out << "ObjectTemplate.lodDistance " << getLodDistance() << std::endl;
    out << "ObjectTemplate.qualityLevel " << getQualityLevel() << std::endl;
    out << "ObjectTemplate.emitterType " << SpriteParticleEmitterTypeNames[m_emitterType] << std::endl;
    out << "ObjectTemplate.isLocalSystem " << getIsLocalSystem() << std::endl;
    out << "ObjectTemplate.emitRadius " << m_impl->getEmitRadius() << std::endl;
    out << "ObjectTemplate.emitRangeX " << getEmitRangeX() << std::endl;
    out << "ObjectTemplate.emitRangeY " << getEmitRangeY() << std::endl;
    out << "ObjectTemplate.emitRangeZ " << getEmitRangeZ() << std::endl;
    out << "ObjectTemplate.randomRadialDirection " << getRandomRadialDirection() << std::endl;
    out << "ObjectTemplate.radialDirection " << getRadialDirection() << std::endl;
    out << "ObjectTemplate.emitFrequency " << m_impl->getEmitFrequency() << std::endl;
    out << "ObjectTemplate.preWarmTime " << m_impl->getPreWarmTime() << std::endl;
    out << "ObjectTemplate.emitTime " << m_impl->getEmitTime() << std::endl;
    out << "ObjectTemplate.emitDelay " << m_impl->getEmitDelay() << std::endl;
    out << "ObjectTemplate.isLooping " << m_impl->getIsLooping() << std::endl;
    out << "ObjectTemplate.emitSpeed " << m_impl->getEmitSpeed() << std::endl;
    out << "ObjectTemplate.emitDirection " << m_impl->getEmitDirection() << std::endl;
    out << "ObjectTemplate.timeToLive " << m_impl->getTimeToLive() << std::endl;
    out << "ObjectTemplate.randomTimeToLive " << m_impl->getRandomTimeToLive() << std::endl;
    out << "ObjectTemplate.windAffectionFactor " << m_impl->getWindAffectionFactor() << std::endl;
    out << "ObjectTemplate.forceToWaterSurface " << m_impl->getForceToWaterSurface() << std::endl;
    out << "ObjectTemplate.waterSurfaceOffset " << m_impl->getWaterSurfaceOffset() << std::endl;
    out << "ObjectTemplate.rotationGraph " << m_impl->getRotationGraph() << std::endl;
    out << "ObjectTemplate.alignRotationToSpeed " << m_impl->getAlignRotationToSpeed() << std::endl;
    out << "ObjectTemplate.transparencyGraph " << m_impl->getTransparencyGraph() << std::endl;
    out << "ObjectTemplate.gravity " << m_impl->getGravity() << std::endl;
    out << "ObjectTemplate.gravityGraph " << m_impl->getGravityGraph() << std::endl;
    out << "ObjectTemplate.airResistanceGraph " << m_impl->getAirResistanceGraph() << std::endl;
    out << "ObjectTemplate.emitSpeedGraph " << m_impl->getEmitSpeedGraph() << std::endl;
    out << "ObjectTemplate.randomSpeed " << m_impl->getRandomSpeed() << std::endl;
    out << "ObjectTemplate.randomDirectionAngle " << m_impl->getRandomDirectionAngle() << std::endl;
    out << "ObjectTemplate.airResistance " << m_impl->getAirResistance() << std::endl;
    out << "ObjectTemplate.collisionEnable " << m_impl->getCollisionEnable() << std::endl;
    out << "ObjectTemplate.collisionSpeedAlongNormal " << m_impl->getCollisionSpeedAlongNormal() << std::endl;
    out << "ObjectTemplate.collisionSpeedAlongPlane " << m_impl->getCollisionSpeedAlongPlane() << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// BF2.exe 0x00650540 / ELF 0x08210770. The two conditional getters are called
// again for output; light affection includes zero and excludes unordered values.
bool SpriteParticleSystemTemplateBase::makeScript(io::IStream* stream)
{
    if (!ParticleSystemTemplateBase::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.randomSize " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getRandomSize() << std::endl;
    out << "ObjectTemplate.particleMaxSize " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getParticleMaxSize() << std::endl;
    out << "ObjectTemplate.sizeGraph " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getSizeGraph() << std::endl;
    out << "ObjectTemplate.randomIntensity " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getRandomIntensity() << std::endl;
    out << "ObjectTemplate.lightMapIntensityOffset " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getLightMapIntensityOffset() << std::endl;
    if (static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getLightAffectionFactor() >= 0.0f)
        out << "ObjectTemplate.lightAffectionFactor " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getLightAffectionFactor() << std::endl;
    out << "ObjectTemplate.color1 " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getColor1() << std::endl;
    out << "ObjectTemplate.color2 " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getColor2() << std::endl;
    out << "ObjectTemplate.colorBlendGraph " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getColorBlendGraph() << std::endl;
    out << "ObjectTemplate.alphaCull " << static_cast<geom::IParticleSpriteSystemTemplate*>(m_impl)->getAlphaCull() << std::endl;
    if (getIsStaticSystem()) out << "ObjectTemplate.isStaticSystem " << getIsStaticSystem() << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// BF2.exe 0x0064CE10 / ELF 0x08203E90.
bool MeshParticleSystemTemplate::makeScript(io::IStream* stream)
{
    if (!SpriteParticleSystemTemplateBase::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.randomRotation " << getRandomRotation() << std::endl;
    out << "ObjectTemplate.randomRotationSpeed " << getRandomRotationSpeed() << std::endl;
    out << "ObjectTemplate.rotationSpeed " << getRotationSpeed() << std::endl;
    out << "ObjectTemplate.directionalScale " << getDirectionalScale() << std::endl;
    out << "ObjectTemplate.blendMode " << getBlendMode() << std::endl;
    out << "ObjectTemplate.drawOrder " << ParticleDrawOrderNames[getParticleDrawOrderEnum()] << std::endl;
    out << "ObjectTemplate.writeZ " << static_cast<geom::IParticleSystemTemplateType1*>(m_impl)->getWriteZ() << std::endl;
    out << "ObjectTemplate.geometry " << getGeometry() << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// BF2.exe 0x0064DC00 / ELF 0x0820D520.
bool ParticleSystemEmitterTemplate::makeScript(io::IStream* stream)
{
    if (!ParticleSystemTemplateBase::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.randomRotation " << getRandomRotation() << std::endl;
    out << "ObjectTemplate.randomRotationSpeed " << getRandomRotationSpeed() << std::endl;
    out << "ObjectTemplate.rotationSpeed " << getRotationSpeed() << std::endl;
    out << "ObjectTemplate.speedFromParticle " << getSpeedFromParticle() << std::endl;
    out << "ObjectTemplate.particleSystemTemplate " << getParticleSystemTemplate() << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// BF2.exe 0x0064C310 / ELF 0x08212750. The animation descriptor is captured before
// animationEnable; the remaining descriptor reads still reload the member.
bool SpriteParticleSystemTemplate::makeScript(io::IStream* stream)
{
    if (!SpriteParticleSystemTemplateBase::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.particleType " << SpriteParticleSystemTypeNames[getParticleTypeEnum()] << std::endl;
    out << "ObjectTemplate.drawOrder " << ParticleDrawOrderNames[getParticleDrawOrderEnum()] << std::endl;
    out << "ObjectTemplate.randomRotation " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getRandomRotation() << std::endl;
    out << "ObjectTemplate.randomRotationSpeed " << getRandomRotationSpeed() << std::endl;
    out << "ObjectTemplate.rotationSpeed " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getRotationSpeed() << std::endl;
    out << "ObjectTemplate.pivotOffset " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getPivotOffset() << std::endl;
    out << "ObjectTemplate.selfShadowIntensity " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getSelfShadowIntensity() << std::endl;
    out << "ObjectTemplate.textureName " << getTextureName() << std::endl;
    geom::IParticleSystemTemplateType0* const animation = static_cast<geom::IParticleSystemTemplateType0*>(m_impl);
    out << "ObjectTemplate.animationEnable " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getAnimationEnable() << std::endl;
    out << "ObjectTemplate.animationSpeed " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getAnimationSpeed() << std::endl;
    out << "ObjectTemplate.animationPlayOnce " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getAnimationPlayOnce() << std::endl;
    out << "ObjectTemplate.setAnimationFrameWidthRelative " << animation->getAnimationFrameWidthRelative() << std::endl;
    out << "ObjectTemplate.setAnimationFrameHeightRelative " << animation->getAnimationFrameHeightRelative() << std::endl;
    out << "ObjectTemplate.animationRandomizedStartFrame " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getAnimationRandomizedStartFrame() << std::endl;
    out << "ObjectTemplate.animationFrameCount " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getAnimationFrameCount() << std::endl;
    out << "ObjectTemplate.animationFrameCountX " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getAnimationFrameCountX() << std::endl;
    if (static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getNearCullingEnable())
        out << "ObjectTemplate.nearCullingEnable " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getNearCullingEnable() << std::endl;
    if (static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getWindAgingFactor() > 0.0f)
    {
        out << "ObjectTemplate.windAgingFactor " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getWindAgingFactor() << std::endl;
        out << "ObjectTemplate.windSpeedAgeDistance " << static_cast<geom::IParticleSystemTemplateType0*>(m_impl)->getWindSpeedAgeDistance() << std::endl;
    }
    out << effects::script(getName());                                 // [CHOSEN, not recovered] docs/effects.md
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// BF2.exe 0x0064E0F0 / ELF 0x08205030.
bool NonScreenAlignedParticleSystemTemplate::makeScript(io::IStream* stream)
{
    if (!SpriteParticleSystemTemplateBase::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.randomRotation " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getRandomRotation() << std::endl;
    out << "ObjectTemplate.randomRotationSpeed " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getRandomRotationSpeed() << std::endl;
    out << "ObjectTemplate.rotationSpeed " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getRotationSpeed() << std::endl;
    out << "ObjectTemplate.pivotOffset " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getPivotOffset() << std::endl;
    out << "ObjectTemplate.selfShadowIntensity " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getSelfShadowIntensity() << std::endl;
    out << "ObjectTemplate.textureName " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getTextureName() << std::endl;
    geom::IParticleSystemTemplateType4* const animation = static_cast<geom::IParticleSystemTemplateType4*>(m_impl);
    out << "ObjectTemplate.animationEnable " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getAnimationEnable() << std::endl;
    out << "ObjectTemplate.animationSpeed " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getAnimationSpeed() << std::endl;
    out << "ObjectTemplate.animationPlayOnce " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getAnimationPlayOnce() << std::endl;
    out << "ObjectTemplate.setAnimationFrameWidthRelative " << animation->getAnimationFrameWidthRelative() << std::endl;
    out << "ObjectTemplate.setAnimationFrameHeightRelative " << animation->getAnimationFrameHeightRelative() << std::endl;
    out << "ObjectTemplate.animationRandomizedStartFrame " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getAnimationRandomizedStartFrame() << std::endl;
    out << "ObjectTemplate.animationFrameCount " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getAnimationFrameCount() << std::endl;
    out << "ObjectTemplate.animationFrameCountX " << static_cast<geom::IParticleSystemTemplateType4*>(m_impl)->getAnimationFrameCountX() << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// BF2.exe 0x0064D510 / ELF 0x08214800.
bool TrailSystemTemplate::makeScript(io::IStream* stream)
{
    if (!SpriteParticleSystemTemplateBase::makeScript(stream)) return false;
    std::ostringstream out;
    out << "ObjectTemplate.textureName " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getTextureName() << std::endl;
    geom::IParticleSystemTemplateType2* const animation = static_cast<geom::IParticleSystemTemplateType2*>(m_impl);
    out << "ObjectTemplate.animationEnable " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getAnimationEnable() << std::endl;
    out << "ObjectTemplate.animationSpeed " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getAnimationSpeed() << std::endl;
    out << "ObjectTemplate.setAnimationFrameWidthRelative " << animation->getAnimationFrameWidthRelative() << std::endl;
    out << "ObjectTemplate.setAnimationFrameHeightRelative " << animation->getAnimationFrameHeightRelative() << std::endl;
    out << "ObjectTemplate.animationFrameCount " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getAnimationFrameCount() << std::endl;
    out << "ObjectTemplate.animationFrameCountX " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getAnimationFrameCountX() << std::endl;
    out << "ObjectTemplate.fadeInFactor " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getFadeInFactor() << std::endl;
    out << "ObjectTemplate.fadeOutFactor " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getFadeOutFactor() << std::endl;
    out << "ObjectTemplate.textureTileFactor " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getTextureTileFactor() << std::endl;
    out << "ObjectTemplate.textureOffsetVelocity " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getTextureOffsetVelocity() << std::endl;
    out << "ObjectTemplate.numPlanes " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getNumPlanes() << std::endl;
    out << "ObjectTemplate.minTrailVelocity " << static_cast<geom::IParticleSystemTemplateType2*>(m_impl)->getMinTrailVelocity() << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}

// ELF 0x08203E70/0x08203E80, 0x0820D500/0x0820D510, 0x082147E0/0x082147F0.
// These binary hooks refuse serialization without accessing the stream.
bool MeshParticleSystemTemplate::writeBinary(io::IStream*) const { return false; }
bool MeshParticleSystemTemplate::readBinary(io::IStream*) { return false; }
bool ParticleSystemEmitterTemplate::writeBinary(io::IStream*) const { return false; }
bool ParticleSystemEmitterTemplate::readBinary(io::IStream*) { return false; }
bool TrailSystemTemplate::writeBinary(io::IStream*) const { return false; }
bool TrailSystemTemplate::readBinary(io::IStream*) { return false; }

} // namespace world
} // namespace hfe
} // namespace dice
