// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Simulation state outside retail layouts.
// Rules only: no engine type is used here, so Code/Tests/functional_damage.cpp runs them alone.
// The server owns the state; clients receive it (FunctionalNet.h, FunctionalRuntime.inl).
#pragma once
#include <cctype>
#include <cmath>
#include <cstddef>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <unordered_map>
#include "FunctionalNet.h"
namespace dice { namespace hfe { namespace world {
class IObject;
namespace functional {
enum System { Motor, Rotation, Elevation, Steering, Transmission, Aero, Electric, Count };
static_assert(Count==StateSystems,"the wire format carries every system");
// Parts are numbered in the order of their addPart lines; the wire carries one bit each.
enum { MaxParts=16 };
inline const char* systemName(int system) {
    static const char* const names[]={"Engine","Rotation","Elevation","Steering","Transmission","Aero","Electric"};
    return names[system];
}
inline int systemIndex(const std::string& name) {
    for (int i=0;i<Count;++i) if (name==systemName(i)) return i;
    return -1;
}
inline bool unit(float v) { return v>=0 && v<=1; }
inline float clamp(float v) { return v<0?0:v>1?1:v; }
inline bool sameName(const std::string& a,const std::string& b) {
    if (a.size()!=b.size()) return false;
    for (std::size_t i=0;i<a.size();++i)
        if (std::tolower(static_cast<unsigned char>(a[i]))!=std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
inline bool contains(const std::vector<std::string>& names,const std::string& name) {
    for (const auto& n:names) if (sameName(n,name)) return true;
    return false;
}
struct Rule {
    bool active=false;
    float damaged=.75f,critical=.4f,off=.1f;
    float medium=.65f,low=.25f,sensitivity=1,repair=1;
    unsigned cycle=0,cut=0;
    std::vector<std::string> targets;                // children this system moves; none = the whole vehicle
    bool aims(const std::string& name) const { return targets.empty() || contains(targets,name); }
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
// A named part that a critical hit puts out of order: weapons that stop firing, systems that stop.
struct Part {
    std::string name;
    std::vector<std::string> objects,materials,weapons;
    unsigned systems=0;                              // one bit per System
    float hitDamage=0,hitChance=0;                   // one hit: least damage, chance (0 = off)
    float burstDamage=0,burstTime=0,burstChance=0;   // total damage within a time, chance (0 = off)
    float selfRepair=0;                              // seconds; 0 = it must be repaired
    float repair=.2f;                                // share of full health a repair must bring
    bool splash=false;                               // nearby explosions count too
};
struct PartState {
    bool broken=false;
    float time=0,mended=0;
    std::vector<std::pair<double,float>> recent;     // damage inside the burst time
};
enum { MaxBurstSeconds=60 };
// Alerts and effects name a system or a part: 0..Count-1, then Count + the part's number.
struct Effect { int source; std::string event,name; };
struct Alert {
    int source; std::string event,file; float volume; void* sample;
    bool outside=false;                              // in 3D at the vehicle, for everybody; else the crew, interior view
    bool loop=false;                                 // as long as the stage lasts
    float least=0,half=0;                            // outside: distances in metres; 0 = those of the engine's idle sound
};
// Which alert wins the single voice: the higher rank.
inline int alertRank(const std::string& event) {
    static const char* order[]={"FailureAttempt","OnRecovered","OnDamaged","OnCritical","OnDisabled"};
    for (int i=0;i<5;++i) if (event==order[i]) return i;
    return -1;
}
// Not an alert: the engine's own starter (EngineSound::syncStarter), heard outside unless its line says otherwise.
const char* const StarterEvent="OnRestarting";
// The stage an alert can last with. The other events are over as soon as they happen: they never loop.
inline int alertStage(const std::string& event) {
    return event=="OnDamaged"?1:event=="OnCritical"?2:event=="OnDisabled"?3:0;
}
inline bool sustained(const Alert& a) { return a.loop && alertStage(a.event)!=0; }
// What follows the file in damageSound: a lone volume, or outside (0/1), volume, loop (0/1) and
// optionally "min/half" distances. A refused line changes nothing.
struct SoundNumbers { bool outside=false,loop=false;float volume=1,least=0,half=0; };
inline bool parseNumber(const std::string& text,float& value) {
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    float v=0;char more=0;
    if (!(in >> v) || (in >> more) || !std::isfinite(v)) return false;
    value=v;return true;
}
inline bool parseSound(const std::vector<std::string>& n,bool starter,SoundNumbers& result) {
    SoundNumbers s;
    if (n.size()==1) {
        s.outside=starter;
        if (!parseNumber(n[0],s.volume) || !unit(s.volume)) return false;
        result=s;return true;
    }
    if (n.size()!=3 && n.size()!=4) return false;
    float outside=0,loop=0;
    if (!parseNumber(n[0],outside) || !parseNumber(n[1],s.volume) || !parseNumber(n[2],loop)) return false;
    if ((outside!=0 && outside!=1) || (loop!=0 && loop!=1) || !unit(s.volume)) return false;
    s.outside=outside==1;s.loop=loop==1;
    if (n.size()==4) {
        const std::size_t slash=n[3].find('/');
        if (slash==std::string::npos || !parseNumber(n[3].substr(0,slash),s.least) || !parseNumber(n[3].substr(slash+1),s.half)) return false;
        if (!(s.least>0) || !(s.half>s.least+.01f)) return false;   // closer than that, the sound engine drops the second one
    }
    result=s;return true;
}
// Channels of a .wav or .ogg from its first bytes, 0 when unknown. OpenAL never places a stereo sound:
// it would be heard at full volume all over the map.
inline int clipChannels(const unsigned char* head,std::size_t size) {
    const std::string text(reinterpret_cast<const char*>(head),size);
    const std::size_t wave=text.compare(0,4,"RIFF")==0?text.find("fmt "):std::string::npos;
    if (wave!=std::string::npos && wave+11<size) return head[wave+10]|(head[wave+11]<<8);
    const std::size_t ogg=text.compare(0,4,"OggS")==0?text.find("\x01vorbis"):std::string::npos;
    if (ogg!=std::string::npos && ogg+11<size) return head[ogg+11];
    return 0;
}
// What the crew hears when a stage changes. A repair never sounds like new damage: it only says that
// a stopped function works again, or that nothing is damaged any more.
inline const char* alertEvent(int previous,int next) {
    if (next<previous) return next==0 || previous==3?"OnRecovered":nullptr;
    if (next==previous) return nullptr;
    return next==1?"OnDamaged":next==2?"OnCritical":"OnDisabled";
}
// Horizontal motion only. Ignore resting jitter and saturate the sound envelope.
inline float trackLevel(float vx,float vz,float rate) {
    const float squared=vx*vx+vz*vz;
    if (!(squared>.01f) || !std::isfinite(squared)) return 0;
    return clamp(std::sqrt(squared)*rate);
}
// The cabin ambience is the engine heard from inside: 1.5 s to leave with it, 1 s to come back.
inline float cabinLevel(float level,float target,float dt) {
    if (level>target) return std::max(target,level-dt/1.5f);
    return std::min(target,level+dt);
}
// Power after an engine start: nothing for delay seconds, then a linear rise over ramp seconds.
inline float rampUp(float elapsed,float delay,float ramp) {
    if (elapsed<delay) return 0;
    return ramp>0?clamp((elapsed-delay)/ramp):1;
}
// starter: the sound of an engine being cranked right now, else null. placed: it has its own distances.
struct EngineFeedback { bool sound=false,effects=false;float power=1;bool stalled=false;void* starter=nullptr;bool placed=false; };
EngineFeedback feedback(IObject* engine);
// Level of the cabin ambience in this seat: 1 unless every engine of the vehicle is dead.
float cabinTarget(IObject* seat);
struct Profile {
    // Switches. Nothing happens until enabled is written; the others only cut a function whose
    // own lines are present.
    bool enabled=false,staged=true,hits=true,bursts=true,selfRepair=true,sounds=true,visuals=true;
    bool engineSound=false,engineEffects=false;
    bool log=false;                                  // FunctionalLog.h
    float restartDelay=0,restartHealth=0;
    float cabinSound=0;                             // with engineSound: what is left of the ambience
    bool ai=true,abandon=true,wait=true,repair=true,independent=false,stepped=false,automatic=false;
    float timeout=15,margin=0,delay=5,rate=.02f,interval=1;
    float range=300;                                 // metres within which somebody outside is told what he can see and hear
    Rule rules[Count];
    std::vector<Part> parts;
    std::vector<Effect> effects;
    std::vector<Alert> alerts;
    std::string selected;
    int part=-1;                                     // the part the part* lines configure
    // addDamageSystem starts the target list again, so a file run twice changes nothing.
    bool select(const std::string& name) {
        const int system=systemIndex(name);
        selected=system>=0?name:"";
        if (system<0) return false;
        rules[system].active=true;
        rules[system].targets.clear();
        return true;
    }
    bool addTarget(const std::string& name) {
        const int system=systemIndex(selected);
        if (system<0) return false;
        if (!contains(rules[system].targets,name)) rules[system].targets.push_back(name);
        return true;
    }
    // A part declared twice starts again from the defaults, so a file run twice changes nothing.
    bool addPart(const std::string& name) {
        part=-1;
        if (name.empty() || systemIndex(name)>=0) return false;
        for (std::size_t i=0;i<parts.size();++i)
            if (sameName(parts[i].name,name)) { part=static_cast<int>(i);parts[i]=Part();parts[i].name=name;return true; }
        if (parts.size()>=MaxParts) return false;
        parts.push_back(Part());parts.back().name=name;
        part=static_cast<int>(parts.size())-1;
        return true;
    }
    int source(const std::string& name) const {
        const int system=systemIndex(name);
        if (system>=0) return system;
        for (std::size_t i=0;i<parts.size();++i) if (sameName(parts[i].name,name)) return Count+static_cast<int>(i);
        return -1;
    }
};
// The systems and parts whose failure shows outside the vehicle, one bit each. What moves it and its lights always
// do: whoever watches it computes its motion between two messages and needs the same power as the server. A jammed
// turret or a dead gun only do with a sound or an effect of their own.
struct Outside { unsigned systems=(1u<<Motor)|(1u<<Transmission)|(1u<<Steering)|(1u<<Aero)|(1u<<Electric),parts=0; };
inline Outside outside(const Profile& p) {
    Outside o;
    const auto add=[&](int source) { if (source<Count) o.systems|=1u<<source; else o.parts|=1u<<(source-Count); };
    if (p.sounds) for (const auto& a:p.alerts) if (a.outside) add(a.source);
    if (p.visuals) for (const auto& e:p.effects) add(e.source);
    return o;
}
// The vehicle as this player may know it. From outside: no health, power in eighths, and that a wrench would
// help only for its own side.
inline State seenFrom(const State& s,Audience who,const Outside& o,bool friendly) {
    if (who==Crew) return s;
    State v;v.object=s.object;v.model=s.model;
    if (who==Nobody) return v;
    v.broken=static_cast<unsigned short>(s.broken&o.parts);
    v.whole=static_cast<unsigned char>(s.whole&o.systems);
    v.cranking=s.cranking && (o.systems&(1u<<Motor));
    v.repair=s.repair && friendly;
    for (int i=0;i<Count;++i) if ((o.systems>>i)&1) {
        const int eighths=(s.factor[i]+16)/32*32;
        v.stages[i]=s.stages[i];
        v.factor[i]=static_cast<unsigned char>(s.factor[i]==0 || s.factor[i]==255?s.factor[i]:eighths<32?32:eighths>224?224:eighths);
    }
    return v;
}
struct Runtime {
    const Profile* profile=nullptr;
    unsigned id=0;
    unsigned phase=0;                                // network id: both sides misfire at the same steps
    int stages[Count]={};
    int own[Count]={};                               // the stage health alone gives
    unsigned whole=0;                                // systems a part stopped, named child or not
    float hp[Count]={},factor[Count]={};
    std::vector<PartState> parts;
    float previous=1,disabledTime=0,quiet=0;
    float restartTime=0;
    bool ready=false;                                // server: repaired enough, only the start is missing
    bool cranking=false;                             // ready, and a driver is on the starter
    bool weak=false;
    unsigned nextAttempt=0,nextNote=0;
    unsigned shownBroken=0;                          // server: the parts last announced
    std::vector<std::vector<unsigned>> effects;      // live effect ids per source
    struct Emission { std::size_t alert;void* sound;void* node; };
    std::vector<Emission> heard;                     // the sounds this vehicle makes outside (FunctionalAudio.inl)
    // Server: what each player knows of the vehicle, and the state last compared with it.
    Book book;
    State shown;
    bool pending=false;
    float advised=1;                                 // the condition last given to the bots
    // Client: this state comes from the server.
    bool following=false,workLeft=false;
    Runtime() { for(int i=0;i<Count;++i) hp[i]=factor[i]=1; }

    int starter() const { return cranking?2:ready?1:0; }
    int stageOf(int source) const {                  // of a system or a part, as alerts number them
        if (source<Count) return stages[source];
        const std::size_t part=static_cast<std::size_t>(source-Count);
        return part<parts.size() && parts[part].broken?3:0;
    }
    // A looping alert lasts as long as its stage. The starter takes over from the sound of a dead engine.
    bool lasts(const Alert& a) const {
        return sustained(a) && stageOf(a.source)==alertStage(a.event) && !(a.source==Motor && cranking);
    }
    // The crew hears one loop at a time: the most serious stage, the first line when two are equal.
    const Alert* cabinLoop(const Profile& p) const {
        const Alert* best=nullptr;
        for (const Alert& a:p.alerts)
            if (!a.outside && lasts(a) && (!best || alertStage(a.event)>alertStage(best->event))) best=&a;
        return best;
    }
    bool anyBroken() const { for (const auto& s:parts) if (s.broken) return true; return false; }
    // Share of the movement this system leaves to the child of that name at this step. A system that names
    // children holds only those back, also when a part stopped it: a jammed turret does not lock the wheels.
    float output(const Profile& p,int system,const std::string& name,unsigned tick) const {
        const Rule& r=p.rules[system];
        const bool misfires=r.cycle && stages[system]==2;
        if ((factor[system]==1 && !misfires) || !r.aims(name)) return 1;
        return misfires && (tick+phase+unsigned(system))%r.cycle<r.cut?0:factor[system];
    }
    // Is that child held still for good, so that asking for it is an attempt that fails?
    bool stopped(const Profile& p,int system,const std::string& name) const {
        return stages[system]==3 && p.rules[system].aims(name);
    }
    // Do the engine settings of the vehicle concern the engine of that name, and is it dead?
    bool governs(const Profile& p,const std::string& engine) const {
        if (!p.rules[Motor].aims(engine)) return false;
        if (p.rules[Motor].active || ((whole>>Motor)&1)) return true;
        for (const auto& part:p.parts) if (part.systems&(1u<<Motor)) return true;
        return false;
    }
    bool stalled(const Profile& p,const std::string& engine) const { return governs(p,engine) && stopped(p,Motor,engine); }
    // A system with a health of its own that a repair can still raise.
    bool worn(const Profile& p,int system) const {
        return p.independent && p.staged && p.repair && p.rules[system].active && p.rules[system].repair>0 && hp[system]<1;
    }
    // Is there anything here for a wrench, even at full health?
    bool needsRepair(const Profile& p) const {
        if (workLeft || anyBroken()) return true;
        for (int i=0;i<Count;++i) if (worn(p,i)) return true;
        return false;
    }
    // The vehicle for a bot that looks for work: 1 when a wrench finds nothing to do but the health itself, else
    // the health of its most worn system, and half at most with a broken part. A part that comes back by itself
    // in Patience seconds is not worth the walk.
    enum { Patience=20 };
    float condition(const Profile& p) const {
        float left=1;
        for (int i=0;i<Count;++i) if (worn(p,i) && hp[i]<left) left=hp[i];
        for (std::size_t i=0;i<parts.size() && i<p.parts.size();++i) {
            const float wait=p.selfRepair?p.parts[i].selfRepair:0;
            if (parts[i].broken && (wait<=0 || wait>Patience) && left>.5f) left=.5f;
        }
        return left<.01f?.01f:left;
    }
    unsigned broken() const {
        unsigned bits=0;
        for (std::size_t i=0;i<parts.size() && i<MaxParts;++i) if (parts[i].broken) bits|=1u<<i;
        return bits;
    }
    unsigned stopped(const Profile& p) const {
        unsigned bits=0;
        for (std::size_t i=0;i<parts.size() && i<p.parts.size();++i) if (parts[i].broken) bits|=p.parts[i].systems;
        return bits;
    }
    // Health the vehicle really lost. matches(part) tells whether a direct hit struck that part.
    // draw() returns [0,1). Returns the parts that just broke, one bit each.
    template<class Match,class Draw>
    unsigned hit(const Profile& p,float loss,bool splash,double now,Match matches,Draw draw) {
        if (!(loss>0) || !std::isfinite(loss)) return 0;
        parts.resize(p.parts.size());
        unsigned fresh=0;
        for (std::size_t i=0;i<p.parts.size() && i<MaxParts;++i) {
            const Part& part=p.parts[i];
            PartState& s=parts[i];
            if (s.broken || (splash?!part.splash:!matches(part))) continue;
            bool failed=p.hits && part.hitChance>0 && loss>=part.hitDamage && draw()<part.hitChance;
            if (!failed && p.bursts && part.burstChance>0 && part.burstDamage>0 && part.burstTime>0) {
                if (!s.recent.empty() && s.recent.back().first==now) s.recent.back().second+=loss;
                else s.recent.push_back(std::make_pair(now,loss));
                std::size_t old=0;
                while (old<s.recent.size() && s.recent[old].first<now-part.burstTime) ++old;
                s.recent.erase(s.recent.begin(),s.recent.begin()+old);
                float total=0;
                for (const auto& r:s.recent) total+=r.second;
                if (total>=part.burstDamage) { s.recent.clear();failed=draw()<part.burstChance; }
            }
            if (failed) { s=PartState();s.broken=true;fresh|=1u<<i; }
        }
        return fresh;
    }
    // A wrench or a depot brought this share of full health. True when something was waiting for it.
    bool mend(const Profile& p,float share) {
        if (!(share>0)) return false;
        bool work=false;
        for (std::size_t i=0;i<parts.size() && i<p.parts.size();++i) {
            PartState& s=parts[i];
            if (!s.broken) continue;
            work=true;
            s.mended+=share;
            if (s.mended+1.e-5f>=p.parts[i].repair) s=PartState();
        }
        // What does not fit into the health any more goes straight to the systems that keep a health of their
        // own; advance() gives them the rest, with the health itself.
        const float spare=share-clamp(1-previous);
        for (int i=0;i<Count;++i)
            if (spare>0 && worn(p,i)) { hp[i]=clamp(hp[i]+spare*p.rules[i].repair);work=true; }
        return work;
    }
    // manned: somebody asks for the engine. An empty vehicle waits, ready, for its next driver.
    void advance(const Profile& p,float ratio,float dt,bool regen,bool manned=true) {
        parts.resize(p.parts.size());
        for (std::size_t i=0;i<parts.size();++i) {
            PartState& s=parts[i];
            if (!s.broken) continue;
            s.time+=dt;
            if (p.selfRepair && p.parts[i].selfRepair>0 && s.time+1.e-4f>=p.parts[i].selfRepair) s=PartState();
        }
        const unsigned forced=stopped(p);
        ready=cranking=false;
        const float delta=ratio-previous;
        if (delta<0) quiet=0;
        else quiet+=dt;
        for(int i=0;i<Count;++i) {
            const Rule& r=p.rules[i];
            const bool staged=r.active && p.staged;
            const bool cut=((forced>>i)&1)!=0;
            if (staged) {
                if (!p.independent) hp[i]=ratio;
                else {
                    if (delta<0) hp[i]=clamp(hp[i]+delta*r.sensitivity);
                    else if (p.repair && !regen) hp[i]=clamp(hp[i]+delta*r.repair);
                    if (p.automatic && quiet>=p.delay) hp[i]=clamp(hp[i]+dt*p.rate);
                }
                own[i]=r.classify(hp[i],own[i],p.margin);
            } else { hp[i]=1;own[i]=0; }
            int next=cut?3:own[i];
            if (i==Motor) {
                // The restart health only holds back an engine that health stopped.
                if (own[i]==3) weak=true;
                if (stages[i]==3) {
                    if (next==3 || (weak && hp[i]<p.restartHealth)) {
                        restartTime=0;
                        next=3;
                    } else {
                        ready=p.restartDelay>0;
                        restartTime=ready && !manned?0:restartTime+dt;
                        if (restartTime+1.e-6f<p.restartDelay) { next=3;cranking=manned; }
                        else { restartTime=0;weak=ready=false; }
                    }
                }
            }
            if (cut) whole|=1u<<i;
            else if (next!=3) whole&=~(1u<<i);
            stages[i]=next;
            const float f=next==3?0:staged?r.scale(hp[i],next,p.stepped):1;
            // The exact value the clients receive, so both sides drive with the same power. Misfires are not in
            // it: output() cuts them out of it, at the same steps on both sides.
            factor[i]=fromByte(toByte(f));
        }
        previous=ratio;
        if ((stages[Motor]!=3 || ready) && stages[Transmission]!=3) disabledTime=0;
        else disabledTime+=dt;
    }
    // Lasting output for the bots: a short misfire or a failure limited to one named child is not a loss.
    // Neither is an engine that only waits for its starter.
    float steady(const Profile& p,int system) const {
        const bool starts=system==Motor && ready;
        if (!starts && ((whole>>system)&1)) return 0;
        const Rule& r=p.rules[system];
        if (!p.staged || !r.active || !r.targets.empty()) return 1;
        return r.scale(hp[system],starts?own[system]:stages[system],p.stepped);
    }
    State capture() const {
        State s;
        s.broken=static_cast<unsigned short>(broken());
        s.whole=static_cast<unsigned char>(whole);
        s.cranking=cranking;
        s.repair=profile && needsRepair(*profile);
        for (int i=0;i<Count;++i) {
            s.stages[i]=static_cast<unsigned char>(stages[i]);
            s.hp[i]=toByte(hp[i]);
            s.factor[i]=toByte(factor[i]);
        }
        return s;
    }
    void restore(const Profile& p,const State& s) {
        parts.resize(p.parts.size());
        for (std::size_t i=0;i<parts.size() && i<MaxParts;++i) parts[i].broken=((s.broken>>i)&1)!=0;
        whole=s.whole;
        cranking=s.cranking;
        workLeft=s.repair;
        for (int i=0;i<Count;++i) {
            stages[i]=s.stages[i];
            hp[i]=fromByte(s.hp[i]);
            factor[i]=fromByte(s.factor[i]);
        }
    }
};
struct Received { State state;bool applied=false; };
struct Registry {
    std::unordered_map<const void*,Profile> models;
    std::unordered_map<IObject*,Runtime> live;
    std::unordered_map<unsigned,Received> received;  // client: by network id
};
inline Registry& db() { static Registry instance; return instance; }
float factor(IObject*,int);
void failedAttempt(IObject*,int);
bool stopped(IObject*,int);                      // held still for good; a misfire is not that
float health(IObject*,int);
int stage(IObject*,int);
bool starting(IObject*);                         // the starter is turning
bool partDown(IObject*,int index);               // index: order of the addPart lines, from 0
inline float drive(IObject* o) { return factor(o,Motor)*factor(o,Transmission); }

// Weapons out of order. weaponDown only answers; refuseShot also tells the local player.
bool weaponDown(IObject* weapon);
bool refuseShot(IObject* weapon);
// One line in the optional log, for the vehicle that carries this object.
void logFor(IObject* object,const std::string& text);

// Server. The strike being applied to one vehicle, for the damage it causes meanwhile.
// struck and material describe a direct hit; a null struck is a nearby explosion.
class Strike {
public:
    Strike(IObject* victim,IObject* struck,int material);
    ~Strike();
private:
    Strike(const Strike&);
    Strike& operator=(const Strike&);
    IObject* m_root;IObject* m_struck;int m_material;
    Strike* m_outer;
    friend void struck(IObject*,float);
    friend std::string blow(IObject*);
};
void struck(IObject* owner,float loss);
// Server: a wrench or depot repair. mendParts returns whether something was waiting for it.
bool mendParts(IObject* owner,float share);
bool needsRepair(IObject* object);               // also at full health

// Network (Game/Common/OpenBF2Channel.cpp calls them).
void forgetPlayer(int connectionId);             // server: he is told again what is damaged around him
void receive(const void* payload);
void forgetServer();
// Settings of a destroyed armor template.
void forgetModel(const void* model);
}
} } }
