// [CHOSEN, not recovered] See WeaponReader.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "WeaponReader.h"

#include "../IGameLogic.h"
#include "../Kits/KitEngine.h"
#include "../Objects/AmmoCompTemplate.h"
#include "../Objects/FireCompTemplate.h"
#include "../Objects/Game/SoldierTemplate.h"
#include "../Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../Objects/GenericFireArmTemplate.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/Projectiles/GenericProjectileTemplate.h"
#include "../Objects/Projectiles/ProjectileCompTemplates.h"
#include "../Objects/Weapons/DeviationComponents/DeviationCompTemplate.h"
#include "../Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
#include "../Objects/Weapons/ZoomComponents/DefaultZoomComp.h"
#include "../Utility/Vars.h"
#include "../../AI/AIInterface/BFKnowledge/WeaponTemplate.h"
#include "../../AI/AIInterface/BFKnowledge/WeaponTemplateManager.h"
#include "../../Animation/BoneAnimation/BoneManager.h"
#include "../../Animation/BoneAnimation/Skeleton.h"
#include "../../Core/Ids.h"
#include "../../Physics/MaterialManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace dice {
namespace hfe {

extern IGameLogic* gameLogic;
namespace world { extern IBase* materialManager; }

namespace arsenal {

namespace {

const int kClasses = 7;

struct Body                                     // of a soldier: what a bullet meets
{
    int    flesh = -1, head = -1, whole = -1;   // materials; `whole`: for what bursts
    double life = 100.0;
};

std::map<std::pair<const world::IObjectTemplate*, int>, Facts> s_facts;
std::map<int, Scale> s_scales;

world::MaterialManager* materials() { return static_cast<world::MaterialManager*>(world::materialManager); }

template <class T> T* part(const world::IObjectTemplate* weapon, unsigned int what)
{
    return static_cast<T*>(const_cast<world::IObjectTemplate*>(weapon)->queryComponent(what));
}

// The largest of its bones is the chest, whatever a mod calls it.
Body bodyOf(int team)
{
    Body body;
    world::IObjectTemplate* const made = gameLogic && world::objectTemplateManager
        ? const_cast<world::IObjectTemplate*>(world::objectTemplateManager->getTemplate(gameLogic->getSoldierSkin(team, 0))) : 0;
    if (!made || made->getClassID() != world::CID_SoldierTemplate)
        return body;
    if (world::ArmorGLCompTemplate* const armor = part<world::ArmorGLCompTemplate>(made, world::IID_IArmorGLCompTemplate))
    {
        body.whole = armor->getDefaultMaterial();
        body.life = armor->getMaxHitPoints() > 0.0f ? armor->getMaxHitPoints() : body.life;
    }
    const anim::Skeleton* const skeleton = static_cast<world::SoldierTemplate*>(made)->getSkeleton3P();
    const int name = anim::BoneManager::getInstance().getBoneNameIndex("head");
    const int head = skeleton && name >= 0 ? skeleton->getBoneIndex(static_cast<short>(name)) : -1;
    float largest = 0.0f;
    for (int i = 0; skeleton && i < skeleton->m_boneCount; ++i)
    {
        const anim::Skeleton::BoneTemplate& bone = skeleton->m_boneTemplates[i];
        if (!(bone.m_float1C > 0.0f))
            continue;
        if (i == head)
            body.head = bone.m_dword20;
        else if (bone.m_float1C > largest)
        {
            largest = bone.m_float1C;
            body.flesh = bone.m_dword20;
        }
    }
    return body;
}

double through(int projectile, int body)
{
    return projectile < 0 || body < 0 || !materials() ? 1.0 : (std::max)(0.0f, materials()->getDamageMod(static_cast<unsigned int>(projectile), static_cast<unsigned int>(body)));
}

double middleOf(const RandomDistribution& one)
{
    return one.distribution == CRD_UNIFORM ? 0.5 * (one.value + one.variation) : one.value;        // the two are its ends
}

void readProjectile(const world::GenericProjectileTemplate& projectile, const Body& body, Facts& facts)
{
    const int material = const_cast<world::GenericProjectileTemplate&>(projectile).getMaterial();
    const double flesh = through(material, body.flesh), least = projectile.getMinDamage();
    const double damage = facts.pellets * flesh * projectile.m_projectileDamage;
    world::DefaultDetonationCompTemplate* const burst = part<world::DefaultDetonationCompTemplate>(&projectile, world::IID_IProjectileDetonationCompTemplate);
    // Any projectile has such a part; a bullet has one that does nothing.
    if (burst && burst->getExplosionDamage() > 0.0f && burst->getExplosionRadius() > 0.3f && burst->getExplosionMaterial() > 0)
    {
        facts.value[Blast] = burst->getExplosionDamage() * through(burst->getExplosionMaterial(), body.whole);
        facts.value[Radius] = burst->getExplosionRadius();
        facts.from = facts.value[Radius] * *Vars::getFloat("explosion-hotspot", 0.2f);
        facts.value[Shots] = shotsAt(facts, 0.0);
        if (facts.value[Blast] > 0.0)
            return;
        facts.value[Blast] = facts.value[Radius] = -1.0;                // smoke
        facts.from = 0.0;
    }
    if (damage < 0.5)
        return;                                 // it heals, marks or repairs
    facts.value[Damage] = damage;
    facts.head = facts.pellets * through(material, body.head) * projectile.m_projectileDamage;
    if (projectile.m_distToStartLoseDamage > 0.0f && least < projectile.m_projectileDamage)
    {
        facts.from = projectile.m_distToStartLoseDamage;
        facts.to = (std::max)(projectile.m_distToMinDamage, projectile.m_distToStartLoseDamage);
        facts.least = facts.pellets * flesh * least;
    }
    facts.value[Shots] = shotsAt(facts, 0.0);
}

// Bots hear a shot so far away; who does not run the match has no files of theirs.
double heardOf(const world::GenericFireArmTemplate& weapon)
{
    ai::WeaponTemplateManager* const all = ai::WeaponTemplateManager::m_instance;
    ai::WeaponTemplate* const one = all && !weapon.getAiTemplate().empty() ? all->getTemplate(weapon.getAiTemplate()) : 0;
    return one && one->m_soundSphereRadius > 0.0f ? one->m_soundSphereRadius : -1.0;
}

Facts read(const world::IObjectTemplate* thing, int enemy)
{
    Facts facts;
    if (!thing || thing->getClassID() != world::CID_GenericFireArmTemplate)
        return facts;
    world::GenericFireArmTemplate& weapon = const_cast<world::GenericFireArmTemplate&>(static_cast<const world::GenericFireArmTemplate&>(*thing));
    const Body body = bodyOf(enemy);
    facts.life = body.life;
    const world::FireCompTemplate* const fire = part<world::FireCompTemplate>(thing, world::IID_IWeaponFireCompTemplate);
    facts.pellets = fire ? (std::max)(1, fire->getBatchSize()) : 1;
    world::IObjectTemplate* const shot = weapon.getProjectileTemplate();
    if (shot && shot->getClassID() == world::CID_GenericProjectileTemplate)
        readProjectile(*static_cast<world::GenericProjectileTemplate*>(shot), body, facts);
    if (facts.value[Damage] < 0.0 && facts.value[Blast] < 0.0)
        return facts;                           // no weapon: nothing of the rest tells anybody anything

    const world::AmmoCompTemplate* const ammunition = part<world::AmmoCompTemplate>(thing, world::IID_IWeaponAmmoCompTemplate);
    if (ammunition && ammunition->getMagSize() > 0)
        facts.value[Magazine] = ammunition->getMagSize();
    if (ammunition && ammunition->getReloadTime() > 0.0f && ammunition->getNrOfMags() != 1)
        facts.value[Reload] = ammunition->getReloadTime();
    if (fire && fire->getRoundsPerMinute() > 0 && facts.value[Magazine] > 1.0)
    {
        facts.value[Rate] = fire->getRoundsPerMinute();
        // The numbers of ObjectTemplate.fire.addFireRate; without one it fires as long as the trigger is held (FireComp).
        for (const world::FireRate mode : fire->getFireRates())
            facts.modes |= static_cast<int>(mode) == 0 ? Single : static_cast<int>(mode) == 1 ? Burst : static_cast<int>(mode) == 2 ? Automatic : 0;
        facts.modes = facts.modes ? facts.modes : static_cast<int>(Automatic);
        facts.burst = facts.modes & Burst ? fire->getBurstSize() : 0;
    }
    // What is thrown goes about as far as an arm throws it; what hardly leaves the hand is put down there.
    const unsigned int way = fire ? const_cast<world::FireCompTemplate*>(fire)->getClassID() : 0;
    const bool hand = way == world::CID_ThrownFireCompTemplate || way == world::CID_ExplosivesFireCompTemplate;
    facts.sort = hand ? weapon.m_velocity > 6.0f ? Thrown : Placed : facts.bursts() ? Launcher : facts.value[Magazine] < 0.0 ? Blade : Gun;
    if (weapon.m_velocity > 0.0f && facts.sort != Placed && facts.sort != Blade)
        facts.value[Speed] = weapon.m_velocity;
    world::DeviationCompTemplate* const spread = part<world::DeviationCompTemplate>(thing, world::IID_IWeaponDeviationCompTemplate);
    if (spread && !facts.bursts())
    {
        world::SoldierDeviationCompTemplate* const his = spread->getClassID() == world::CID_SoldierDeviationCompTemplate ? static_cast<world::SoldierDeviationCompTemplate*>(spread) : 0;
        // A percentage of the speed of the bullet, so that it is metres at 100 of them.
        facts.value[Standing] = 100.0 * spread->getMinDev() * (his ? his->getDevModStand() : 1.0f);
        if (his && part<void>(thing, world::IID_IWeaponZoomCompTemplate))
            facts.value[Aimed] = facts.value[Standing] * his->getDevModZoom();
        if (his && his->getSpeedDevMax() > 0.0f)
            facts.value[Moving] = 100.0 * (spread->getMinDev() + his->getSpeedDevMax()) * his->getDevModStand();
    }
    if (world::IObjectTemplateComponent* const recoil = part<world::IObjectTemplateComponent>(thing, world::IID_IWeaponRecoilCompTemplate))
        if (recoil->getClassID() == world::CID_SoldierBasedRecoilCompTemplate && !facts.bursts())
        {
            const world::SoldierBasedRecoilCompTemplate& his = *static_cast<world::SoldierBasedRecoilCompTemplate*>(recoil);
            const double up = std::fabs(middleOf(his.getRecoilForceUp()));
            if (up > 0.0)
                facts.value[Recoil] = up;
        }
    if (world::IObjectTemplateComponent* const zoom = part<world::IObjectTemplateComponent>(thing, world::IID_IWeaponZoomCompTemplate))
        if (zoom->getClassID() == world::CID_DefaultZoomCompTemplate && static_cast<world::DefaultZoomCompTemplate*>(zoom)->getZoomFactors().size() > 1)
            facts.value[AimTime] = static_cast<world::DefaultZoomCompTemplate*>(zoom)->getZoomDelay();
    facts.value[Noise] = heardOf(weapon);
    if (ammunition && ammunition->getNrOfMags() > 0)
        facts.value[Magazines] = ammunition->getNrOfMags();
    if (facts.value[Magazine] <= 1.0)
        facts.value[Magazine] = -1.0;           // a rocket, a grenade: only their number tells anything
    return facts;
}

} // anonymous namespace

Facts factsOf(const world::IObjectTemplate* weapon, int enemy)
{
    const std::pair<const world::IObjectTemplate*, int> key(weapon, enemy);
    const auto known = s_facts.find(key);
    return known != s_facts.end() ? known->second : s_facts[key] = read(weapon, enemy);
}

const Scale& scaleOf(int team)
{
    const auto known = s_scales.find(team);
    if (known != s_scales.end())
        return known->second;
    Scale& scale = s_scales[team];
    for (int place = 0; place < kClasses; ++place)
        for (const kits::Offer& offer : kits::offersFor(team, place))
        {
            const Facts facts = factsOf(kits::templateOf(offer.item), 3 - team);
            if (facts.value[Damage] > 0.0 && facts.value[Magazine] > 1.0)       // not a knife, which would make every gun look slow and short
                scale.add(facts);
        }
    return scale;
}

void forget()
{
    s_facts.clear();
    s_scales.clear();
}

} // namespace arsenal
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
