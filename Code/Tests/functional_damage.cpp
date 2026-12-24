// [CHOSEN, not recovered] Ryan1490/OpenBF2#4
#include "../BF2/Game/Objects/GameLogicComp/FunctionalDamage.h"
#include <cstdio>
#include <cmath>
#include <string>
using namespace dice::hfe::world::functional;
static int failures=0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n",__LINE__,#x);++failures; } } while(0)
int main(){
    Profile p; Runtime r;
    auto& e=p.rules[Motor]; e.active=true;
    CHECK(!e.thresholds(.4f,.6f,0));
    CHECK(!e.thresholds(1,.5f,-1));
    CHECK(e.thresholds(.75f,.4f,.1f));
    r.advance(p,.5f,0,false);
    CHECK(r.stages[Motor]==1 && r.factor[Motor]>.65f && r.factor[Elevation]==1);
    p.margin=.02f;
    r.advance(p,.08f,2,false);CHECK(r.factor[Motor]==0 && r.disabledTime==2);
    r.advance(p,.11f,1,false);CHECK(r.stages[Motor]==3);
    r.advance(p,.14f,1,false);CHECK(r.stages[Motor]==2 && !r.disabledTime);
    r.advance(p,1,1,false);CHECK(r.factor[Motor]==1);
    p.independent=true;e.sensitivity=2;
    r.advance(p,.5f,1,false);CHECK(r.hp[Motor]==0);
    r.advance(p,.6f,1,true);CHECK(r.hp[Motor]==0);
    r.advance(p,.9f,1,false);CHECK(r.hp[Motor]>.29f);
    p.automatic=true;p.delay=5;
    r.advance(p,.9f,3,false);CHECK(r.hp[Motor]>.35f);
    p.automatic=false;p.independent=false;e.cycle=60;e.cut=10;
    r.advance(p,.2f,1,false);
    CHECK(r.stages[Motor]==2 && r.output(p,Motor,"Engine",3)==0 && r.output(p,Motor,"Engine",15)>0 && r.disabledTime==0);
    {   // Each side works the misfires out from the number of the step: what goes over the wire does not move for them.
        const State sent=r.capture();
        Runtime client;client.restore(p,sent);
        int moved=0,apart=0;
        for (unsigned tick=0;tick<120;++tick) {
            r.advance(p,.2f,1/30.f,false);
            if (!r.capture().same(sent)) ++moved;
            if (client.output(p,Motor,"Engine",tick)!=r.output(p,Motor,"Engine",tick)) ++apart;
        }
        CHECK(moved==0);CHECK(apart==0);
    }
    // A real stall requires sustained recovery. Intermittent loss never latches.
    e.cycle=e.cut=0;p.restartHealth=.3f;p.restartDelay=2;
    r.advance(p,.08f,0,false);CHECK(r.stages[Motor]==3);
    r.advance(p,.29f,5,false);CHECK(r.factor[Motor]==0);
    r.advance(p,.30f,1,false);CHECK(r.stages[Motor]==3);
    r.advance(p,.29f,0,false);
    r.advance(p,.31f,1.5f,false);CHECK(r.factor[Motor]==0);
    r.advance(p,.31f,.5f,false);CHECK(r.stages[Motor]==2 && r.factor[Motor]>0 && r.disabledTime==0);
    r.advance(p,.08f,0,false);r.advance(p,1,1,false);CHECK(r.factor[Motor]==0);
    r.advance(p,1,1,false);CHECK(r.factor[Motor]==1);
    p.restartHealth=0;p.restartDelay=0;
    r.advance(p,.07f,0,false);r.advance(p,.15f,0,false);CHECK(r.stages[Motor]==2);
    CHECK(trackLevel(0,0,.06f)==0 && trackLevel(0.01f,0,.06f)==0);
    CHECK(trackLevel(3,4,.06f)==trackLevel(-3,-4,.06f));
    CHECK(trackLevel(20,0,.06f)==1 && trackLevel(3,4,.06f)>.29f);
    // ---- Critical hits (parts). Every draw is fixed, so nothing here depends on luck.
    auto yes=[]{return 0.f;}; auto no=[]{return .99f;};
    auto any=[](const Part&){return true;}; auto none=[](const Part&){return false;};
    {
        Profile q;
        CHECK(!q.addPart("") && !q.addPart("Engine") && q.part==-1);
        CHECK(q.addPart("Canon") && q.part==0);
        q.parts[0].hitDamage=100;q.parts[0].hitChance=.2f;q.parts[0].weapons.push_back("Barrel");
        CHECK(q.addPart("Moteur") && q.part==1);
        q.parts[1].hitDamage=50;q.parts[1].hitChance=.5f;q.parts[1].systems=1u<<Motor;q.parts[1].selfRepair=20;
        CHECK(q.source("Engine")==Motor && q.source("canon")==Count && q.source("moteur")==Count+1 && q.source("x")==-1);
        Runtime v;v.advance(q,1,0,false);
        CHECK(!v.hit(q,99,false,0,[](const Part& a){return a.name=="Canon";},yes));   // below the least damage
        CHECK(!v.hit(q,500,false,0,any,no));                                          // the draw fails
        CHECK(!v.hit(q,500,false,0,none,yes));                                        // struck elsewhere
        CHECK(!v.hit(q,500,true,0,any,yes));                                          // explosions ignored by default
        CHECK(v.hit(q,100,false,0,any,yes)==3 && v.anyBroken());
        CHECK(!v.hit(q,100,false,0,any,yes));                                         // already out of order
        v.advance(q,1,0,false);
        CHECK(v.factor[Motor]==0 && v.stages[Motor]==3 && v.factor[Rotation]==1 && v.steady(q,Motor)==0);
        // The engine comes back alone, the gun waits for a repair.
        v.advance(q,1,19.9f,false);CHECK(v.broken()==3);
        v.advance(q,1,.2f,false);CHECK(v.broken()==1 && v.factor[Motor]==1 && v.steady(q,Motor)==1);
        v.advance(q,1,1000,true);CHECK(v.broken()==1);
        CHECK(v.mend(q,.1f) && v.broken()==1);
        CHECK(v.mend(q,.1f) && !v.anyBroken() && !v.mend(q,.1f));
        // Switches.
        q.hits=false;CHECK(!v.hit(q,500,false,0,any,yes));q.hits=true;
        q.selfRepair=false;CHECK(v.hit(q,500,false,0,any,yes)==3);
        v.advance(q,1,1000,false);CHECK(v.broken()==3);
        CHECK(v.mend(q,1) && !v.anyBroken());
        q.parts[0].splash=true;CHECK(v.hit(q,500,true,0,none,yes)==1);
        CHECK(!v.hit(q,0,false,0,any,yes) && !v.hit(q,-5,false,0,any,yes) && !v.hit(q,NAN,false,0,any,yes));
        // A file run twice starts the part again instead of adding to it.
        CHECK(q.addPart("canon") && q.part==0 && q.parts.size()==2 && q.parts[0].weapons.empty() && !q.parts[0].splash);
        for (int i=2;i<MaxParts;++i) CHECK(q.addPart("p"+std::to_string(i)));
        CHECK(!q.addPart("one too many") && q.parts.size()==MaxParts && q.part==-1);
    }
    {   // Total damage within a short time.
        Profile q;q.addPart("Tourelle");
        Part& a=q.parts[0];a.burstDamage=300;a.burstTime=3;a.burstChance=.5f;a.systems=1u<<Rotation;
        Runtime v;
        CHECK(!v.hit(q,100,false,0,any,yes) && !v.hit(q,100,false,2,any,yes));
        CHECK(!v.hit(q,100,false,3.5,any,yes));              // the first one is too old
        CHECK(v.hit(q,100,false,4,any,yes)==1);              // 2, 3.5 and 4 s
        v.mend(q,1);
        CHECK(!v.hit(q,299,false,10,any,yes) && !v.hit(q,1,false,10,any,no));   // one draw for the burst
        CHECK(!v.hit(q,299,false,10,any,yes));               // then the count starts again
        CHECK(v.hit(q,1,false,10,any,yes)==1);
        v.mend(q,1);q.bursts=false;CHECK(!v.hit(q,1000,false,20,any,yes));q.bursts=true;
        a.burstDamage=1.e9f;a.burstTime=MaxBurstSeconds;
        for (int t=0;t<100000;++t) v.hit(q,1,false,t/30.,any,yes);
        CHECK(v.parts[0].recent.size()<=MaxBurstSeconds*30+1);
    }
    {   // A hit stops an engine whose health is below the restart health: the repair restarts it.
        Profile q;q.rules[Motor].active=true;q.restartHealth=.5f;q.restartDelay=2;
        q.addPart("Moteur");q.parts[0].hitChance=1;q.parts[0].systems=1u<<Motor;q.parts[0].selfRepair=5;
        Runtime v;v.advance(q,.3f,0,false);CHECK(v.stages[Motor]==2 && v.factor[Motor]>0);
        v.hit(q,1,false,0,any,yes);v.advance(q,.3f,0,false);CHECK(v.stages[Motor]==3);
        v.advance(q,.3f,5,false);CHECK(!v.anyBroken());
        v.advance(q,.3f,1,false);CHECK(v.stages[Motor]==2 && v.factor[Motor]>0);
        // Stopped by health, the restart health still applies.
        v.advance(q,.05f,0,false);v.advance(q,.3f,10,false);CHECK(v.stages[Motor]==3);
        v.advance(q,.5f,2,false);CHECK(v.stages[Motor]==1 || v.stages[Motor]==2);
        // Health stages off: only the parts count.
        q.staged=false;v.advance(q,.05f,0,false);v.advance(q,.05f,2,false);
        CHECK(v.factor[Motor]==1 && v.stages[Motor]==0);
    }
    {   // The clients rebuild the same state.
        Profile q;q.rules[Motor].active=q.rules[Rotation].active=true;q.addPart("Canon");q.parts[0].hitChance=1;
        Runtime v;v.hit(q,1,false,0,any,yes);v.advance(q,.5f,0,false);
        Runtime c;c.restore(q,v.capture());
        CHECK(c.broken()==1 && c.stages[Motor]==v.stages[Motor] && c.factor[Motor]==v.factor[Motor] && c.factor[Rotation]==v.factor[Rotation]);
        CHECK(c.capture().same(v.capture()));
        Runtime fresh;CHECK(fresh.capture().neutral());
    }
    CHECK(rampUp(0,0,0)==1 && rampUp(0,1,0)==0 && rampUp(1,1,0)==1 && rampUp(.5f,0,2)==.25f && rampUp(2,1,2)==.5f && rampUp(9,1,2)==1);
    CHECK(alertRank("OnDisabled")>alertRank("OnCritical") && alertRank("CriticalLoop")==-1);
    // Alerts: a repair only says that a function is back, or that nothing is damaged any more.
    {
        const auto says=[](int previous,int next) { const char* e=alertEvent(previous,next);return std::string(e?e:""); };
        CHECK(says(0,1)=="OnDamaged" && says(0,3)=="OnDisabled" && says(1,2)=="OnCritical");
        CHECK(says(3,2)=="OnRecovered" && says(3,1)=="OnRecovered" && says(1,0)=="OnRecovered" && says(3,0)=="OnRecovered");
        CHECK(says(2,1).empty() && says(2,2).empty());
    }
    {   // the cabin ambience leaves with the engine and comes back with it
        float level=1;
        level=cabinLevel(level,0,.5f);
        CHECK(level>.6f && level<.7f);
        for (int tick=0;tick<60;++tick) level=cabinLevel(level,0,1/30.f);
        CHECK(level==0);
        for (int tick=0;tick<15;++tick) level=cabinLevel(level,1,1/30.f);
        CHECK(level>.45f && level<.55f);
        for (int tick=0;tick<30;++tick) level=cabinLevel(level,1,1/30.f);
        CHECK(level==1);
        CHECK(cabinLevel(1,.2f,10)==.2f);                  // stops at the chosen level
        CHECK(cabinLevel(.2f,.2f,1)==.2f);
        CHECK(cabinLevel(.5f,0,0)==.5f);
        CHECK(Profile().cabinSound==0);
    }
    {   // one system may hold several children: a gun and the camera that aims with it
        Profile q;
        CHECK(!q.addTarget("Gun"));                         // no addDamageSystem line before it
        CHECK(!q.select("Unknown") && q.selected.empty());
        CHECK(q.select("Elevation") && q.rules[Elevation].active);
        CHECK(q.rules[Elevation].aims("anything"));         // no target: the whole vehicle
        CHECK(q.addTarget("Gun") && q.addTarget("Sight") && q.addTarget("gun"));
        CHECK(q.rules[Elevation].targets.size()==2);
        CHECK(q.rules[Elevation].aims("GUN") && q.rules[Elevation].aims("sight") && !q.rules[Elevation].aims("Cupola"));
        CHECK(q.rules[Rotation].targets.empty());
        CHECK(q.select("Elevation") && q.addTarget("Gun"));   // a file run twice starts the list again
        CHECK(q.rules[Elevation].targets.size()==1 && !q.rules[Elevation].aims("Sight"));
    }
    {   // the restart delay is the time a driver spends on the starter
        Profile q;q.rules[Motor].active=true;q.restartHealth=.3f;q.restartDelay=2;
        Runtime v;
        const auto tick=[&](float ratio,float dt,bool manned) { v.advance(q,ratio,dt,false,manned); };
        tick(.05f,0,true);CHECK(v.stages[Motor]==3 && !v.ready && !v.cranking && v.steady(q,Motor)==0);
        tick(.2f,1,true);CHECK(!v.ready && !v.cranking && v.disabledTime>0);      // still below the restart health
        // Repaired while empty: nothing turns, however long, and the bots may come back to it.
        tick(.5f,60,false);tick(.5f,60,false);
        CHECK(v.stages[Motor]==3 && v.factor[Motor]==0 && v.ready && !v.cranking);
        CHECK(v.steady(q,Motor)>0 && v.disabledTime==0);
        // A driver: the starter runs for the whole delay.
        tick(.5f,1,true);CHECK(v.cranking && v.stages[Motor]==3 && v.factor[Motor]==0 && v.disabledTime==0);
        State wire=v.capture();CHECK(wire.cranking);
        Runtime c;c.restore(q,wire);CHECK(c.cranking && c.stages[Motor]==3);
        tick(.5f,.5f,false);CHECK(!v.cranking && v.ready);                         // gone: starts again from zero
        tick(.5f,1.5f,true);CHECK(v.cranking && v.stages[Motor]==3);
        tick(.1f,0,true);CHECK(!v.cranking && !v.ready && v.stages[Motor]==3);      // a blow puts it out again
        tick(.5f,1.5f,true);CHECK(v.cranking);
        tick(.5f,.5f,true);CHECK(!v.cranking && !v.ready && v.stages[Motor]!=3 && v.factor[Motor]>0);
        c.restore(q,v.capture());CHECK(!c.cranking);
        // Without a delay nothing waits for anybody.
        q.restartDelay=0;
        tick(.05f,0,false);CHECK(v.stages[Motor]==3);
        tick(.5f,.1f,false);CHECK(v.stages[Motor]!=3 && !v.ready && !v.cranking);
        // Stopped by a part: the same starter.
        q.restartDelay=2;q.addPart("Moteur");q.parts[0].hitChance=1;q.parts[0].systems=1u<<Motor;q.parts[0].selfRepair=5;
        v.hit(q,1,false,0,any,yes);tick(1,0,true);CHECK(v.stages[Motor]==3 && !v.cranking);
        tick(1,5,false);CHECK(!v.anyBroken() && v.ready && v.steady(q,Motor)==1);
        tick(1,1,true);CHECK(v.cranking);
        tick(1,1,true);CHECK(v.stages[Motor]==0 && v.factor[Motor]==1);
    }
    CHECK(alertRank("OnRestarting")==-1);               // the starter never takes the crew's alert voice
    {   // damageSound: a lone volume, or outside, volume, loop and the two distances
        SoundNumbers s;
        CHECK(parseSound({"0.6"},false,s) && !s.outside && !s.loop && s.volume==.6f && s.half==0);
        CHECK(parseSound({"1"},true,s) && s.outside && !s.loop && s.volume==1);       // the starter is heard outside
        CHECK(parseSound({"0","0.5","1"},false,s) && !s.outside && s.loop && s.volume==.5f);
        CHECK(parseSound({"1","0.8","1","12/25"},false,s) && s.outside && s.loop && s.least==12 && s.half==25);
        CHECK(parseSound({"1","0.8","0"},true,s) && s.outside && !s.loop && s.least==0 && s.half==0);
        CHECK(parseSound({"0","1","0"},true,s) && !s.outside);                        // a starter for the crew alone
        CHECK(parseSound({"0","1","0","12/25"},false,s) && !s.outside);               // unused, not an error
        s=SoundNumbers();s.volume=.3f;
        CHECK(!parseSound({},false,s) && !parseSound({"0","1"},false,s) && !parseSound({"0","1","0","1/2","3"},false,s));
        CHECK(!parseSound({"2","1","0"},false,s) && !parseSound({"1","1.5","0"},false,s) && !parseSound({"1","1","0.5"},false,s));
        CHECK(!parseSound({"1","x","0"},false,s) && !parseSound({"1","0.5x","0"},false,s) && !parseSound({"-0.1"},false,s));
        CHECK(!parseSound({"1","1","1","12"},false,s) && !parseSound({"1","1","1","25/12"},false,s));
        CHECK(!parseSound({"1","1","1","12/12"},false,s) && !parseSound({"1","1","1","0/5"},false,s) && !parseSound({"1","1","1","5/10/20"},false,s));
        CHECK(s.volume==.3f);                                                         // a refused line changes nothing
        const auto channels=[](const std::string& head) { return clipChannels(reinterpret_cast<const unsigned char*>(head.data()),head.size()); };
        const std::string wav=std::string("RIFF\0\0\0\0WAVE",12),fmt=std::string("fmt \x10\0\0\0\x01\0",10);
        CHECK(channels(wav+fmt+std::string("\x01\0",2))==1 && channels(wav+fmt+std::string("\x02\0",2))==2);
        CHECK(channels(wav+std::string("LIST\x02\0\0\0ab",10)+fmt+std::string("\x02\0",2))==2);
        const std::string ogg="OggS"+std::string(24,'\0')+"\x01vorbis"+std::string(4,'\0');
        CHECK(channels(ogg+"\x01")==1 && channels(ogg+"\x02")==2);
        CHECK(channels("")==0 && channels(ogg)==0 && channels(wav+fmt)==0 && channels("fmt ........")==0);
    }
    {   // a looping alert lasts exactly as long as its stage
        Profile q;q.rules[Motor].active=q.rules[Rotation].active=true;q.addPart("Gun");
        const auto add=[&](int source,const char* event,bool outside,bool loop) {
            Alert a={source,event,"f",1,nullptr};a.outside=outside;a.loop=loop;q.alerts.push_back(a); };
        add(Motor,"OnDamaged",false,true);add(Rotation,"OnDamaged",false,true);add(Motor,"OnDisabled",false,true);
        add(Count,"OnDisabled",false,true);add(Motor,"OnDisabled",true,true);add(Motor,"OnCritical",false,false);
        add(Motor,"OnRecovered",false,true);add(Motor,"FailureAttempt",false,true);
        CHECK(alertStage("OnDamaged")==1 && alertStage("OnCritical")==2 && alertStage("OnDisabled")==3);
        CHECK(alertStage("OnRecovered")==0 && alertStage("FailureAttempt")==0 && alertStage(StarterEvent)==0);
        CHECK(sustained(q.alerts[0]) && !sustained(q.alerts[5]) && !sustained(q.alerts[6]) && !sustained(q.alerts[7]));
        Runtime v;CHECK(!v.cabinLoop(q) && !v.lasts(q.alerts[3]));                    // before the first update: no part yet
        v.parts.resize(1);
        v.stages[Motor]=1;CHECK(v.cabinLoop(q)==&q.alerts[0] && v.lasts(q.alerts[0]) && !v.lasts(q.alerts[2]));
        v.stages[Rotation]=1;CHECK(v.cabinLoop(q)==&q.alerts[0]);                     // a tie: the first line, always
        v.stages[Motor]=2;CHECK(v.cabinLoop(q)==&q.alerts[1]);                        // no loop for that stage of the engine
        v.stages[Motor]=3;CHECK(v.cabinLoop(q)==&q.alerts[2] && v.lasts(q.alerts[4]));// the cabin loop, never the outside one
        v.cranking=true;CHECK(v.cabinLoop(q)==&q.alerts[1] && !v.lasts(q.alerts[4])); // the starter takes over
        v.parts[0].broken=true;CHECK(v.cabinLoop(q)==&q.alerts[3]);
        v.parts[0].broken=false;v.cranking=false;v.stages[Motor]=v.stages[Rotation]=0;CHECK(!v.cabinLoop(q));
    }
    {   // A jammed turret leaves the steered wheels of an APC alone: a system that names children stops only those.
        Profile q;q.select("Rotation");q.addTarget("Turret");
        q.addPart("Ring");q.parts[0].hitChance=1;q.parts[0].systems=(1u<<Rotation)|(1u<<Motor);
        Runtime v;v.hit(q,1,false,0,any,yes);v.advance(q,1,0,false);
        CHECK(v.stages[Rotation]==3 && v.output(q,Rotation,"turret",0)==0);
        CHECK(v.output(q,Rotation,"Wheel_LF",0)==1);
        CHECK(v.output(q,Motor,"Engine",0)==0);              // no addDamageSystem line names anything: the whole vehicle
        CHECK(v.steady(q,Rotation)==0);                      // still a loss for the bots
    }
    {   // What a bot that looks for work is told.
        Profile q;q.select("Engine");q.addPart("Gun");q.addPart("Tracks");q.parts[0].selfRepair=15;
        Runtime v;v.advance(q,1,0,false);CHECK(v.condition(q)==1);
        v.advance(q,.05f,0,false);CHECK(v.stages[Motor]==3 && v.condition(q)==1);   // he reads the health himself
        v.advance(q,1,0,false);
        v.parts[0].broken=true;CHECK(v.condition(q)==1);                            // it is back before he is there
        q.selfRepair=false;CHECK(v.condition(q)==.5f);q.selfRepair=true;            // enablePartSelfRepair 0
        q.parts[0].selfRepair=60;CHECK(v.condition(q)==.5f);
        q.parts[0].selfRepair=15;v.parts[1].broken=true;CHECK(v.condition(q)==.5f);
        v.mend(q,.2f);CHECK(!v.anyBroken() && v.condition(q)==1);
        // Independent: a system keeps its wear when the health is back.
        q.independent=true;v.hp[Motor]=.3f;CHECK(std::fabs(v.condition(q)-.3f)<1.e-6f);
        v.parts[1].broken=true;CHECK(std::fabs(v.condition(q)-.3f)<1.e-6f);
        v.hp[Motor]=0;CHECK(v.condition(q)>0);                                      // 0 is a wreck for a bot
        q.repair=false;v.parts[1].broken=false;CHECK(v.condition(q)==1);            // nothing a wrench can do
    }
    {   // An engine that misfires still answers its driver; one that is dead does not.
        Profile q;q.select("Engine");q.addTarget("Left");q.rules[Motor].cycle=10;q.rules[Motor].cut=9;
        Runtime v;v.advance(q,.2f,0,false);
        CHECK(v.stages[Motor]==2 && v.output(q,Motor,"Left",0)==0 && !v.stopped(q,Motor,"Left"));
        v.advance(q,.05f,0,false);
        CHECK(v.stopped(q,Motor,"Left") && !v.stopped(q,Motor,"Right") && !v.stopped(q,Transmission,"Left"));
    }
    {   // Two engines and one of them named: the other runs on, whatever parts the vehicle has.
        Profile q;q.select("Engine");q.addTarget("Left");q.addPart("Rear");q.parts[0].systems=1u<<Motor;
        Runtime v;v.advance(q,.05f,0,false);
        CHECK(v.stages[Motor]==3 && v.stalled(q,"left") && v.governs(q,"left"));
        CHECK(!v.stalled(q,"Right") && !v.governs(q,"Right"));
    }
    {   // Independent: a system still worn when the health is full can be repaired.
        Profile q;q.independent=true;q.rules[Motor].active=true;
        Runtime v;v.advance(q,1,0,false);CHECK(!v.needsRepair(q));
        v.advance(q,.05f,1,false);v.advance(q,1,1,true);     // the health came back alone, the engine did not
        CHECK(v.stages[Motor]==3 && v.needsRepair(q));
        CHECK(v.mend(q,.5f));v.advance(q,1,0,false);
        CHECK(v.stages[Motor]==1 && v.hp[Motor]>.54f && v.hp[Motor]<.56f);
        CHECK(v.mend(q,.5f));v.advance(q,1,0,false);
        CHECK(v.hp[Motor]==1 && !v.needsRepair(q) && !v.mend(q,.1f));
    }
    {   // One repair is one repair: what fits into the health goes there, only the rest goes straight to the systems.
        Profile q;q.independent=true;q.rules[Motor].active=true;
        Runtime v;v.advance(q,1,0,false);v.advance(q,.3f,1,false);v.advance(q,.8f,1,true);
        CHECK(v.hp[Motor]>.29f && v.hp[Motor]<.31f);
        v.mend(q,.4f);v.advance(q,1,0,false);                // .2 into the health, .2 left over
        CHECK(v.hp[Motor]>.69f && v.hp[Motor]<.71f);
        q.repair=false;v.advance(q,.5f,1,false);v.advance(q,1,1,true);
        const float worn=v.hp[Motor];
        CHECK(!v.needsRepair(q) && !v.mend(q,1) && v.hp[Motor]==worn);   // functionalDamageRepair 0
    }
    if (!failures) std::puts("Functional damage OK: stages, restart, ramp, critical hits, bursts, repairs, switches, client state, cabin, targets, starter, sounds");
    return failures!=0;
}
