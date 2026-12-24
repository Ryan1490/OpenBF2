// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. What the server tells each player about a damaged vehicle.
#include "../BF2/Game/Objects/GameLogicComp/FunctionalDamage.h"
#include <cstdio>
using namespace dice::hfe::world::functional;
static int failures=0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n",__LINE__,#x);++failures; } } while(0)
static Alert alert(int source,const char* event,bool outside) { Alert a={source,event,"f",1,nullptr};a.outside=outside;return a; }
int main() {
    // A tank: the starter is heard outside, the turret and the gun only tell their crew.
    Profile p;
    p.select("Engine");p.select("Rotation");p.addTarget("Turret");p.addPart("Gun");p.engineSound=true;
    p.alerts.push_back(alert(Motor,StarterEvent,true));
    p.alerts.push_back(alert(Rotation,"OnDisabled",false));
    p.alerts.push_back(alert(Count,"OnDisabled",false));
    {   // who is concerned
        CHECK(audience(true,1.e9f,300,Nobody)==Crew);
        CHECK(audience(false,299.f*299.f,300,Nobody)==Near && audience(false,301.f*301.f,300,Nobody)==Nobody);
        CHECK(audience(false,320.f*320.f,300,Near)==Near && audience(false,331.f*331.f,300,Near)==Nobody);   // no back and forth on the border
        CHECK(audience(false,1,0,Nobody)==Nobody && audience(true,1,0,Nobody)==Crew);                        // range 0: the crew alone
        CHECK(audience(false,NAN,300,Near)==Nobody);
    }
    // Whoever watches a vehicle computes its motion between two messages, and sees its lights: he needs those systems
    // as they are, whatever the settings say about sounds and effects.
    const unsigned motion=(1u<<Motor)|(1u<<Transmission)|(1u<<Steering)|(1u<<Aero)|(1u<<Electric);
    {   // what shows outside
        const Outside o=outside(p);
        CHECK(o.systems==motion && o.parts==0);
        Profile q=p;q.alerts.push_back(alert(Count,"OnDisabled",true));CHECK(outside(q).parts==1);
        q.effects.push_back({Elevation,"DamagedLoop","e_smoke"});CHECK(outside(q).systems==(motion|(1u<<Elevation)));
        q.visuals=false;CHECK(outside(q).systems==motion);
        q.sounds=false;CHECK(outside(q).parts==0 && outside(q).systems==motion);
        q.engineSound=false;CHECK(outside(q).systems==motion);
    }
    Runtime v;v.advance(p,1,0,false);
    v.parts[0].broken=true;v.advance(p,.12f,0,false);v.stages[Rotation]=3;v.factor[Rotation]=0;
    State full=v.capture();full.object=123;full.model=7;full.repair=true;
    {   // the crew reads everything, somebody close only what he can see and hear
        const Outside o=outside(p);
        CHECK(seenFrom(full,Crew,o,true).same(full));
        const State near=seenFrom(full,Near,o,true);
        CHECK(near.stages[Motor]==full.stages[Motor] && near.hp[Motor]==255);
        CHECK(near.broken==0 && near.stages[Rotation]==0 && near.factor[Rotation]==255);
        {   // a dead gearbox makes no noise here, but it holds the vehicle back for whoever watches it
            State gear;gear.stages[Transmission]=3;gear.factor[Transmission]=0;gear.stages[Rotation]=3;gear.factor[Rotation]=0;
            const State seen=seenFrom(gear,Near,o,true);
            CHECK(seen.stages[Transmission]==3 && seen.factor[Transmission]==0 && seen.stages[Rotation]==0 && seen.factor[Rotation]==255);
        }
        CHECK(near.repair && !seenFrom(full,Near,o,false).repair);           // the enemy is not told that a wrench would help
        unsigned char wire[StateSize];State back;
        encode(near,wire);CHECK(decode(wire,StateSize,back) && back.same(near) && back.repair);
        // Power in eighths: a health that drifts does not send anything to those outside.
        int changes=0;State last=near;
        for (float hp=.12f;hp<.39f;hp+=.001f) {
            Runtime w;w.advance(p,hp,0,false);
            const State now=seenFrom(w.capture(),Near,o,true);
            if (!now.same(last)) { ++changes;last=now; }
        }
        CHECK(changes<=6);
    }
    const Outside o=outside(p);
    const auto near=[&](const State& s) { return seenFrom(s,Near,o,true); };
    State out;
    {   // nobody far away is told, not even that there is something to tell
        Book b;CHECK(b.tell(1,Nobody,seenFrom(full,Nobody,o,true),true,100,out)==Book::Nothing && b.told.empty());
    }
    {   // it happens next to him: he hears of it. He comes later: he finds it so
        Book b;CHECK(b.tell(1,Near,near(full),true,100,out)==Book::Now && !out.baseline && !out.cleared);
        CHECK(b.tell(2,Near,near(full),false,115,out)==Book::Now && out.baseline);
        CHECK(b.tell(1,Near,near(full),false,115,out)==Book::Nothing);
        // He climbs in: now he reads the instruments, and nothing is announced again.
        CHECK(b.tell(1,Crew,full,false,116,out)==Book::Now && out.baseline && out.same(full));
        // He climbs out again: what he no longer sees goes.
        CHECK(b.tell(1,Near,near(full),false,117,out)==Book::Now && out.baseline && out.stages[Rotation]==0);
        // He leaves: told once to forget it, then nothing more.
        CHECK(b.tell(1,Nobody,State(),false,130,out)==Book::Now && out.cleared && out.object==123 && out.model==7);
        CHECK(b.tell(1,Nobody,State(),false,145,out)==Book::Nothing && b.known(1)==Nobody && b.known(2)==Near);
        CHECK(b.tell(1,Near,near(full),false,160,out)==Book::Now && out.baseline);
    }
    {   // the crew follows a drifting health five times a second at most, a failure at once
        Book b;State s=full;s.stages[Motor]=2;s.whole=0;s.factor[Motor]=90;s.hp[Motor]=90;
        CHECK(b.tell(1,Crew,s,false,100,out)==Book::Now);
        s.hp[Motor]=89;s.factor[Motor]=89;
        CHECK(b.tell(1,Crew,s,false,103,out)==Book::Later && b.tell(1,Crew,s,false,106,out)==Book::Now && out.hp[Motor]==89);
        s.stages[Motor]=3;s.factor[Motor]=0;
        CHECK(b.tell(1,Crew,s,true,107,out)==Book::Now && !out.baseline);
    }
    {   // whole again: told once, then the vehicle is like any other
        Book b;b.tell(1,Near,near(full),true,100,out);
        CHECK(b.tell(1,Near,State(),true,200,out)==Book::Now && out.neutral() && b.told.empty());
        CHECK(b.tell(1,Near,State(),false,215,out)==Book::Nothing);
        CHECK(b.tell(1,Near,near(full),true,300,out)==Book::Now && !out.baseline);
    }
    {   // a player who comes back under the same number starts from nothing
        Book b;b.tell(1,Crew,full,true,100,out);b.told.erase(1);
        CHECK(b.tell(1,Crew,full,false,101,out)==Book::Now && out.baseline);
    }
    if (!failures) std::puts("Functional audience OK: crew, close, far, border, boarding, leaving, drift, repair, rejoin");
    return failures!=0;
}
