// [CHOSEN, not recovered] Ryan1490/OpenBF2#2. Standalone C++14 policy test.
#include "../BF2/Game/Objects/GameLogicComp/ArmorRegen.h"
#include <cassert>
#include <cstdio>
using namespace dice::hfe::world::regen;
int main() {
    Policy p;
    Global g;
    Clock c;
    assert(!p.regenEnabled && !p.regenForAI && !g.regenSoldierDefault);
    p.regenEnabled=true;
    auto step=[&](double dt,float hp=50) { return c.advance(p,g,dt,hp,100,15); };
    assert(step(8)==0 && step(.2)==1);
    c.damage(p,1,50,15);
    assert(step(7)==0 && step(1.2)==1);
    p.regenDamageThreshold=3;
    c.damage(p,2,50,15);
    assert(step(.2)==1);
    c.damage(p,3,50,15);
    assert(step(.2)==0);
    c.revive();
    assert(step(.2)==1);
    p.regenStopOnCriticalDamage=true;
    assert(step(20,15)==0 && step(8,16)==0 && step(.2,16)==1);
    c.damage(p,.1f,15,15);
    assert(step(1,16)==0);
    assert(step(55,0)==0);
    p.regenMaxHealth=.75f;
    assert(step(20,74.75f)==.25f && step(20,87)==0);
    p.regenRateIsPercentage=true;
    p.regenRate=2;
    p.regenInterval=.5f;
    p.regenDelay=15;
    assert(c.advance(p,g,15.5,500,1000,150)==10);
    assert(c.advance(p,g,1.5,500,1000,150)==30);
    c.reset();
    g.regenRateMultiplier=2;
    g.regenDelayMultiplier=.5f;
    assert(c.advance(p,g,8,500,1000,150)==20);
    assert(p.allowed(g,true,true,false,false)==false);
    p.regenForAI=true;
    assert(p.allowed(g,true,true,false,false));
    g.regenAIEnabled=false;
    assert(!p.allowed(g,true,true,false,false));
    assert(!p.allowed(g,false,false,false,false));
    p.regenWhenEmpty=true;
    assert(p.allowed(g,false,false,false,false));
    p.regenInsideVehicle=false;
    assert(!p.allowed(g,true,false,true,true));
    p.regenWhileMoving=false;
    int scans=0;
    auto running=[&]() { ++scans; return true; };
    assert(!p.vehicleAllowed(true,running) && scans==0);
    assert(p.vehicleAllowed(false,running) && scans==0);
    p.regenWhileEngineRunning=false;
    assert(!p.vehicleAllowed(true,running) && scans==0);
    assert(!p.vehicleAllowed(false,running) && scans==1);
    assert(p.vehicleAllowed(false,[](){return false;}));
    p.regenMinHealth=.3f;
    assert(step(20,25)==0);
    for(int hz:{20,30,60,144}) {
        Policy a; Global b; Clock clock;
        a.regenEnabled=true;
        float hp=20;
        for(int i=0;i<10*hz;i++) hp+=clock.advance(a,b,1.0/hz,hp,100,0);
        assert(hp==30);
    }
    {   // A burning vehicle: 1 HP lost every second in the critical state, 5 HP a second healed after 8 seconds.
        Policy a; Global b; Clock clock;
        a.regenEnabled=true;
        const auto burn=[&](float hp,int seconds,int hitAt) {
            for(int i=1;i<=seconds;i++) {
                if (hp<=15) { hp-=1; clock.damage(a,1,hp,15,true); }
                if (i==hitAt) { hp-=1; clock.damage(a,1,hp,15); }
                hp+=clock.advance(a,b,1,hp,100,15);
            }
            return hp;
        };
        assert(burn(14,8,0)==6);
        clock.reset(); assert(burn(14,11,0)==18);        // it comes out of the critical state
        clock.reset(); assert(burn(14,11,5)==2);         // a real hit still starts the delay again
        a.regenStopOnCriticalDamage=true;
        clock.reset(); assert(burn(14,12,0)==2);         // and a model can forbid it as before
    }
    {   // Only the loss that the component causes itself, while it is applied.
        typedef dice::hfe::world::ArmorGLComp Component;
        const Component* const one=reinterpret_cast<const Component*>(8);
        const Component* const other=reinterpret_cast<const Component*>(16);
        assert(!OwnLoss::of(one));
        {
            OwnLoss mark(one);
            assert(OwnLoss::of(one) && !OwnLoss::of(other));
            { OwnLoss inner(other); assert(OwnLoss::of(other) && !OwnLoss::of(one)); }
            assert(OwnLoss::of(one));
        }
        assert(!OwnLoss::of(one));
    }
    std::puts("Armor regeneration OK: timing, thresholds, revival, cap, percent, permissions, 20/30/60/144 Hz, critical state");
}
