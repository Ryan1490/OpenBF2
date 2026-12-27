// [CHOSEN, not recovered] Sound rework: the sound classifier (docs/retail-fixes.md). Nothing here
// exists in BF2.exe. No folder or weapon name is involved: a sound is what its owner makes it - an
// engine, a firearm, the effect of a detonation - and a firearm is what its projectile makes it.

#include "SoundClassifier.h"

#if !DEDICATED

#include "BfSound.h"
#include "SoundObjectTemplate.h"
#include "SoundEngine/SoundCategory.h"
#include "SoundEngine/AmbienceRole.h"
#include "../Core/Ids.h"
#include "../Game/Objects/Base/BundleTemplate.h"
#include "../Game/Objects/EngineTemplate.h"
#include "../Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../Game/Objects/GenericFireArmTemplate.h"
#include "../Game/Objects/FireCompTemplate.h"
#include "../Game/Objects/AmmoCompTemplate.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/PlayerControlObjectTemplate.h"
#include "../Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../Game/Objects/Projectiles/ProjectileCompTemplates.h"
#include "../Game/Objects/VehicleHudCompTemplate.h"
#include "../Physics/MMCell.h"
#include "../Physics/MaterialManager.h"
#include "../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <set>
#include <vector>
#include "../../Instrumentation/SoundTrace.h"

namespace dice {
namespace hfe {

namespace world { extern IBase* materialManager; }          // Core/Globals.cpp

using namespace world;

namespace {

const unsigned int kSoundClass = 9986001u;

// What a rule sets: a category, or one of these.
enum { RuleCategory = 0, RuleGain, RuleRange, RuleLayers };
struct Rule { int kind; int category; float value; std::string pattern; };
std::vector<Rule> s_rules;
bool s_classified = false, s_rulesChanged = false;

std::string lowered(const std::string& s)
{
    std::string out(s);
    for (std::string::size_type i = 0; i < out.size(); ++i)
        out[i] = out[i] == '\\' ? '/' : (char) std::tolower((unsigned char) out[i]);
    return out;
}

// The pieces between the stars, in order, anywhere in the text.
bool matches(const std::string& text, const std::string& pattern)
{
    std::string::size_type at = 0, from = 0;
    while (from <= pattern.size())
    {
        std::string::size_type star = pattern.find('*', from);
        if (star == std::string::npos)
            star = pattern.size();
        if (star > from)
        {
            const std::string piece = pattern.substr(from, star - from);
            at = text.find(piece, at);
            if (at == std::string::npos)
                return false;
            at += piece.size();
        }
        from = star + 1;
    }
    return true;
}

// When two owners claim one effect or sound, the louder role wins.
int weight(int category)
{
    switch (category)
    {
    case soundmix::Explosion:  return 9;
    case soundmix::Cannon:     return 8;
    case soundmix::Heavy:      return 7;
    case soundmix::Launcher:   return 6;
    case soundmix::Weapon:     return 5;
    case soundmix::Projectile: return 4;
    case soundmix::Impact:     return 3;
    case soundmix::Footstep:
    case soundmix::Death:      return 4;                // known for certain, the material table is not
    case soundmix::Other:      return 0;
    case soundmix::Ambience:   return 1;
    default:                   return 2;
    }
}

bool isEffect(unsigned int cid)
{
    return cid == CID_EffectBundleTemplate || cid == CID_WheelEffectBundleTemplate
        || cid == CID_AirDraftEffectBundleTemplate || cid == CID_GroundEffectBundleTemplate;
}

bool isVehicle(int category) { return category >= soundmix::Jet && category <= soundmix::Vehicle; }

struct Claim { int category; std::string owner; bool shared = false; };

const int Unknown = -1;                                 // a firearm whose projectile does not exist

class Classifier
{
public:
    void run();

private:
    typedef std::list<IObjectTemplate*> Templates;

    BundleTemplate* bundle(IObjectTemplate* t) const
    {
        return static_cast<BundleTemplate*>(t->queryImplementation(CID_BundleTemplate));
    }
    IObjectTemplate* find(const std::string& name) const { return objectTemplateManager->getTemplate(name); }

    // TimedSound.h: an engine and a projectile each play one sound by its name, without carrying it.
    IObjectTemplate* timedSound(IObjectTemplate* t) const
    {
        const unsigned int cid = t->getClassID();
        IObjectTemplate* const sound = cid == CID_EngineTemplate ? find("S_" + t->getName() + "_Flyby")
                             : cid == CID_GenericProjectileTemplate ? find("S_" + t->getName() + "_Incoming") : 0;
        return sound && sound->getClassID() == kSoundClass ? sound : 0;
    }

    void claimEffect(IObjectTemplate* effect, int category, const std::string& owner, int depth = 0);
    void claimSound(IObjectTemplate* sound, int category, const std::string& owner);
    void readProjectile(GenericProjectileTemplate* t);
    void readArmor(IObjectTemplate* t);
    void readMaterials();
    int  firearmCategory(GenericFireArmTemplate* t) const;
    const char* roleOf(const Claim&, int category, bool layer, const std::string& name) const;
    int  ownerCategory(IObjectTemplate* t) const;
    int  vehicleKind(PlayerControlObjectTemplate* t) const;
    void spreadKind(IObjectTemplate* t, int kind, int depth = 0);
    void readVehicles(const Templates& all);
    void ownersOf(IObjectTemplate* t, std::set<std::string>& out, int depth = 0) const;
    void readChildren(IObjectTemplate* t);
    void collectLayers(IObjectTemplate* effect, std::vector<IObjectTemplate*>& out, int depth = 0) const;
    void readLayers(IObjectTemplate* firearm);
    int  applyLayers(IObjectTemplate* t, bool wanted);
    void apply(IObjectTemplate* t, std::FILE* report);

    std::map<IObjectTemplate*, Claim> m_effects;
    std::map<IObjectTemplate*, Claim> m_sounds;
    std::set<IObjectTemplate*>        m_carried;        // projectiles a soldier's weapon fires too
    std::map<IObjectTemplate*, GenericFireArmTemplate*> m_launchers; // null when shared
    std::map<IObjectTemplate*, int>   m_kinds;          // the vehicle each part belongs to
    std::map<IObjectTemplate*, std::vector<IObjectTemplate*> > m_parents;
    // The recordings of a shot that play together, nearest first: one group for each firearm.
    std::map<IObjectTemplate*, std::vector<std::vector<IObjectTemplate*> > > m_layers;
    std::set<int>                     m_blastMaterials; // materials of exploding projectiles
#if defined(_WIN64)
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only built during a sound capture.
    struct Evidence {
        unsigned flags = 0;
        std::string rejected;
    };
    soundtrace::Channel* m_trace = soundtrace::channel();
    int m_catalogSize = 0, m_textBytes = 0;
    std::map<IObjectTemplate*, Evidence> m_evidence;
    std::map<IObjectTemplate*, soundtrace::Record*> m_catalog;
    std::set<std::string> m_guns, m_missing;
    void alternative(IObjectTemplate*, const Claim&, int, const std::string&);
    void finishCatalog();
#endif
};

#if defined(_WIN64)
void Classifier::alternative(IObjectTemplate* t, const Claim& held, int category, const std::string& owner)
{
    if (held.category == category && held.owner == owner)
        return;
    Evidence& e = m_evidence[t];
    const bool lost = weight(held.category) >= weight(category);
    const int other = lost ? category : held.category;
    if (held.category != category) {
        e.flags |= soundtrace::DifferentOwners;
        if (weight(held.category) == weight(category))
            e.flags |= soundtrace::SameRank;
    }
    if (e.rejected.size() < 256) {
        if (!e.rejected.empty()) e.rejected += " | ";
        e.rejected += (lost ? owner : held.owner) + "=" +
            (other < 0 ? "unknown" : soundmix::categoryName(other));
    } else e.flags |= soundtrace::Truncated;
}

void Classifier::finishCatalog()
{
    // Only compare actual groups assembled by readLayers, never a global filename heuristic.
    for (const auto& layer : m_layers) {
        const auto first = m_catalog.find(layer.first);
        if (first == m_catalog.end()) continue;
        for (const auto& group : layer.second)
            for (auto* peer : group) {
                const auto second = m_catalog.find(peer);
                if (second != m_catalog.end() && first->second->category != second->second->category)
                    first->second->flags |= soundtrace::LayerMismatch;
            }
    }
    m_trace->textBytes = m_textBytes;
    m_trace->count = m_catalogSize;
    InterlockedIncrement(&m_trace->generation);
}
#endif

void Classifier::claimEffect(IObjectTemplate* effect, int category, const std::string& owner, int depth)
{
    if (!effect || depth > 8 || !isEffect(effect->getClassID()))
        return;
    std::map<IObjectTemplate*, Claim>::iterator it = m_effects.find(effect);
    if (it != m_effects.end() && it->second.owner != owner) it->second.shared = true;
#if defined(_WIN64)
    if (m_trace && it != m_effects.end())
        alternative(effect, it->second, category, owner);
#endif
    if (it != m_effects.end() && weight(it->second.category) >= weight(category))
        return;
    Claim& claim = m_effects[effect];
    claim.category = category;
    claim.owner    = owner;
    BundleTemplate* b = bundle(effect);
    for (int i = 0; b && i < b->getNoTemplates(); ++i)
        claimEffect(find(b->getTemplate(i)), category, owner, depth + 1);
}

void Classifier::claimSound(IObjectTemplate* sound, int category, const std::string& owner)
{
    std::map<IObjectTemplate*, Claim>::iterator it = m_sounds.find(sound);
    if (it != m_sounds.end() && it->second.owner != owner) it->second.shared = true;
#if defined(_WIN64)
    if (m_trace && it != m_sounds.end())
        alternative(sound, it->second, category, owner);
#endif
    if (it != m_sounds.end() && weight(it->second.category) >= weight(category))
        return;
    Claim& claim = m_sounds[sound];
    claim.category = category;
    claim.owner    = owner;
}

void Classifier::readProjectile(GenericProjectileTemplate* t)
{
    DefaultDetonationCompTemplate* d = static_cast<DefaultDetonationCompTemplate*>(
        t->queryComponent(IID_IProjectileDetonationCompTemplate));
    if (!d)
        return;
    const bool blast = d->getExplosionRadius() > 0.0f && d->getExplosionDamage() > 0.0f;
    const int category = blast ? soundmix::Explosion : soundmix::Impact;
    claimEffect(find(d->getEndEffectName()), category, t->getName());
    claimEffect(find(d->getWaterEndEffectName()), category, t->getName());
    if (blast)
    {
        m_blastMaterials.insert(t->getMaterial());
        m_blastMaterials.insert(d->getExplosionMaterial());
    }
}

// What plays at zero hit points and on the wreck is the destruction; what plays before is smoke and
// fire.
void Classifier::readArmor(IObjectTemplate* t)
{
    ArmorGLCompTemplate* a = static_cast<ArmorGLCompTemplate*>(t->queryComponent(IID_IArmorGLCompTemplate));
    if (!a)
        return;
    std::vector<std::pair<std::string, int> > effects;
    a->listEffects(effects);
    for (std::size_t i = 0; i < effects.size(); ++i)
        claimEffect(find(effects[i].first), effects[i].second <= 0 ? soundmix::Explosion : soundmix::Ambience,
                    t->getName());
}

void Classifier::readMaterials()
{
    MaterialManager* manager = static_cast<MaterialManager*>(materialManager);
    if (!manager)
        return;
    const std::map<unsigned int, Material*>& materials = manager->getMaterialMap();
    typedef std::map<unsigned int, Material*>::const_iterator It;
    for (It a = materials.begin(); a != materials.end(); ++a)
    {
        const bool blast = a->first != 0 && m_blastMaterials.count((int) a->first) != 0;
        for (It b = materials.begin(); b != materials.end(); ++b)
        {
            IMMCell* cell = manager->getCell(a->first, b->first);
            // Row 5500 is the soldier's: four steps by pose, then the body falling (SoldierSound).
            const bool steps = a->first == 5500u;
            for (int i = 0; cell && i < (steps ? 5 : 4); ++i)
            {
                const int category = steps ? (i == 4 ? soundmix::Death : soundmix::Footstep)
                                   : blast ? soundmix::Explosion : soundmix::Impact;
                claimEffect(cell->getEffectTemplate(i, false), category, "material");
                if (IObjectTemplate* sound = cell->getSoundTemplate(i, false))
                    claimSound(sound, steps ? category : (int) soundmix::Impact, "material");
            }
        }
    }
}

int Classifier::firearmCategory(GenericFireArmTemplate* t) const
{
    const bool carried = t->hasAnimationSystem1P();
    IObjectTemplate* found = find(t->m_projectileTemplateName);
    GenericProjectileTemplate* p = found && found->getClassID() == CID_GenericProjectileTemplate
                                 ? static_cast<GenericProjectileTemplate*>(found) : 0;
    if (!p)
        return carried ? (int) soundmix::Weapon : Unknown;
    float damage = p->m_projectileDamage, radius = 0.0f, blast = 0.0f;
    if (DefaultDetonationCompTemplate* d = static_cast<DefaultDetonationCompTemplate*>(
            p->queryComponent(IID_IProjectileDetonationCompTemplate)))
    {
        radius = d->getExplosionRadius();
        blast  = d->getExplosionDamage();
        if (blast > damage)
            damage = blast;
    }
    if (damage <= 0.0f)                                 // horns, flares, smoke, parachutes, loudspeakers
    {
        if (carried)
            return soundmix::Handling;
        std::map<IObjectTemplate*, int>::const_iterator kind = m_kinds.find(t);
        return kind != m_kinds.end() ? kind->second : (int) soundmix::Other;
    }
    if (carried)
        return radius > 0.0f && blast > 0.0f ? soundmix::Launcher : soundmix::Weapon;
    if (p->m_field1EC > 15.0f)
        return soundmix::Launcher;                      // it accelerates by itself, faster than it falls
    if (damage >= 200.0f || radius >= 8.0f)
        return soundmix::Cannon;
    // A light machine gun on a stand stays one: its round is a soldier's.
    return m_carried.count(p) ? soundmix::Weapon : soundmix::Heavy;
}

// [CHOSEN, not recovered] #15. Refine the diagnostic without changing the mix of an old mod.
// Only called when exporting a diagnostic, never from the audio thread or a weapon update.
const char* Classifier::roleOf(const Claim& claim, int category, bool layer, const std::string& name) const
{
    if (claim.shared) return "shared";
    const auto at = claim.owner.find(" > ");
    const bool effect = at != std::string::npos;
    IObjectTemplate* owner = claim.owner == "material" ? nullptr : find(claim.owner.substr(0,at));
    if (!owner) return soundmix::categoryName(category);
    const unsigned cid = owner->getClassID();
    if (cid == CID_GenericProjectileTemplate) {
        if (category == soundmix::Projectile) return "incoming";
        if (category == soundmix::Explosion) {
            if (owner->queryComponent(IID_IProjectileSeekCompTemplate) ||
                owner->queryComponent(IID_IProjectileFollowCompTemplate)) return "missile-blast";
            const auto shot = m_launchers.find(owner);
            if (shot != m_launchers.end() && shot->second) {
                GenericFireArmTemplate* gun = shot->second;
                if (firearmCategory(gun) == soundmix::Cannon) return "shell";
                if (gun->hasAnimationSystem1P() && gun->m_velocity > 0 && gun->m_velocity < 180 &&
                    static_cast<GenericProjectileTemplate*>(owner)->m_field1EC <= 0) return "grenade";
            }
        }
    }
    if (cid == CID_GenericFireArmTemplate && !(effect && !layer)) {
        GenericFireArmTemplate* gun = static_cast<GenericFireArmTemplate*>(owner);
        const std::string prefix = lowered("S_" + gun->getName() + "_");
        if (!layer && name.find(prefix + "fire") != 0)
            return name.find(prefix + "reload") == 0 ? "reload" : "handling";
        IObjectTemplate* projectile = find(gun->m_projectileTemplateName);
        if (projectile && projectile->getClassID() == CID_GenericProjectileTemplate) {
            soundmix::Shot s;
            s.velocity = gun->m_velocity;
            s.carried = gun->hasAnimationSystem1P();
            s.accelerates = static_cast<GenericProjectileTemplate*>(projectile)->m_field1EC > 15;
            s.guided = projectile->queryComponent(IID_IProjectileSeekCompTemplate) ||
                       projectile->queryComponent(IID_IProjectileFollowCompTemplate);
            const auto kind = m_kinds.find(gun);
            s.tank = kind != m_kinds.end() && kind->second == soundmix::Tank;
            if (auto* d = static_cast<DefaultDetonationCompTemplate*>(
                    projectile->queryComponent(IID_IProjectileDetonationCompTemplate)))
                s.explosive = d->getExplosionRadius()>0 && d->getExplosionDamage()>0;
            if (auto* fire = gun->queryComponent(IID_IWeaponFireCompTemplate))
                if (auto* f = static_cast<FireCompTemplate*>(fire->queryImplementation(CID_FireCompTemplate))) {
                    s.rpm = f->getRoundsPerMinute();
                    s.batch = f->getBatchSize();
                    for (int rate : f->getFireRates()) {
                        if (rate == 2) s.automatic = true;
                        if (rate == 1 && f->getBurstSize()>1) s.burst = true;
                    }
                }
            if (auto* ammo = gun->queryComponent(IID_IWeaponAmmoCompTemplate))
                if (auto* a = static_cast<AmmoCompTemplate*>(ammo->queryImplementation(CID_AmmoCompTemplate)))
                    s.capacity = a->getMagSize();
            if (const char* specific = s.role(category)) return specific;
        }
        return layer ? "shot-layer" : "shot";
    }
    if (cid == CID_AmbientEffectAreaTemplate && category == soundmix::Ambience) return "zone";
    if (effect && category == soundmix::Explosion && owner->queryComponent(IID_IArmorGLCompTemplate))
        return "destruction";
    if (effect) return "effect";
    if (cid == CID_EngineTemplate) return name == lowered("S_" + owner->getName() + "_Flyby") ? "flyby" : "engine";
    if (cid == CID_RotorTemplate) return "rotor";
    if (cid == CID_SpringTemplate) return "wheels";
    return isVehicle(category) ? "vehicle-part" : soundmix::categoryName(category);
}

// vehicleHud.vehicleType is the one thing every vehicle declares: the icon of its seat list.
int Classifier::vehicleKind(PlayerControlObjectTemplate* t) const
{
    if (VehicleHudCompTemplate* hud = static_cast<VehicleHudCompTemplate*>(
            t->queryComponent(IID_IVehicleHudCompTemplate)))
    {
        switch (hud->getVehicleType())
        {
        case 1: return soundmix::Apc;
        case 2: return soundmix::Heli;
        case 3: return soundmix::Jeep;
        case 4: return soundmix::Jet;
        case 5: return soundmix::AntiAir;
        case 6: return soundmix::Boat;
        default: break;                                 // 0 is the tank and the default too
        }
    }
    switch (t->getVehicleCategory())
    {
    case 1: return soundmix::Boat;                      // VCSea
    case 2: return soundmix::Jet;                       // VCAir
    case 3: return soundmix::Heli;                      // VCHelicopter
    default: break;
    }
    switch (t->getVehicleType())
    {
    case 0: case 1: return soundmix::Tank;              // VTHeavyTank, VTLightTank
    case 3:         return soundmix::Apc;
    case 8: case 20: return soundmix::AntiAir;          // VTAAGun, VTAA
    default:        return soundmix::Vehicle;
    }
}

void Classifier::spreadKind(IObjectTemplate* t, int kind, int depth)
{
    if (depth > 12 || isEffect(t->getClassID()) || !m_kinds.insert(std::make_pair(t, kind)).second)
        return;
    BundleTemplate* b = bundle(t);
    for (int i = 0; b && i < b->getNoTemplates(); ++i)
        if (IObjectTemplate* child = find(b->getTemplate(i)))
            spreadKind(child, kind, depth + 1);
}

// Who carries whom; then every part, seat and engine takes the kind of the vehicle it is bolted to.
void Classifier::readVehicles(const Templates& all)
{
    for (Templates::const_iterator it = all.begin(); it != all.end(); ++it)
    {
        BundleTemplate* b = *it && (*it)->getClassID() != kSoundClass ? bundle(*it) : 0;
        for (int i = 0; b && i < b->getNoTemplates(); ++i)
            if (IObjectTemplate* child = find(b->getTemplate(i)))
                m_parents[child].push_back(*it);
        if (IObjectTemplate* timed = b ? timedSound(*it) : 0)
            m_parents[timed].push_back(*it);
    }
    for (int pass = 0; pass < 2; ++pass)                // whole vehicles first, then what is left
        for (Templates::const_iterator it = all.begin(); it != all.end(); ++it)
        {
            if (!*it || ((*it)->getClassID() != CID_PlayerControlObjectTemplate
                         && (*it)->getClassID() != CID_AnimatedPlayerControlObjectTemplate))
                continue;
            if (pass || !m_parents.count(*it))
                spreadKind(*it, vehicleKind(static_cast<PlayerControlObjectTemplate*>(*it)));
        }
}

// The names a rule may use: everything that carries the sound, up to the vehicle.
void Classifier::ownersOf(IObjectTemplate* t, std::set<std::string>& out, int depth) const
{
    std::map<IObjectTemplate*, std::vector<IObjectTemplate*> >::const_iterator it = m_parents.find(t);
    if (it == m_parents.end() || depth > 12)
        return;
    for (std::size_t i = 0; i < it->second.size(); ++i)
    {
        IObjectTemplate* parent = it->second[i];
        // An effect is shared by everything that plays it: it answers to its own name only.
        if (out.insert(lowered(parent->getName())).second && !isEffect(parent->getClassID()))
            ownersOf(parent, out, depth + 1);
    }
}

int Classifier::ownerCategory(IObjectTemplate* t) const
{
    std::map<IObjectTemplate*, int>::const_iterator kind = m_kinds.find(t);
    if (kind != m_kinds.end() && t->getClassID() != CID_GenericProjectileTemplate)
        return kind->second;
    switch (t->getClassID())
    {
    case CID_EngineTemplate:
    {
        const int type = static_cast<EngineTemplate*>(t)->getEngineType();
        return type == 1 ? soundmix::Jet : type == 33 ? soundmix::Heli : soundmix::Vehicle;
    }
    case CID_GenericProjectileTemplate:
        return soundmix::Projectile;
    case CID_SoldierTemplate:
    case CID_KitTemplate:
        return soundmix::Soldier;
    case CID_RotorTemplate:
        return soundmix::Heli;
    case CID_WingTemplate:
        return soundmix::Jet;
    case CID_AmbientEffectAreaTemplate:
        return soundmix::Ambience;
    case CID_DestroyableWindowsBundleTemplate:
        return soundmix::Impact;
    default:
        return soundmix::Vehicle;
    }
}

void Classifier::readChildren(IObjectTemplate* t)
{
    const unsigned int cid = t->getClassID();
    BundleTemplate* b = bundle(t);
    if (!b || isEffect(cid))
        return;
    const std::string& name = t->getName();
    const bool firearm = cid == CID_GenericFireArmTemplate;
    const int  category = firearm ? firearmCategory(static_cast<GenericFireArmTemplate*>(t)) : ownerCategory(t);
#if defined(_WIN64)
    if (m_trace && firearm) {
        m_guns.insert(name);
        IObjectTemplate* projectile = find(static_cast<GenericFireArmTemplate*>(t)->m_projectileTemplateName);
        if (!projectile || projectile->getClassID() != CID_GenericProjectileTemplate)
            m_missing.insert(name);
    }
#endif
    // The names DefaultSoundComp gives a firearm's sounds: S_<firearm>_Fire1P, _Reload3P...
    const std::string fire = lowered("S_" + name + "_Fire");
    if (IObjectTemplate* timed = timedSound(t))
        claimSound(timed, category, name);
    for (int i = 0; i < b->getNoTemplates(); ++i)
    {
        IObjectTemplate* child = find(b->getTemplate(i));
        if (!child)
            continue;
        if (child->getClassID() == kSoundClass)
        {
            const bool shot = !firearm || lowered(child->getName()).compare(0, fire.size(), fire) == 0;
            int role = shot ? category : soundmix::Handling;
            if (cid == CID_SoldierTemplate && lowered(child->getName()).find("death") != std::string::npos)
                role = soundmix::Death;
            claimSound(child, role, name);
        }
        else if (category > soundmix::Other)
        {
            claimEffect(child, isVehicle(category)
                               ? (int) soundmix::Ambience : category, name);
        }
    }
}

ISoundTemplate* implOf(IObjectTemplate* t)
{
    return static_cast<ISoundObjectTemplate*>(static_cast<SoundObjectTemplate*>(t))->impl();
}

std::string filesOf(const ISoundTemplate* impl)
{
    int count = 0;
    const char** names = impl->getFilenames(&count);
    std::string files;
    for (int i = 0; names && i < count; ++i)
        if (names[i])
            files += (files.empty() ? "" : ",") + lowered(names[i]);
    return files;
}

// What a firearm's effects play once for every shot. Cases, and the rustle of a soldier lying down,
// do not carry: they are no recording of the shot.
void Classifier::collectLayers(IObjectTemplate* effect, std::vector<IObjectTemplate*>& out, int depth) const
{
    BundleTemplate* b = depth <= 8 && isEffect(effect->getClassID()) ? bundle(effect) : 0;
    for (int i = 0; b && i < b->getNoTemplates(); ++i)
    {
        IObjectTemplate* child = find(b->getTemplate(i));
        if (!child)
            continue;
        if (child->getClassID() != kSoundClass)
        {
            collectLayers(child, out, depth + 1);
            continue;
        }
        const ISoundTemplate* impl = implOf(child);
        if (!impl || impl->getLoopCount() != 1 || !impl->getIs3dSound() || impl->getHalfVolumeDistance() < 5.0f)
            continue;
        const std::string files = filesOf(impl);
        if (files.empty() || soundmix::has(files, "shellcasing") || soundmix::has(files, "/prone/"))
            continue;
        bool known = false;
        for (std::size_t k = 0; k < out.size(); ++k)
            known = known || out[k] == child;
        if (!known)
            out.push_back(child);
    }
}

bool carriesLess(IObjectTemplate* a, IObjectTemplate* b)
{
    return implOf(a)->getHalfVolumeDistance() < implOf(b)->getHalfVolumeDistance();
}

void Classifier::readLayers(IObjectTemplate* firearm)
{
    BundleTemplate* b = bundle(firearm);
    std::vector<IObjectTemplate*> group;
    for (int i = 0; b && i < b->getNoTemplates(); ++i)
        if (IObjectTemplate* child = find(b->getTemplate(i)))
            collectLayers(child, group);
    std::stable_sort(group.begin(), group.end(), carriesLess);
    for (std::size_t i = 0; i < group.size(); ++i)
        m_layers[group[i]].push_back(group);
}

// Several firearms may share a recording. It only gives way on a side where every one of them has
// another to take over, or a weapon would fall silent there. Answers how many layers it is one of.
int Classifier::applyLayers(IObjectTemplate* t, bool wanted)
{
    ISoundTemplate* impl = implOf(t);
    std::map<IObjectTemplate*, std::vector<std::vector<IObjectTemplate*> > >::const_iterator it = m_layers.find(t);
    std::vector<float> curves;
    int own = 0;
    if (wanted && it != m_layers.end())
    {
        std::vector<IObjectTemplate*> nearer, farther;
        for (std::size_t g = 0; g < it->second.size(); ++g)
        {
            const std::vector<IObjectTemplate*>& group = it->second[g];
            const std::vector<IObjectTemplate*>::const_iterator at = std::find(group.begin(), group.end(), t);
            if (g == 0 || (std::size_t) (at - group.begin()) < nearer.size())
                nearer.assign(group.begin(), at);
            if (g == 0 || (std::size_t) (group.end() - at) - 1 < farther.size())
                farther.assign(at + 1, group.end());
        }
        own = (int) nearer.size();
        nearer.push_back(t);
        nearer.insert(nearer.end(), farther.begin(), farther.end());
        for (std::size_t i = 0; nearer.size() > 1 && i < nearer.size(); ++i)
        {
            const ISoundTemplate* s = implOf(nearer[i]);
            curves.push_back(s->getMinDistance());
            curves.push_back(s->getHalfVolumeDistance());
            curves.push_back(s->getVolume());
        }
    }
    const int count = (int) curves.size() / 3;
#if defined(_WIN64)
    if (m_trace) {
        const auto record = m_catalog.find(t);
        if (record != m_catalog.end()) {
            record->second->layer = count ? own : -1;
            record->second->layers = count;
        }
    }
#endif
    impl->setDistanceLayers(count ? &curves[0] : 0, count, own);
    return count;
}

void Classifier::apply(IObjectTemplate* t, std::FILE* report)
{
    ISoundTemplate* impl = implOf(t);
    if (!impl)
        return;
    const std::string files = filesOf(impl);
    if (files.empty())
        return;
    const std::string name = lowered(t->getName());
    int category = -1;
    std::string from;
    std::map<IObjectTemplate*, Claim>::const_iterator it = m_sounds.find(t);
    if (it != m_sounds.end())
    {
        category = it->second.category;
        from     = it->second.owner;
        // A fire that burns on is not a blast, whatever started it.
        if (category == soundmix::Explosion && impl->getLoopCount() != 1)
            category = soundmix::Ambience;
        if (category == Unknown)
        {
            // Nothing to weigh the shot by: the file says which gun it is, and a countermeasure
            // belongs to its vehicle.
            std::map<IObjectTemplate*, int>::const_iterator kind = m_kinds.find(find(from));
            category = soundmix::classify(files);
            if (soundmix::has(files, "countermeasure"))
                category = kind != m_kinds.end() ? kind->second : (int) soundmix::Vehicle;
            else if (category != soundmix::Cannon && category != soundmix::Launcher)
                category = soundmix::Heavy;
        }
        else if (category == soundmix::Impact && soundmix::has(files, "explosions/exp_"))
            category = soundmix::Explosion;             // a rocket's hit, kept in the material table
        else if (category == soundmix::Vehicle && soundmix::has(files, "weapons/gadgets/"))
            category = soundmix::Handling;              // the detonator of a C4
        if (weight(category) >= weight(soundmix::Weapon) && category != soundmix::Explosion)
        {
            // What a gun plays without being a shot: its empty cases, and what a vehicle drops or marks with.
            if (soundmix::has(files, "shellcasing"))
                category = soundmix::Impact;
            else if (soundmix::has(files, "weapons/supply/") || soundmix::has(files, "tracedart"))
            {
                std::map<IObjectTemplate*, int>::const_iterator kind = m_kinds.find(find(from));
                category = kind != m_kinds.end() ? kind->second : (int) soundmix::Vehicle;
            }
        }
    }
    if (category <= 0)
    {
        const bool game = name.compare(0, 7, "s_game_") == 0;       // BfSound::addSound
        const int  guess = soundmix::classify(files);
        if (game && guess != soundmix::Voice)
            category = soundmix::Interface;
        else if (category < 0 || guess == soundmix::Voice || guess == soundmix::Interface)
            category = guess;
        from = game ? "game" : "path";
    }
    // [CHOSEN, not recovered] #15. Keep the unmodified classification for F10.
    const int automatic = category;
    const auto& profile = static_cast<SoundObjectTemplate*>(t)->m_profile;
    float ruleGain = -1, ruleRange = -1;
    int ruleFamily = -1;
    const char* role = nullptr;
    if (report
#if defined(_WIN64)
        || m_trace
#endif
    ) {
        role = it != m_sounds.end() ? roleOf(it->second, category, m_layers.count(t)!=0, name) :
            from == "path" || category == soundmix::Other ? "unknown" : soundmix::categoryName(category);
    }
    bool layered = true;
#if defined(_WIN64)
    soundtrace::Entry scratch;
    soundtrace::Entry* entry = 0;
    unsigned matchedRules = 0;
    if (m_trace && m_catalogSize < soundtrace::MaxModels) {
        entry = &scratch;
        *entry = soundtrace::Entry();
        entry->key = impl;
        entry->halfDistance = impl->getHalfVolumeDistance();
        Evidence& e = m_evidence[t];
        entry->flags = e.flags;
        const std::string owner = it == m_sounds.end() ? "" : it->second.owner;
        const std::string parent = owner.substr(0, owner.find(" > "));
        const bool gun = m_guns.count(parent) != 0;
        const bool effect = parent != owner;
        const bool shot = gun && !effect && name.find(lowered("S_" + parent + "_Fire")) == 0;
        const bool layer = m_layers.count(t) != 0;
        if (from == "path") entry->flags |= soundtrace::Path;
        if ((shot || layer) && m_missing.count(parent)) entry->flags |= soundtrace::MissingProjectile;
        const char* source = from == "path" ? "path" : from == "game" ? "game" :
            parent == "material" ? "material" : (entry->flags & soundtrace::MissingProjectile) ? "no-projectile" :
            gun && (shot || layer) ? "projectile" : effect ? "effect" : "owner";
        soundtrace::copy(entry->origin, source);
        soundtrace::copy(entry->automatic, soundmix::categoryName(category));
        bool complete = soundtrace::copy(entry->name, t->getName().c_str());
        complete &= soundtrace::copy(entry->owner, owner.c_str());
        complete &= soundtrace::copy(entry->rejected, e.rejected.c_str());
        complete &= soundtrace::copy(entry->files, files.c_str());
        if (!complete) entry->flags |= soundtrace::Truncated;
    } else if (m_trace) ++m_trace->omitted;
#endif
    std::set<std::string> owners;
    if (!s_rules.empty() || report
#if defined(_WIN64)
        || entry
#endif
    )
        ownersOf(t, owners);
#if defined(_WIN64)
    if (entry && !entry->owner[0] && !owners.empty()) {
        std::string parents;
        for (const auto& parent : owners) {
            if (!parents.empty()) parents += ",";
            parents += parent;
            if (parents.size() >= sizeof(entry->owner)) break;
        }
        if (!soundtrace::copy(entry->owner, parents.c_str())) entry->flags |= soundtrace::Truncated;
    }
#endif
    if (profile.category >= 0) from = "template";
    for (std::size_t i = 0; i < s_rules.size(); ++i)
    {
        const Rule& rule = s_rules[i];
        bool hit = matches(name, rule.pattern) || matches(files, rule.pattern);
        for (std::set<std::string>::const_iterator o = owners.begin(); !hit && o != owners.end(); ++o)
            hit = matches(*o, rule.pattern);
        if (!hit)
            continue;
#if defined(_WIN64)
        if (entry) {
            const unsigned bit = 1u << rule.kind;
            if (matchedRules & bit) entry->flags |= soundtrace::RuleConflict;
            const char* field = rule.kind == RuleCategory ? soundmix::categoryName(rule.category) :
                rule.kind == RuleRange ? "range" : rule.kind == RuleLayers ? "layers" : "gain";
            std::string rules(entry->rules);
            if (matchedRules) rules += " | ";
            rules += std::string(field) + ":" + rule.pattern;
            if (!soundtrace::copy(entry->rules, rules.c_str())) entry->flags |= soundtrace::Truncated;
            matchedRules |= bit;
        }
#endif
        if (rule.kind == RuleGain)
            ruleGain = rule.value;
        else if (rule.kind == RuleRange)
            ruleRange = rule.value;
        else if (rule.kind == RuleLayers)
            layered = rule.value > 0.0f;
        else
        {
            ruleFamily = rule.category;
            from     = "rule " + rule.pattern;
        }
    }
    const auto mix = profile.resolve(automatic,impl->getIs3dSound(),ruleFamily,ruleGain,ruleRange);
    category = mix.family;
    const float gain = mix.gain, range = mix.range;
    if (mix.role) role = mix.role->name;
    else if (category != automatic) role = soundmix::categoryName(category);
    const bool incompatible = profile.role && !mix.role;
    const unsigned bass = soundmix::packBass(mix.sub);
    // [CHOSEN, not recovered] #21. Only ambience uses these bits as a control.
    // Keep diagnostic sub levels separate. Explicit template roles take precedence.
    unsigned extra = bass;
    if (category == soundmix::Ambience) {
        if (!mix.role)
            role = ambience::infer(files, impl->getLoopCount() == 0 && from.find(" > ") == std::string::npos);
        extra = static_cast<unsigned>(ambience::control(role)) << 29;
    }
    impl->setFlags((impl->getFlags() & ~(soundmix::ExtraMask | soundmix::BassMask)) | extra
                   | (unsigned int) (category + 1) << soundmix::ClassShift
                   | soundmix::packFactor(gain) << soundmix::GainShift
                   | soundmix::packFactor(range) << soundmix::RangeShift);
#if defined(_WIN64)
    if (entry) {
        soundtrace::copy(entry->role, role);
        if (!std::strcmp(role,"unknown") || !std::strcmp(role,"shared") || incompatible || profile.invalid)
            entry->flags |= soundtrace::UnknownRole;
        if (from.compare(0,5,"rule ")==0) soundtrace::copy(entry->origin, "rule");
        else if (profile.category >= 0) soundtrace::copy(entry->origin, "template");
        if (profile.invalid || profile.role || profile.category >= 0 || profile.gain >= 0 ||
            profile.range >= 0 || profile.bass >= 0) {
            std::string info = "template";
            if (profile.category >= 0) info += " family=" + profile.getCategory();
            if (profile.role) info += std::string(incompatible ? " ignored=" : " role=") + profile.getRole();
            if (profile.gain >= 0) info += " gain=" + profile.getGain();
            if (profile.range >= 0) info += (impl->getIs3dSound() ? " range=" : " 2d-skip=") + profile.getRange();
            if (profile.bass >= 0) info += (mix.sub >= 0 ? " sub=" : " no-sub=") + profile.getBass();
            if (profile.invalid) info += " invalid=" + std::to_string(profile.invalid);
            if (matchedRules) info += std::string(" | ") + entry->rules;
            if (!soundtrace::copy(entry->rules, info.c_str())) entry->flags |= soundtrace::Truncated;
        }
        entry->gain = gain;
        entry->range = range;
        entry->category = category;
        soundtrace::copy(entry->family, soundmix::categoryName(category));
        if (auto* record = soundtrace::publish(m_trace, *entry, m_catalogSize, m_textBytes))
            m_catalog[t] = record;
        else ++m_trace->omitted;
    }
#endif
    const int layers = applyLayers(t, layered);
    if (report)
    {
        std::string carried;
        for (std::set<std::string>::const_iterator o = owners.begin(); o != owners.end() && carried.size() < 200; ++o)
            carried += (carried.empty() ? "" : ",") + *o;
        std::fprintf(report, "%-10s %-48s gain=%.2f range=%.2f layers=%d half=%.1f %-40s [%s] %s\trole=%s auto=%s sub=%.2f invalid=%u\n",
                     soundmix::categoryName(category), t->getName().c_str(), gain, range, layers,
                     impl->getHalfVolumeDistance(), from.c_str(), carried.c_str(), files.c_str(),
                     role, soundmix::categoryName(automatic), soundmix::unpackBass(bass),
                     profile.invalid | (incompatible ? 2u : 0u));
    }
}

void Classifier::run()
{
    Templates* all = objectTemplateManager ? objectTemplateManager->getGlobalTemplateList() : 0;
    if (!all)
        return;
    readVehicles(*all);
    const bool logClasses = std::getenv("BF2_SOUND_LOG") != nullptr;
    bool wantRoles = logClasses;
#if defined(_WIN64)
    wantRoles = wantRoles || m_trace;
#endif
    Templates::iterator it;
    for (it = all->begin(); it != all->end(); ++it)
    {
        if (!*it)
            continue;
        if ((*it)->getClassID() == CID_GenericProjectileTemplate)
            readProjectile(static_cast<GenericProjectileTemplate*>(*it));
        if ((*it)->getClassID() == CID_GenericFireArmTemplate)
        {
            GenericFireArmTemplate* gun = static_cast<GenericFireArmTemplate*>(*it);
            if (IObjectTemplate* p = find(gun->m_projectileTemplateName)) {
                if (gun->hasAnimationSystem1P()) m_carried.insert(p);
                if (wantRoles) {
                    auto result = m_launchers.emplace(p, gun);
                    if (!result.second && result.first->second != gun) result.first->second = nullptr;
                }
            }
        }
        readArmor(*it);
    }
    readMaterials();
    for (it = all->begin(); it != all->end(); ++it)
        if (*it && (*it)->getClassID() != kSoundClass)
        {
            readChildren(*it);
            if ((*it)->getClassID() == CID_GenericFireArmTemplate)
                readLayers(*it);
        }
    for (std::map<IObjectTemplate*, Claim>::iterator e = m_effects.begin(); e != m_effects.end(); ++e)
    {
        BundleTemplate* b = bundle(e->first);
        for (int i = 0; b && i < b->getNoTemplates(); ++i)
        {
            IObjectTemplate* child = find(b->getTemplate(i));
            if (child && child->getClassID() == kSoundClass)
            {
#if defined(_WIN64)
                if (m_trace && m_evidence.count(e->first)) {
                    Evidence& dest = m_evidence[child];
                    const Evidence& src = m_evidence[e->first];
                    dest.flags |= src.flags;
                    if (dest.rejected.empty()) dest.rejected = src.rejected;
                    else if (!src.rejected.empty()) dest.flags |= soundtrace::Truncated;
                }
#endif
                claimSound(child, e->second.category, e->second.owner + " > " + e->first->getName());
                if (e->second.shared) m_sounds[child].shared = true;
            }
        }
    }
    std::FILE* report = logClasses ? std::fopen("SoundClasses.log", "w") : 0;
#if defined(_WIN64)
    if (m_trace) {
        InterlockedIncrement(&m_trace->generation); // odd while rebuilding
        m_trace->count = 0;
        m_trace->omitted = 0;
    }
#endif
    for (it = all->begin(); it != all->end(); ++it)
        if (*it && (*it)->getClassID() == kSoundClass)
            apply(*it, report);
    if (report)
        std::fclose(report);
#if defined(_WIN64)
    if (m_trace) finishCatalog();
#endif
}

} // namespace

void classifySounds()
{
    Classifier().run();
    s_classified   = true;
    s_rulesChanged = false;
}

void refreshSoundRules()
{
    if (s_classified && s_rulesChanged)
        classifySounds();
}

bool setSoundRule(const std::string& name, float value)
{
    const std::string::size_type colon = name.find(':');
    if (colon == std::string::npos)
        return false;
    const std::string category = lowered(name.substr(0, colon));
    std::string pattern = lowered(name.substr(colon + 1));
    while (!pattern.empty() && pattern[0] == ' ')
        pattern.erase(0, 1);
    if (pattern.empty())
        return false;
    Rule rule = { RuleCategory, 0, value, pattern };
    bool drop = !(value > 0.0f);
    if (category == "gain" || category == "range")
    {
        rule.kind = category == "gain" ? RuleGain : RuleRange;
        if (rule.kind == RuleRange && drop)
            return true;                                // no such thing as a range of nothing
        drop = value == 1.0f;
    }
    else if (category == "layers")
    {
        rule.kind = RuleLayers;
        drop = value > 0.0f;
    }
    else
    {
        while (rule.category < soundmix::CategoryCount && category != soundmix::categoryName(rule.category))
            ++rule.category;
        if (rule.category == soundmix::CategoryCount)
            return false;
    }
    for (std::size_t i = 0; i < s_rules.size(); )
    {
        if (s_rules[i].kind == rule.kind && s_rules[i].pattern == pattern)
            s_rules.erase(s_rules.begin() + i);
        else
            ++i;
    }
    if (!drop)
        s_rules.push_back(rule);
    s_rulesChanged = true;
    return true;
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
