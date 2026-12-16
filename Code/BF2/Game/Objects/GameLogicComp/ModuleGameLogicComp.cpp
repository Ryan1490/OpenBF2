// Registers ObjectTemplate armor, ability and radio component bindings.
// Bindings obtain the active template's component and trust the preceding isActive gate.
// Properties accept zero arguments for get and one for set; armor-effect methods require four arguments.
// Preserve component declaration/slot order and ObjectTemplate access/category defaults.
// Source path is attested; module lifecycle bodies remain in Core/ModuleRegistry.cpp.

#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/Ids.h"                            // IID_I{Armor,Ability,Radio}GLCompTemplate
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplateComponent
#include "../../../Math/Vec3.h"
#include "ArmorGLCompTemplate.h"
#include "FunctionalDamage.h"
#include "ArmorRegen.h"
#include "../AbilityGLCompTemplate.h"
#include "../RadioGLCompTemplate.h"
#include <string>

namespace dice {
namespace hfe {
namespace world {

namespace {
const char* const kGameLogicCompConsoleTag = "world.gameLogicComp";     // stands in for ELF 0x8B0A564 / PE 0x87EFA0

// The receiver of every armor binding: the active template's armor component. A null answers
// isObjectActive; the executor then trusts it.
ArmorGLCompTemplate* activeArmor()
{
    return static_cast<ArmorGLCompTemplate*>(getActiveTemplateComponent(IID_IArmorGLCompTemplate));   // 50347
}
AbilityGLCompTemplate* activeAbility()
{
    return static_cast<AbilityGLCompTemplate*>(getActiveTemplateComponent(IID_IAbilityGLCompTemplate));   // 50355
}
RadioGLCompTemplate* activeRadio()
{
    return static_cast<RadioGLCompTemplate*>(getActiveTemplateComponent(IID_IRadioGLCompTemplate));   // 50359
}

void armorAddArmorEffect(int state, const std::string& name, const Vec3& a, const Vec3& b)
{
    activeArmor()->addArmorEffect(state, name, a, b);                                           // slot +0x124
}
void armorAddArmorEffectSpectacular(int state, const std::string& name, const Vec3& a, const Vec3& b)
{
    activeArmor()->addArmorEffectSpectacular(state, name, a, b);                                // slot +0x128
}
void armorAddWreckArmorEffect(int state, const std::string& name, const Vec3& a, const Vec3& b)
{
    activeArmor()->addWreckArmorEffect(state, name, a, b);                                      // slot +0x12C
}
} // namespace

// The TU's defaults (PE 0x76720E): object "ObjectTemplate", access 2, category 0.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

   // +0x34/+0x38
   // +0x3C/+0x40
   // +0x2C/+0x30
   // +0x44/+0x48
   // +0x4C/+0x50
   // +0x54/+0x58
   // +0x130/+0x134
   // +0x5C/+0x60
   // +0x64/+0x68
   // +0x6C/+0x70
   // +0x74/+0x78
   // +0x7C/+0x80
   // +0x84/+0x88
   // +0x8C/+0x90
   // +0x94/+0x98
   // +0x9C/+0xA0
   // +0xA4/+0xA8
   // +0xAC/+0xB0
   // +0xB4/+0xB8
   // +0xBC/+0xC0
   // +0xC4/+0xC8
   // +0xCC/+0xD0
   // +0xD4/+0xD8
   // +0xDC/+0xE0
   // +0xE4/+0xE8
   // +0xEC/+0xF0
   // +0xF4/+0xF8
   // +0xFC/+0x100
   // +0x104/+0x108
   // +0x10C/+0x110
   // +0x114/+0x118
 // +0x11C/+0x120
   // +0x138/+0x13C
 // +0x140/+0x144
   // +0x148/+0x14C
   // +0x150/+0x154
   // +0x158/+0x15C
   // +0x160/+0x164

   // +0x124
   // +0x128
   // +0x12C

   // +0x2C/+0x30
   // +0x34/+0x38
   // +0x3C/+0x40
   // +0x44/+0x48

   // +0x2C/+0x30
   // +0x34/+0x38
   // +0x3C/+0x40
   // +0x44/+0x48
   // +0x4C/+0x50

// Handed to the console registry by GameLogicCompModule::init (Core/ModuleRegistry.cpp), the way
// the original registers PE 0x87EFA0 / ELF 0x8B0A564 - the 37-byte init shape at PE 0x528A20.
ConsoleObjectList& gameLogicCompConsoleObjects()
{
    return consoleBindingList(kGameLogicCompConsoleTag);
}

} // namespace world
} // namespace hfe
} // namespace dice

// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {
BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
BF2_CONSOLE_PROPERTY(armor.wreckHitPoints,               float, activeArmor(), setWreckHitPoints,              getWreckHitPoints,              kGameLogicCompConsoleTag)
// the 38 properties, in the PE's executor address order (ctor 0x528E70 first)
// name                              T      receiver       setter                                getter                                slots (set/get)
BF2_CONSOLE_PROPERTY(armor.hitPoints,                    float, activeArmor(), setHitPoints,                   getHitPoints,                   kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.maxHitPoints,                 float, activeArmor(), setMaxHitPoints,                getMaxHitPoints,                kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.attackDamage,                 float, activeArmor(), setAttackDamage,                getAttackDamage,                kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.angleMod,                     float, activeArmor(), setAngleMod,                    getAngleMod,                    kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.speedMod,                     float, activeArmor(), setSpeedMod,                    getSpeedMod,                    kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.defaultMaterial,              int,   activeArmor(), setDefaultMaterial,             getDefaultMaterial,             kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.explosionRadius,              float, activeArmor(), setExplosionRadius,             getExplosionRadius,             kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.explosionDamage,              float, activeArmor(), setExplosionDamage,             getExplosionDamage,             kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.explosionMaterial,            int,   activeArmor(), setExplosionMaterial,           getExplosionMaterial,           kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.explosionForce,               float, activeArmor(), setExplosionForce,              getExplosionForce,              kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.explosionForceMax,            float, activeArmor(), setExplosionForceMax,           getExplosionForceMax,           kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.explosionForceMod,            float, activeArmor(), setExplosionForceMod,           getExplosionForceMod,           kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckExplosionRadius,         float, activeArmor(), setWreckExplosionRadius,        getWreckExplosionRadius,        kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckExplosionDamage,         float, activeArmor(), setWreckExplosionDamage,        getWreckExplosionDamage,        kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckExplosionMaterial,       int,   activeArmor(), setWreckExplosionMaterial,      getWreckExplosionMaterial,      kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckExplosionForce,          float, activeArmor(), setWreckExplosionForce,         getWreckExplosionForce,         kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckExplosionForceMax,       float, activeArmor(), setWreckExplosionForceMax,      getWreckExplosionForceMax,      kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckExplosionForceMod,       float, activeArmor(), setWreckExplosionForceMod,      getWreckExplosionForceMod,      kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.hpLostWhileCriticalDamage,    float, activeArmor(), setHpLostWhileCriticalDamage,   getHpLostWhileCriticalDamage,   kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.hpLostWhileUpSideDown,        float, activeArmor(), setHpLostWhileUpSideDown,       getHpLostWhileUpSideDown,       kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.hpLostWhileInWater,           float, activeArmor(), setHpLostWhileInWater,          getHpLostWhileInWater,          kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.hpLostWhileInDeepWater,       float, activeArmor(), setHpLostWhileInDeepWater,      getHpLostWhileInDeepWater,      kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.waterDamageDelay,             float, activeArmor(), setWaterDamageDelay,            getWaterDamageDelay,            kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.deepWaterDamageDelay,         float, activeArmor(), setDeepWaterDamageDelay,        getDeepWaterDamageDelay,        kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.waterLevel,                   float, activeArmor(), setWaterLevel,                  getWaterLevel,                  kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.deepWaterLevel,               float, activeArmor(), setDeepWaterLevel,              getDeepWaterLevel,              kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.canBeRepairedWhenWreck,       bool,  activeArmor(), setCanBeRepairedWhenWreck,      getCanBeRepairedWhenWreck,      kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.criticalDamage,               float, activeArmor(), setCriticalDamage,              getCriticalDamage,              kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.timeToStayAsWreck,            float, activeArmor(), setTimeToStayAsWreck,           getTimeToStayAsWreck,           kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.timeToStayAfterDestroyed,     float, activeArmor(), setTimeToStayAfterDestroyed,    getTimeToStayAfterDestroyed,    kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.alignLastEffectToHitDirection,bool,  activeArmor(), setAlignLastEffectToHitDirection, getAlignLastEffectToHitDirection, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.wreckDelay,                   float, activeArmor(), setWreckDelay,                  getWreckDelay,                  kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.hideChildrenOnSpectacularDeath, bool, activeArmor(), setHideChildrenOnSpectacularDeath, getHideChildrenOnSpectacularDeath, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.destroyOnSpectacularDeath,    bool,  activeArmor(), setDestroyOnSpectacularDeath,   getDestroyOnSpectacularDeath,   kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.canBeDestroyed,               bool,  activeArmor(), setCanBeDestroyed,              getCanBeDestroyed,              kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.showDamageAsDirt,             float, activeArmor(), setShowDamageAsDirt,            getShowDamageAsDirt,            kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(armor.useMMOnDeath,                 bool,  activeArmor(), setUseMMOnDeath,                getUseMMOnDeath,                kGameLogicCompConsoleTag)
// the three effect methods (ctors 0x52CF00 / 0x52D300 / 0x52D700; executors 0x52D0B0 / 0x52D4B0 /
// ): argc exactly 4 - the damage state, the effect template's name, two vectors
BF2_CONSOLE_METHOD_4(armor.addArmorEffect,            armorAddArmorEffect,            activeArmor() != 0, int, std::string, Vec3, Vec3, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_4(armor.addArmorEffectSpectacular, armorAddArmorEffectSpectacular, activeArmor() != 0, int, std::string, Vec3, Vec3, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_4(armor.addWreckArmorEffect,       armorAddWreckArmorEffect,       activeArmor() != 0, int, std::string, Vec3, Vec3, kGameLogicCompConsoleTag)
// the four ability properties (ELF construction order; slots from vtable 0x88AED00)
BF2_CONSOLE_PROPERTY(ability.hasHealingAbility,          bool,        activeAbility(), setHasHealingAbility,   getHasHealingAbility,   kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(ability.hasRepairingAbility,        bool,        activeAbility(), setHasRepairingAbility, getHasRepairingAbility, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(ability.hasAmmoAbility,             bool,        activeAbility(), setHasAmmoAbility,      getHasAmmoAbility,      kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(ability.radarRadius,                int,         activeAbility(), setRadarRadius,         getRadarRadius,         kGameLogicCompConsoleTag)
// the five radio properties (ELF construction order; slots from vtable 0x88B0040). The stock
// tweaks spell the group `Radio.*` capitalised - the console multimap is case-insensitive
BF2_CONSOLE_PROPERTY(radio.failMessage,                  std::string, activeRadio(),   setFailMessage,         getFailMessage,         kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(radio.useMessage,                   std::string, activeRadio(),   setUseMessage,          getUseMessage,          kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(radio.destroyedMessage,             std::string, activeRadio(),   setDestroyedMessage,    getDestroyedMessage,    kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(radio.repairedMessage,              std::string, activeRadio(),   setRepairedMessage,     getRepairedMessage,     kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY(radio.spottedMessage,               std::string, activeRadio(),   setSpottedMessage,      getSpottedMessage,      kGameLogicCompConsoleTag)
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)
// [CHOSEN, not recovered] Ryan1490/OpenBF2#2. Read-only queries never
// instantiate a policy or suppress the optional soldier fallback.
namespace {
const regen::Policy& currentRegen() {
    static const regen::Policy defaults;
    const auto& models=regen::registry().models;
    auto it=models.find(activeArmor());
    return it==models.end()?defaults:it->second;
}
void set_regenEnabled(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenEnabled=v; }
void set_regenForAI(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenForAI=v; }
void set_regenForPlayers(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenForPlayers=v; }
void set_regenRateIsPercentage(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenRateIsPercentage=v; }
void set_regenInsideVehicle(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenInsideVehicle=v; }
void set_regenWhenEmpty(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenWhenEmpty=v; }
void set_regenWhileMoving(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenWhileMoving=v; }
void set_regenWhileEngineRunning(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenWhileEngineRunning=v; }
void set_regenStopOnCriticalDamage(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenStopOnCriticalDamage=v; }
void set_regenResetOnDamage(bool v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenResetOnDamage=v; }
void set_regenDelay(float v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenDelay=v; }
void set_regenRate(float v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenRate=v; }
void set_regenInterval(float v) { if (regen::valid(v) && v>=.001f) regen::registry().models[activeArmor()].regenInterval=v; }
void set_regenMinHealth(float v) { if (v>=0 && v<=1) regen::registry().models[activeArmor()].regenMinHealth=v; }
void set_regenMaxHealth(float v) { if (v>=0 && v<=1) regen::registry().models[activeArmor()].regenMaxHealth=v; }
void set_regenDelayAfterRevive(float v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenDelayAfterRevive=v; }
void set_regenDamageThreshold(float v) { if (regen::valid(v)) regen::registry().models[activeArmor()].regenDamageThreshold=v; }
}
// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Properties of the active armor template.
namespace {
functional::Profile& editedDamage() { return functional::db().models[activeArmor()]; }
const functional::Profile& damageSettings() {
    static const functional::Profile defaults;
    const auto& models=functional::db().models;
    auto it=models.find(activeArmor());
    return it==models.end()?defaults:it->second;
}
void damageMode(std::string s) {
    if (activeArmor() && (s=="HealthBased" || s=="Independent")) editedDamage().independent=s=="Independent";
}
void damageCurve(std::string s) {
    if (activeArmor() && (s=="Progressive" || s=="Steps")) editedDamage().stepped=s=="Steps";
}
void addDamageSystem(std::string name) {
    const int k=functional::systemIndex(name);
    if (!activeArmor()) return;
    auto& p=editedDamage();
    p.selected=k>=0?name:"";
    if(k>=0) p.rules[k].active=true;
}
void damageTarget(std::string name) {
    if (!activeArmor()) return;
    auto& p=editedDamage();
    const int k=functional::systemIndex(p.selected);
    if (k>=0) p.rules[k].target=name;
}
void thresholdsFor(std::string name,float a,float b,float c) {
    const int k=functional::systemIndex(name);
    if(k>=0) editedDamage().rules[k].thresholds(a,b,c);
}
void outputFor(std::string name,float medium,float low) {
    const int k=functional::systemIndex(name);
    if(k>=0 && functional::unit(medium) && low>0 && low<=medium) {
        auto& r=editedDamage().rules[k];r.medium=medium;r.low=low;
    }
}
void sensitivityFor(std::string name,float loss,float repair) {
    const int k=functional::systemIndex(name);
    if(k>=0 && loss>=0 && repair>=0 && std::isfinite(loss) && std::isfinite(repair)) {
        auto& r=editedDamage().rules[k];r.sensitivity=loss;r.repair=repair;
    }
}
void damageCycle(std::string name,int cycle,int cut) {
    int k=functional::systemIndex(name);
    if(k>=0 && cycle>=0 && cut>=0 && (cut<cycle || (!cycle && !cut))) {
        auto& rule=editedDamage().rules[k];
        rule.cycle=static_cast<unsigned>(cycle);rule.cut=static_cast<unsigned>(cut);
    }
}
void addCue(std::string name,std::string event,std::string asset,bool effect) {
    int k=functional::systemIndex(name);
    if(k<0 || asset.empty()) return;
    auto& v=editedDamage().cues;
    for(const auto& c:v) if(c.system==k && c.event==event && c.name==asset && c.effect==effect) return;
    v.push_back({k,event,asset,effect});
}
void soundFor(std::string n,std::string e,std::string a){addCue(n,e,a,false);}
void effectFor(std::string n,std::string e,std::string a){addCue(n,e,a,true);}
void setFD_enabled(bool v) { editedDamage().enabled=v; }
void setFD_ai(bool v) { editedDamage().ai=v; }
void setFD_repair(bool v) { editedDamage().repair=v; }
void setFD_automatic(bool v) { editedDamage().automatic=v; }
void setFD_abandon(bool v) { editedDamage().abandon=v; }
void setFD_wait(bool v) { editedDamage().wait=v; }
void setFD_engineSound(bool v) { editedDamage().engineSound=v; }
void setFD_engineEffects(bool v) { editedDamage().engineEffects=v; }
void setFD_restartHealth(float v) { if (functional::unit(v)) editedDamage().restartHealth=v; }
void setFD_restartDelay(float v) { if (std::isfinite(v) && v>=0) editedDamage().restartDelay=v; }
void setFD_timeout(float v) { if (std::isfinite(v) && v>=0) editedDamage().timeout=v; }
void setFD_interval(float v) { if (std::isfinite(v) && v>=.1f) editedDamage().interval=v; }
void setFD_delay(float v) { if (std::isfinite(v) && v>=0) editedDamage().delay=v; }
void setFD_rate(float v) { if (std::isfinite(v) && v>=0 && v<=1) editedDamage().rate=v; }
void setFD_margin(float v) { if (std::isfinite(v) && v>=0 && v<=1) editedDamage().margin=v; }
}
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineSound, bool, activeArmor()!=0, damageSettings().engineSound, setFD_engineSound, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineEffects, bool, activeArmor()!=0, damageSettings().engineEffects, setFD_engineEffects, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineRestartHealth, float, activeArmor()!=0, damageSettings().restartHealth, setFD_restartHealth, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineRestartDelay, float, activeArmor()!=0, damageSettings().restartDelay, setFD_restartDelay, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.enableFunctionalDamage, bool, activeArmor()!=0, damageSettings().enabled, setFD_enabled, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageAI, bool, activeArmor()!=0, damageSettings().ai, setFD_ai, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRepair, bool, activeArmor()!=0, damageSettings().repair, setFD_repair, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageAutoRepair, bool, activeArmor()!=0, damageSettings().automatic, setFD_automatic, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiAllowVehicleAbandon, bool, activeArmor()!=0, damageSettings().abandon, setFD_abandon, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiWaitForRepair, bool, activeArmor()!=0, damageSettings().wait, setFD_wait, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiDisabledVehicleTimeout, float, activeArmor()!=0, damageSettings().timeout, setFD_timeout, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiDamageReevaluationDelay, float, activeArmor()!=0, damageSettings().interval, setFD_interval, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRepairDelay, float, activeArmor()!=0, damageSettings().delay, setFD_delay, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRepairRate, float, activeArmor()!=0, damageSettings().rate, setFD_rate, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageHysteresis, float, activeArmor()!=0, damageSettings().margin, setFD_margin, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_1(armor.functionalDamageMode, damageMode, std::string, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_1(armor.functionalDamageCurve, damageCurve, std::string, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_1(armor.addDamageSystem, addDamageSystem, std::string, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_1(armor.damageSystemTarget, damageTarget, std::string, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_4(armor.damageThresholds, thresholdsFor, activeArmor()!=0, std::string, float, float, float, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_3(armor.damageIntermittent, damageCycle, activeArmor()!=0, std::string, int, int, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_3(armor.damageOutput, outputFor, activeArmor()!=0, std::string, float, float, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_3(armor.damageSensitivity, sensitivityFor, activeArmor()!=0, std::string, float, float, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_3(armor.addDamageSound, soundFor, activeArmor()!=0, std::string, std::string, std::string, kGameLogicCompConsoleTag)
BF2_CONSOLE_METHOD_3(armor.addDamageEffect, effectFor, activeArmor()!=0, std::string, std::string, std::string, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenEnabled, bool, activeArmor()!=0, currentRegen().regenEnabled, set_regenEnabled, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenForAI, bool, activeArmor()!=0, currentRegen().regenForAI, set_regenForAI, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenForPlayers, bool, activeArmor()!=0, currentRegen().regenForPlayers, set_regenForPlayers, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenRateIsPercentage, bool, activeArmor()!=0, currentRegen().regenRateIsPercentage, set_regenRateIsPercentage, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenInsideVehicle, bool, activeArmor()!=0, currentRegen().regenInsideVehicle, set_regenInsideVehicle, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenWhenEmpty, bool, activeArmor()!=0, currentRegen().regenWhenEmpty, set_regenWhenEmpty, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenWhileMoving, bool, activeArmor()!=0, currentRegen().regenWhileMoving, set_regenWhileMoving, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenWhileEngineRunning, bool, activeArmor()!=0, currentRegen().regenWhileEngineRunning, set_regenWhileEngineRunning, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenStopOnCriticalDamage, bool, activeArmor()!=0, currentRegen().regenStopOnCriticalDamage, set_regenStopOnCriticalDamage, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenResetOnDamage, bool, activeArmor()!=0, currentRegen().regenResetOnDamage, set_regenResetOnDamage, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenDelay, float, activeArmor()!=0, currentRegen().regenDelay, set_regenDelay, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenRate, float, activeArmor()!=0, currentRegen().regenRate, set_regenRate, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenInterval, float, activeArmor()!=0, currentRegen().regenInterval, set_regenInterval, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenMinHealth, float, activeArmor()!=0, currentRegen().regenMinHealth, set_regenMinHealth, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenMaxHealth, float, activeArmor()!=0, currentRegen().regenMaxHealth, set_regenMaxHealth, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenDelayAfterRevive, float, activeArmor()!=0, currentRegen().regenDelayAfterRevive, set_regenDelayAfterRevive, kGameLogicCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armor.regenDamageThreshold, float, activeArmor()!=0, currentRegen().regenDamageThreshold, set_regenDamageThreshold, kGameLogicCompConsoleTag)
} } } // namespace dice::hfe::world
