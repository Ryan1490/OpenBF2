// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Simulation state outside retail layouts.
#pragma once
#include <cmath>
#include <string>
#include <vector>
#include <unordered_map>
namespace dice { namespace hfe { namespace world {
class IObject;
namespace functional {
enum System { Motor, Rotation, Elevation, Steering, Transmission, Aero, Electric, Count };
inline int systemIndex(const std::string& name) {
    static const char* names[]={"Engine","Rotation","Elevation","Steering","Transmission","Aero","Electric"};
    for (int i=0;i<Count;++i) if (name==names[i]) return i;
    return -1;
}
inline bool unit(float v) { return v>=0 && v<=1; }
inline float clamp(float v) { return v<0?0:v>1?1:v; }
struct Rule {
    bool active=false;
    float damaged=.75f,critical=.4f,off=.1f;
    float medium=.65f,low=.25f,sensitivity=1,repair=1;
    unsigned cycle=0,cut=0;
    std::string target;
    bool thresholds(float a,float b,float c) {
        if (!(a<=1 && a>b && b>c && c>=0)) return false;
        damaged=a;critical=b;off=c;return true;
    }
    int classify(float hp,int previous,float margin) const {
        if (hp>=1) return 0;
        if (hp<=off || (previous==3 && hp<off+margin)) return 3;
        if (hp<=critical || (previous>=2 && hp<critical+margin)) return 2;
        if (hp<=damaged || (previous>=1 && hp<damaged+margin)) return 1;
        return 0;
    }
    float scale(float hp,int state,bool stepped) const {
        if (state==3) return 0;
        if (!state) return 1;
        if (stepped) return state==1?medium:low;
        if (state==1) return medium+(1-medium)*clamp((hp-critical)/(damaged-critical));
        return low+(medium-low)*clamp((hp-off)/(critical-off));
    }
};
struct Cue { int system; std::string event,name; bool effect; };
// Horizontal motion only. Ignore resting jitter and saturate the sound envelope.
inline float trackLevel(float vx,float vz,float rate) {
    const float squared=vx*vx+vz*vz;
    if (!(squared>.01f) || !std::isfinite(squared)) return 0;
    return clamp(std::sqrt(squared)*rate);
}
struct EngineFeedback { bool sound=false,effects=false;float power=1;bool stalled=false; };
EngineFeedback feedback(IObject* engine);
struct Profile {
    bool engineSound=false,engineEffects=false;
    float restartDelay=0,restartHealth=0;
    bool enabled=false,ai=true,abandon=true,wait=true,repair=true,independent=false,stepped=false,automatic=false;
    float timeout=15,margin=0,delay=5,rate=.02f,interval=1;
    Rule rules[Count];
    std::vector<Cue> cues;
    std::string selected;
};
struct Runtime {
    const Profile* profile=nullptr;
    unsigned id=0;
    int stages[Count]={},presented[Count]={};
    float hp[Count]={},factor[Count]={};
    float previous=1,disabledTime=0,quiet=0;
    float restartTime=0;
    bool cycling=false;
    unsigned nextAttempt[Count]={};
    std::vector<unsigned> voices,effects;
    std::vector<void*> activeSounds,soundNodes;
    std::vector<unsigned> effectsBySystem[Count];
    Runtime() { for(int i=0;i<Count;++i) hp[i]=factor[i]=1; }
    void advance(const Profile& p,float ratio,float dt,bool regen,unsigned tick=0) {
        cycling=false;
        const float delta=ratio-previous;
        if (delta<0) quiet=0;
        else quiet+=dt;
        for(int i=0;i<Count;++i) {
            const Rule& r=p.rules[i];
            if (!r.active) continue;
            if (!p.independent) hp[i]=ratio;
            else {
                if (delta<0) hp[i]=clamp(hp[i]+delta*r.sensitivity);
                else if (p.repair && !regen) hp[i]=clamp(hp[i]+delta*r.repair);
                if (p.automatic && quiet>=p.delay) hp[i]=clamp(hp[i]+dt*p.rate);
            }
            int next=r.classify(hp[i],stages[i],p.margin);
            if (i==Motor && stages[i]==3) {
                if (next==3 || hp[i]<p.restartHealth) {
                    restartTime=0;
                    next=3;
                } else {
                    restartTime+=dt;
                    if (restartTime+1.e-6f<p.restartDelay) next=3;
                    else restartTime=0;
                }
            }
            stages[i]=next;
            factor[i]=r.scale(hp[i],stages[i],p.stepped);
            if (r.cycle && stages[i]==2) {
                cycling=true;
                if ((tick+id+unsigned(i))%r.cycle<r.cut) factor[i]=0;
            }
        }
        previous=ratio;
        if (stages[Motor]!=3 && stages[Transmission]!=3) disabledTime=0;
        else disabledTime+=dt;
    }
};
struct Registry {
    std::unordered_map<const void*,Profile> models;
    std::unordered_map<IObject*,Runtime> live;
};
inline Registry& db() { static Registry instance; return instance; }
float factor(IObject*,int);
void failedAttempt(IObject*,int);
float health(IObject*,int);
int stage(IObject*,int);
inline float drive(IObject* o) { return factor(o,Motor)*factor(o,Transmission); }
}
} } }
