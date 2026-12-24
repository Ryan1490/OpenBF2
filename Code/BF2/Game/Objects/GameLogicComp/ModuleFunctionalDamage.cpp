// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. The ObjectTemplate.armor.* commands of functional
// damage, for the active armor template. They join the retail armor commands' list (same tag).
// A refused value keeps the previous one and leaves one line in the log.

#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/ContentError.h"
#include "../../../Core/Ids.h"
#include "../../../IO/File/FileManager.h"
#include "../../../IO/Stream/IStream.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Sound/BfSound.h"
#include "../../../Sound/SoundObjectTemplate.h"
#include "../../Main/Game.h"                              // isDedicated
#include "ArmorGLCompTemplate.h"
#include "FunctionalLog.h"
#if !DEDICATED
#include "../../Main/BF2ClientSeams.h"                   // hudManager
#include "../../../Menu/BF2HudManager.h"
#include "../../../Menu/Bf2HudBuilder.h"
#endif
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world {
namespace {
const char* const kTag="world.gameLogicComp";
ArmorGLCompTemplate* activeArmor() {
    return static_cast<ArmorGLCompTemplate*>(getActiveTemplateComponent(IID_IArmorGLCompTemplate));
}
functional::Profile& editedDamage() { return functional::db().models[activeArmor()]; }
const functional::Profile& damageSettings() {
    static const functional::Profile defaults;
    const auto& models=functional::db().models;
    auto it=models.find(activeArmor());
    return it==models.end()?defaults:it->second;
}
void refused(const char* command,const std::string& why) {
    IObjectTemplate* const active=objectTemplateManager?objectTemplateManager->getActiveObjectTemplate():0;
    const std::string text="ObjectTemplate.armor."+std::string(command)+" ignored for "+
        (active?active->getName():std::string("no template"))+": "+why;
    reportContentError("Game/Objects/GameLogicComp/ModuleFunctionalDamage.cpp",__LINE__,text);
    if (functional::refusals().size()<100) functional::refusals().push_back(text);
}
bool accept(bool valid,const char* command,float value) {
    if (!valid) { std::ostringstream text;text << "value " << value << " out of range";refused(command,text.str()); }
    return valid;
}
bool from(float v,float least,float most=3.e38f) { return std::isfinite(v) && v>=least && v<=most; }
int damageSystem(const char* command,const std::string& name) {
    const int k=functional::systemIndex(name);
    if (k<0) refused(command,"unknown system "+name);
    return activeArmor()?k:-1;
}
functional::Part* damagePart(const char* command) {
    if (!activeArmor()) return 0;
    const int i=damageSettings().part;
    if (i<0) { refused(command,"no addPart line before it");return 0; }
    return &editedDamage().parts[i];
}

// ---- Health stages
void damageMode(std::string s) {
    if (!activeArmor()) return;
    if (s=="HealthBased" || s=="Independent") editedDamage().independent=s=="Independent";
    else refused("functionalDamageMode","unknown mode "+s);
}
void damageCurve(std::string s) {
    if (!activeArmor()) return;
    if (s=="Progressive" || s=="Steps") editedDamage().stepped=s=="Steps";
    else refused("functionalDamageCurve","unknown curve "+s);
}
void addDamageSystem(std::string name) {
    if (!activeArmor()) return;
    damageSystem("addDamageSystem",name);            // says why when the name is unknown
    editedDamage().select(name);
}
void damageTarget(std::string name) {
    if (!activeArmor()) return;
    if (functional::systemIndex(damageSettings().selected)>=0) editedDamage().addTarget(name);
    else refused("damageSystemTarget","no addDamageSystem line before it");
}
void thresholdsFor(std::string name,float a,float b,float c) {
    const int k=damageSystem("damageThresholds",name);
    if(k>=0 && !editedDamage().rules[k].thresholds(a,b,c)) refused("damageThresholds",name+" needs 1 >= damaged > critical > off >= 0");
}
void outputFor(std::string name,float medium,float low) {
    const int k=damageSystem("damageOutput",name);
    if(k<0) return;
    if(!(functional::unit(medium) && low>0 && low<=medium)) { refused("damageOutput",name+" needs 1 >= damaged >= critical > 0");return; }
    auto& r=editedDamage().rules[k];r.medium=medium;r.low=low;
}
void sensitivityFor(std::string name,float loss,float repair) {
    const int k=damageSystem("damageSensitivity",name);
    if(k<0) return;
    if(!from(loss,0) || !from(repair,0)) { refused("damageSensitivity",name+" needs two values from 0");return; }
    auto& r=editedDamage().rules[k];r.sensitivity=loss;r.repair=repair;
}
void damageCycle(std::string name,int cycle,int cut) {
    const int k=damageSystem("damageIntermittent",name);
    if(k<0) return;
    if(!(cycle>=0 && cut>=0 && (cut<cycle || (!cycle && !cut)))) { refused("damageIntermittent",name+" needs cycle > cut >= 0");return; }
    auto& rule=editedDamage().rules[k];
    rule.cycle=static_cast<unsigned>(cycle);rule.cut=static_cast<unsigned>(cut);
}

// ---- Parts and critical hits
void addPart(std::string name) {
    if (activeArmor() && !editedDamage().addPart(name)) refused("addPart","\""+name+"\" is a system name, or more than 16 parts");
}
void partHitObject(std::string name) { if (auto* p=damagePart("partHitObject")) p->objects.push_back(name); }
void partHitMaterial(std::string name) { if (auto* p=damagePart("partHitMaterial")) p->materials.push_back(name); }
void partDisableWeapon(std::string name) { if (auto* p=damagePart("partDisableWeapon")) p->weapons.push_back(name); }
void partDisableSystem(std::string name) {
    auto* p=damagePart("partDisableSystem");
    const int k=p?damageSystem("partDisableSystem",name):-1;
    if (k>=0) p->systems|=1u<<k;
}
void partCriticalHit(float damage,float chance) {
    if (auto* p=damagePart("partCriticalHit")) {
        if (!from(damage,0) || !functional::unit(chance)) refused("partCriticalHit",p->name+" needs damage >= 0 and a chance from 0 to 1");
        else { p->hitDamage=damage;p->hitChance=chance; }
    }
}
void partCriticalBurst(float damage,float seconds,float chance) {
    if (auto* p=damagePart("partCriticalBurst")) {
        if (!from(damage,0) || !from(seconds,0,functional::MaxBurstSeconds) || !functional::unit(chance))
            refused("partCriticalBurst",p->name+" needs damage >= 0, 0 to 60 seconds and a chance from 0 to 1");
        else { p->burstDamage=damage;p->burstTime=seconds;p->burstChance=chance; }
    }
}
void partSelfRepair(float seconds) {
    if (auto* p=damagePart("partSelfRepair")) if (accept(from(seconds,0),"partSelfRepair",seconds)) p->selfRepair=seconds;
}
void partRepairShare(float share) {
    if (auto* p=damagePart("partRepairShare")) if (accept(share>0 && share<=1,"partRepairShare",share)) p->repair=share;
}
void partSplashDamage(bool on) { if (auto* p=damagePart("partSplashDamage")) p->splash=on; }

// ---- Alerts and effects, for a system or a part declared above
void effectFor(std::string name,std::string event,std::string effect) {
    if (!activeArmor()) return;
    const int source=damageSettings().source(name);
    if (source<0 || effect.empty() || (functional::alertRank(event)<0 && event!="DamagedLoop" && event!="CriticalLoop")) {
        refused("addDamageEffect","unknown system, part or event: "+name+" "+event);
        return;
    }
    auto& v=editedDamage().effects;
    for (const auto& e:v) if (e.source==source && e.event==event && e.name==effect) return;
    v.push_back({source,event,effect});
}
#if !DEDICATED
// The first stereo clip of a comma-separated list, else nothing.
std::string stereoClip(const std::string& files) {
    std::istringstream list(files);
    for (std::string file;std::getline(list,file,',');) {
        const std::size_t first=file.find_first_not_of(" \"");
        if (first==std::string::npos) continue;
        file=file.substr(first,file.find_last_not_of(" \"")+1-first);
        io::IStream* const stream=io::fileManager?io::fileManager->open(file,io::IFileSystem::FILEMODE_READ,
            static_cast<io::IFileSystem::FileAccess>(0),0):0;
        if (!stream) continue;
        unsigned char head[512];
        const unsigned size=stream->read(head,sizeof head);
        stream->release();
        if (functional::clipChannels(head,size<sizeof head?size:sizeof head)>1) return file;
    }
    return std::string();
}
#endif
// damageSound <system or part> <event> "<file>" <volume>, or <outside> <volume> <loop> [<min>/<half>].
// The sound needs no template in the .con. One line for the crew and one outside can share an event.
void soundFor(const std::string& name,const std::string& event,const std::string& file,const std::vector<std::string>& numbers) {
    if (!activeArmor()) return;
    const int source=damageSettings().source(name);
    const bool starter=source==functional::Motor && event==functional::StarterEvent;
    if (source<0 || (functional::alertRank(event)<0 && !starter) || file.empty()) {
        refused("damageSound","unknown system, part or event: "+name+" "+event);
        return;
    }
    functional::SoundNumbers s;
    if (!functional::parseSound(numbers,starter,s)) {
        refused("damageSound",name+" "+event+" needs a volume, or outside (0/1) volume (0 to 1) loop (0/1) and maybe min/half distances");
        return;
    }
    void* sample=0;
#if !DEDICATED
    if (!isDedicated() && g_bfSound && g_bfSound->engine()) {
        const std::string stereo=s.outside?stereoClip(file):std::string();
        if (!stereo.empty()) {
            refused("damageSound",name+" "+event+": "+stereo+" is stereo, only a mono file can be heard outside");
            return;
        }
        if (ISoundTemplate* const t=g_bfSound->engine()->createTemplate()) {
            setTemplateFilenames(t,file);
            t->setVolume(s.volume);
            t->setIs3dSound(s.outside);
            if (s.half>0) { t->setMinDistance(s.least);t->setHalfVolumeDistance(s.half); }
            t->setLoopCount(s.loop && (starter || functional::alertStage(event))?0:1);
            t->setStopType(0);
            t->setIsUsed();
            sample=t;
        }
    }
#endif
    functional::Alert alert={source,event,file,s.volume,sample};
    alert.outside=s.outside;alert.loop=s.loop;alert.least=s.least;alert.half=s.half;
    auto& v=editedDamage().alerts;
    for (auto& a:v) if (a.source==source && a.event==event && (starter || a.outside==s.outside)) {
        if (a.sample) static_cast<ISoundTemplate*>(a.sample)->release();
        a=alert;
        return;
    }
    v.push_back(alert);
}

// ---- Switches and values
void setFD_enabled(bool v) { editedDamage().enabled=v; }
void setFD_log(bool v) { editedDamage().log=v; }
void setFD_staged(bool v) { editedDamage().staged=v; }
void setFD_hits(bool v) { editedDamage().hits=v; }
void setFD_bursts(bool v) { editedDamage().bursts=v; }
void setFD_selfRepair(bool v) { editedDamage().selfRepair=v; }
void setFD_sounds(bool v) { editedDamage().sounds=v; }
void setFD_visuals(bool v) { editedDamage().visuals=v; }
void setFD_ai(bool v) { editedDamage().ai=v; }
void setFD_repair(bool v) { editedDamage().repair=v; }
void setFD_automatic(bool v) { editedDamage().automatic=v; }
void setFD_abandon(bool v) { editedDamage().abandon=v; }
void setFD_wait(bool v) { editedDamage().wait=v; }
void setFD_engineSound(bool v) { editedDamage().engineSound=v; }
void setFD_cabinSound(float v) { if (accept(from(v,0,1),"damageCabinSound",v)) editedDamage().cabinSound=v; }
void setFD_engineEffects(bool v) { editedDamage().engineEffects=v; }
void setFD_restartHealth(float v) { if (accept(from(v,0,1),"damageEngineRestartHealth",v)) editedDamage().restartHealth=v; }
void setFD_restartDelay(float v) { if (accept(from(v,0),"damageEngineRestartDelay",v)) editedDamage().restartDelay=v; }
void setFD_timeout(float v) { if (accept(from(v,0),"aiDisabledVehicleTimeout",v)) editedDamage().timeout=v; }
void setFD_interval(float v) { if (accept(from(v,.1f),"aiDamageReevaluationDelay",v)) editedDamage().interval=v; }
void setFD_delay(float v) { if (accept(from(v,0),"functionalDamageRepairDelay",v)) editedDamage().delay=v; }
void setFD_rate(float v) { if (accept(from(v,0,1),"functionalDamageRepairRate",v)) editedDamage().rate=v; }
void setFD_range(float v) { if (accept(from(v,0,5000),"functionalDamageRange",v)) editedDamage().range=v; }
void setFD_margin(float v) { if (accept(from(v,0,1),"functionalDamageHysteresis",v)) editedDamage().margin=v; }
} // namespace

BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
BF2_CONSOLE_PROPERTY_FN(armor.enableFunctionalDamage, bool, activeArmor()!=0, damageSettings().enabled, setFD_enabled, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageLog, bool, activeArmor()!=0, damageSettings().log, setFD_log, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.enableDamageStages, bool, activeArmor()!=0, damageSettings().staged, setFD_staged, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.enableCriticalHits, bool, activeArmor()!=0, damageSettings().hits, setFD_hits, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.enableCriticalBursts, bool, activeArmor()!=0, damageSettings().bursts, setFD_bursts, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.enablePartSelfRepair, bool, activeArmor()!=0, damageSettings().selfRepair, setFD_selfRepair, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.enableDamageSounds, bool, activeArmor()!=0, damageSettings().sounds, setFD_sounds, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.enableDamageEffects, bool, activeArmor()!=0, damageSettings().visuals, setFD_visuals, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineSound, bool, activeArmor()!=0, damageSettings().engineSound, setFD_engineSound, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageCabinSound, float, activeArmor()!=0, damageSettings().cabinSound, setFD_cabinSound, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineEffects, bool, activeArmor()!=0, damageSettings().engineEffects, setFD_engineEffects, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineRestartHealth, float, activeArmor()!=0, damageSettings().restartHealth, setFD_restartHealth, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.damageEngineRestartDelay, float, activeArmor()!=0, damageSettings().restartDelay, setFD_restartDelay, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageAI, bool, activeArmor()!=0, damageSettings().ai, setFD_ai, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRepair, bool, activeArmor()!=0, damageSettings().repair, setFD_repair, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageAutoRepair, bool, activeArmor()!=0, damageSettings().automatic, setFD_automatic, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiAllowVehicleAbandon, bool, activeArmor()!=0, damageSettings().abandon, setFD_abandon, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiWaitForRepair, bool, activeArmor()!=0, damageSettings().wait, setFD_wait, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiDisabledVehicleTimeout, float, activeArmor()!=0, damageSettings().timeout, setFD_timeout, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.aiDamageReevaluationDelay, float, activeArmor()!=0, damageSettings().interval, setFD_interval, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRepairDelay, float, activeArmor()!=0, damageSettings().delay, setFD_delay, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRepairRate, float, activeArmor()!=0, damageSettings().rate, setFD_rate, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageHysteresis, float, activeArmor()!=0, damageSettings().margin, setFD_margin, kTag)
BF2_CONSOLE_PROPERTY_FN(armor.functionalDamageRange, float, activeArmor()!=0, damageSettings().range, setFD_range, kTag)
BF2_CONSOLE_METHOD_1(armor.functionalDamageMode, damageMode, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.functionalDamageCurve, damageCurve, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.addDamageSystem, addDamageSystem, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.damageSystemTarget, damageTarget, std::string, kTag)
BF2_CONSOLE_METHOD_4(armor.damageThresholds, thresholdsFor, activeArmor()!=0, std::string, float, float, float, kTag)
BF2_CONSOLE_METHOD_3(armor.damageIntermittent, damageCycle, activeArmor()!=0, std::string, int, int, kTag)
BF2_CONSOLE_METHOD_3(armor.damageOutput, outputFor, activeArmor()!=0, std::string, float, float, kTag)
BF2_CONSOLE_METHOD_3(armor.damageSensitivity, sensitivityFor, activeArmor()!=0, std::string, float, float, kTag)
// Four to seven raw arguments; parseSound reads the numbers. A macro, as the class is named after its line.
#define DAMAGE_SOUND_COMMAND \
namespace {                                                                                                                 \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                                               \
{                                                                                                                           \
    BF2_CC_HEAD(armor.damageSound, 0, 4, 7, "void", false)                                                                  \
        for (int i=0;i<7;++i) m_argTypes[i]="std::string";                                                                  \
    BF2_CC_TAIL(7, kTag)                                                                                                    \
    bool isObjectActive() const { return activeArmor()!=0; }                                                                \
    void executeObjectMethod()                                                                                              \
    {                                                                                                                       \
        if (m_argCount<4 || m_argCount>7) return;                                                                           \
        const std::string name=BF2_CC_ARG(std::string, 0),event=BF2_CC_ARG(std::string, 1),file=BF2_CC_ARG(std::string, 2); \
        std::vector<std::string> numbers;                                                                                   \
        for (int i=3;i<m_argCount;++i) numbers.push_back(BF2_CC_ARG(std::string, i));                                       \
        m_hasReturnValue=false;                                                                                             \
        soundFor(name,event,file,numbers);                                                                                  \
    }                                                                                                                       \
    void setArgFromString(int, const std::string&) {}                                                                       \
    BF2_CC_NO_RETURN_AS_STRING                                                                                              \
    BF2_CC_COMMON_HOOKS                                                                                                     \
};                                                                                                                          \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                                         \
}
DAMAGE_SOUND_COMMAND
#undef DAMAGE_SOUND_COMMAND
BF2_CONSOLE_METHOD_3(armor.addDamageEffect, effectFor, activeArmor()!=0, std::string, std::string, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.addPart, addPart, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.partHitObject, partHitObject, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.partHitMaterial, partHitMaterial, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.partDisableWeapon, partDisableWeapon, std::string, kTag)
BF2_CONSOLE_METHOD_1(armor.partDisableSystem, partDisableSystem, std::string, kTag)
BF2_CONSOLE_METHOD_2(armor.partCriticalHit, partCriticalHit, float, float, kTag)
BF2_CONSOLE_METHOD_3(armor.partCriticalBurst, partCriticalBurst, activeArmor()!=0, float, float, float, kTag)
BF2_CONSOLE_METHOD_1(armor.partSelfRepair, partSelfRepair, float, kTag)
BF2_CONSOLE_METHOD_1(armor.partRepairShare, partRepairShare, float, kTag)
BF2_CONSOLE_METHOD_1(armor.partSplashDamage, partSplashDamage, bool, kTag)

#if !DEDICATED
// Asked by the HUD files that show these states: see Bf2HudBuilder::hasVariable.
namespace { bool hudHasVariable(std::string name) { return hudManager->getBuilder()->hasVariable(name); } }
BF2_CONSOLE_OBJECT("hudBuilder", 2, 0)
BF2_CONSOLE_METHOD_1_VALUE_RET_ACTIVE(hasVariable, hudHasVariable, bool, hudManager && hudManager->getBuilder(), std::string, kTag)
#endif

} // namespace world
} // namespace hfe
} // namespace dice
