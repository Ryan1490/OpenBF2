// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Included in ArmorGLComp.cpp.
#include "FunctionalDamage.h"
#include "FunctionalAudio.inl"
#include <mutex>
#include <atomic>
namespace dice { namespace hfe { namespace world { namespace functional {
static thread_local const void* regenerating=nullptr;
struct Mobility { float value,remaining,control; };
static std::mutex aiLock;
static std::atomic<bool> anyMobility{false};
static std::unordered_map<unsigned,Mobility> mobility;
#if defined(_WIN32)
extern "C" __declspec(dllexport)
#else
extern "C"
#endif
float bf2FunctionalMobility(int id,float* remaining,float* control) {
    if (!anyMobility.load(std::memory_order_relaxed)) return -1;
    std::lock_guard<std::mutex> guard(aiLock);
    const auto it=mobility.find(static_cast<unsigned>(id));
    if (it==mobility.end()) return -1;
    if (remaining) *remaining=it->second.remaining;
    if (control) *control=it->second.control;
    return it->second.value;
}
static Runtime* lookup(IObject* object) {
    auto& live=db().live;
    if (live.empty() || !object) return nullptr;
    auto it=live.find(getRootParent(object));
    return it==live.end()?nullptr:&it->second;
}
EngineFeedback feedback(IObject* engine) {
    Runtime* r=lookup(engine);
    if (!r || !r->profile->rules[Motor].active) return {};
    const Profile& p=*r->profile;
    const auto& target=p.rules[Motor].target;
    if (!target.empty() && target!=engine->getTemplate()->getName()) return {};
    return {p.engineSound,p.engineEffects,r->factor[Motor],r->stages[Motor]==3};
}
float factor(IObject* object,int system) {
    Runtime* r=lookup(object);
    if (!r || r->factor[system]==1) return 1;
    const auto& target=r->profile->rules[system].target;
    if (!target.empty() && target!=object->getTemplate()->getName()) return 1;
    return r->factor[system];
}
void failedAttempt(IObject* object,int system) {
    Runtime* r=lookup(object);
    if (!r || r->profile->cues.empty()) return;
    unsigned tick=WorldPref::getTickCount();
    if (r->nextAttempt[system] && int(tick-r->nextAttempt[system])<0) return;
    r->nextAttempt[system]=tick+30;
    playEvents(getRootParent(object),*r->profile,*r,system,"FailureAttempt");
}
float health(IObject* object,int system) {
    Runtime* r=lookup(object);
    return r?r->hp[system]:1;
}
int stage(IObject* object,int system) {
    Runtime* r=lookup(object);
    if (!r) return 0;
    if (system>=0) return r->stages[system];
    int worst=0;
    for (int s:r->stages) if (s>worst) worst=s;
    return worst;
}
static void clear(IObject* object) {
    auto& live=db().live;
    if (live.empty()) return;
    auto it=live.find(object);
    if (it==live.end()) return;
    Runtime& r=it->second;
    { std::lock_guard<std::mutex> guard(aiLock); mobility.erase(r.id); anyMobility.store(!mobility.empty(),std::memory_order_relaxed); }
    stopPresentation(object,r);
    live.erase(it);
}
static void update(IObject* owner,const void* model,float hp,float maximum,float dt,bool regen=false) {
    auto& data=db();
    if (data.models.empty() || !owner) return;
    if (!(hp>0 && maximum>0)) { clear(owner); return; }
    auto i=data.models.find(model);
    if (i==data.models.end() || !i->second.enabled) { clear(owner); return; }
    if (owner->getParent() || !owner->getTemplate() || owner->getTemplate()->getClassID()==CID_SoldierTemplate) return;
    const Profile& p=i->second;
    Runtime& r=data.live[owner];
    const bool fresh=!r.profile;
    r.profile=&p;
    const float ratio=clamp(hp/maximum);
    const bool changed=ratio!=r.previous;
    const float oldTime=r.disabledTime;
    const bool idChanged=r.id!=owner->getObjectId();
    if (!fresh && !changed && !idChanged && !p.automatic && !r.cycling && r.factor[Motor]*r.factor[Transmission]>0) return;
    int before[Count];
    for(int k=0;k<Count;++k) before[k]=r.stages[k];
    const unsigned priorId=r.id;
    r.id=owner->getObjectId();
    r.advance(p,ratio,dt,regen,WorldPref::getTickCount());
    // A named child or a temporary outage cannot establish loss of all propulsion.
    float power=1;
    for(int k:{int(Motor),int(Transmission)}) {
        const Rule& rule=p.rules[k];
        if (rule.active && rule.target.empty())
            power*=rule.scale(r.hp[k],r.stages[k],p.stepped);
    }
    const float limit=p.wait?p.timeout:0;
    const bool due=oldTime<limit && r.disabledTime>=limit;
    if (p.ai && (fresh || changed || idChanged || due || p.automatic || before[Motor]!=r.stages[Motor] ||
        int(oldTime/p.interval)!=int(r.disabledTime/p.interval))) {
        const float left=p.abandon?(limit>r.disabledTime?limit-r.disabledTime:0):-1;
        std::lock_guard<std::mutex> guard(aiLock);
        if (idChanged) mobility.erase(priorId);
        r.id=owner->getObjectId();
        float control=1;
        for (int k:{int(Rotation),int(Elevation)}) {
            const auto& rule=p.rules[k];
            if (rule.active && rule.target.empty()) {
                const float f=rule.scale(r.hp[k],r.stages[k],p.stepped);
                if (f<control) control=f;
            }
        }
        if ((power<1 || control<1) && r.id) mobility[r.id]={power<1?power:-1.f,left,control};
        else mobility.erase(r.id);
        anyMobility.store(!mobility.empty(),std::memory_order_relaxed);
    }
    bool transition=false;
    for(int k=0;k<Count;++k) if (before[k]!=r.stages[k]) transition=true;
    if (transition && !p.cues.empty()) present(owner,p,r);
#ifdef OPENBF2_INSTRUMENTATION
    if (obf2diag::armorEnabled() && (fresh || changed || transition || due)) {
        for(int k=0;k<Count;++k) if (p.rules[k].active) {
            obf2diag::Visibility sample={};
            float* d=sample.data;
            d[0]=ratio;d[1]=r.hp[k];d[2]=static_cast<float>(before[k]);
            d[3]=static_cast<float>(r.stages[k]);d[4]=r.factor[k];d[5]=r.disabledTime;
            d[6]=static_cast<float>(WorldPref::getTickCount());d[7]=p.ai?1.f:0.f;
            d[8]=p.abandon?(limit>r.disabledTime?limit-r.disabledTime:0):-1;
            for (unsigned j=0;j<p.cues.size() && j<r.activeSounds.size();++j)
                if (p.cues[j].system==k && r.activeSounds[j]) d[9]+=1;
            d[10]=static_cast<float>(r.effectsBySystem[k].size());
            obf2diag::functionalDamage(r.id,k,sample);
        }
    }
#endif
}
} } } }
