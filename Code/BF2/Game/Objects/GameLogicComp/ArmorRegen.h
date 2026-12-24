// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/2
#pragma once
#include <cmath>
#include <initializer_list>
#include <unordered_map>

namespace dice { namespace hfe { namespace world {
class ArmorGLCompTemplate;
class ArmorGLComp;
namespace regen {
struct Global {
    bool regenEnabled=true, regenAIEnabled=true, regenSoldierDefault=false;
    bool regenAIDefault=false;              // bots heal also where the model says only players do
    float regenRateMultiplier=1, regenDelayMultiplier=1;
};
struct Policy {
    bool regenEnabled=false, regenRateIsPercentage=false;
    bool regenForPlayers=true, regenForAI=false, regenResetOnDamage=true;
    bool regenInsideVehicle=true, regenStopOnCriticalDamage=false;
    bool regenWhenEmpty=false, regenWhileMoving=true, regenWhileEngineRunning=true;
    float regenDelay=8, regenRate=5, regenInterval=.2f;
    float regenMaxHealth=1, regenMinHealth=0, regenDamageThreshold=0, regenDelayAfterRevive=0;

    bool allowed(const Global& g,bool occupied,bool ai,bool soldier,bool embarked) const {
        if (!g.regenEnabled || !regenEnabled) return false;
        if (!occupied) return !soldier && regenWhenEmpty;
        if (soldier && embarked && !regenInsideVehicle) return false;
        return ai ? (regenForAI || g.regenAIDefault) && g.regenAIEnabled : regenForPlayers;
    }
    template<class EngineRunning>
    bool vehicleAllowed(bool moving,EngineRunning running) const {
        return (!moving || regenWhileMoving) && (regenWhileEngineRunning || !running());
    }
    bool blocked(float hp,float critical) const {
        return hp<=0 || (regenStopOnCriticalDamage && hp<=critical);
    }
};
struct Clock {
    double elapsed=0, credit=0;
    bool revived=false;
    void reset() { elapsed=credit=0; revived=false; }
    void revive() { reset(); revived=true; }
    // own: what the critical state takes by itself every second. Where a model lets a vehicle heal in that state
    // it is no new hit, or the delay would never end.
    void damage(const Policy& p,float loss,float hp,float critical,bool own=false) {
        if (p.blocked(hp,critical) || (!own && p.regenResetOnDamage && loss>0 && loss>=p.regenDamageThreshold))
            reset();
    }
    float advance(const Policy& p,const Global& g,double dt,float hp,float maximum,float critical) {
        const float cap=maximum*p.regenMaxHealth;
        if (!p.regenEnabled || !g.regenEnabled || p.blocked(hp,critical) ||
            !(maximum>0 && hp>=maximum*p.regenMinHealth && hp<cap && cap<=maximum) ||
            !(p.regenInterval>0 && p.regenRate>0 && g.regenRateMultiplier>0)) {
            reset();
            return 0;
        }
        if (!(dt>0 && std::isfinite(dt))) return 0;
        const double delay=double(revived?p.regenDelayAfterRevive:p.regenDelay)*g.regenDelayMultiplier;
        const double remaining=delay>elapsed ? delay-elapsed : 0;
        elapsed+=dt;
        if (dt<=remaining) return 0;
        credit+=dt-remaining;
        const double interval=p.regenInterval;
        const double steps=std::floor((credit+interval*1e-6)/interval);
        if (steps<1) return 0;
        credit-=steps*interval;
        const double amount=steps*interval*p.regenRate*g.regenRateMultiplier*
            (p.regenRateIsPercentage?double(maximum)/100:1);
        if (amount>=cap-hp) { reset(); return cap-hp; }
        return static_cast<float>(amount);
    }
};
// Marks the damage that the critical state of a component causes, for as long as it is applied.
class OwnLoss {
public:
    explicit OwnLoss(const ArmorGLComp* c) : m_before(current()) { current()=c; }
    ~OwnLoss() { current()=m_before; }
    static bool of(const ArmorGLComp* c) { return c && current()==c; }
private:
    OwnLoss(const OwnLoss&);
    OwnLoss& operator=(const OwnLoss&);
    static const ArmorGLComp*& current() { static thread_local const ArmorGLComp* value=nullptr; return value; }
    const ArmorGLComp* m_before;
};
struct State : Clock {
    bool positioned=false;
    float x=0,y=0,z=0;
    bool moving(float a,float b,float c,float dt) {
        const float dx=a-x, dy=b-y, dz=c-z;
        const bool moved=!positioned || dx*dx+dy*dy+dz*dz > .01f*dt*dt;
        x=a; y=b; z=c; positioned=true;
        return moved;
    }
};
// Keep the recovered component and template layouts unchanged.
struct Registry {
    Global global;
    std::unordered_map<const ArmorGLCompTemplate*,Policy> models;
    std::unordered_map<const ArmorGLComp*,State> clocks;
    const Policy* policy(const ArmorGLCompTemplate* t,bool soldier) const {
        if (!global.regenEnabled) return nullptr;
        auto found=models.find(t);
        if (found!=models.end()) return found->second.regenEnabled?&found->second:nullptr;
        if (!soldier || !global.regenSoldierDefault) return nullptr;
        static const Policy fallback=[](){ Policy p; p.regenEnabled=true; return p; }();
        return &fallback;
    }
};
inline Registry& registry() { static Registry instance; return instance; }
inline bool valid(bool) { return true; }
inline bool valid(float v) { return std::isfinite(v) && v>=0; }
}
} } }
