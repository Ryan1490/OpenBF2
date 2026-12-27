// [CHOSEN, not recovered] Ryan1490/OpenBF2#12
#include "../BF2/Game/Objects/Game/ProneClearance.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace prone;
int main()
{
    const Body body{.65f,.95f,.20f};
    const auto pass=[](Offset){return true;};
    const Wall back[]={{0,1,.95f}};
    const Wall front[]={{0,-1,.70f}};
    const Wall corner[]={{0,1,.95f},{1,0,.1f}};
    const Wall narrow[]={{0,1,.95f},{0,-1,.70f}};
    const Wall bad[]={{0,0,0}};
    const Offset forward{0,1};
    const auto a=search(body,forward,back,1,.3f,pass);
    assert(a.ok && std::fabs(a.move.z-.20f)<1e-5f);
    const auto b=search(body,forward,front,1,.3f,pass);
    assert(b.ok && std::fabs(b.move.z+.15f)<1e-5f);
    const auto c=search(body,forward,corner,2,.3f,pass);
    assert(c.ok && std::fabs(c.move.x-.10f)<1e-5f && std::fabs(c.move.z-.20f)<1e-5f);
    assert(!search(body,forward,narrow,2,.5f,pass).ok);
    assert(!search(body,forward,bad,1,.5f,pass).ok);
    assert(!search(body,forward,back,1,.1f,pass).ok);
    assert(!search(body,forward,back,1,.3f,[](Offset){return false;}).ok);
    const auto turned=search(body,{1,0},back,1,.3f,pass);
    assert(turned.ok && turned.move.x==0 && turned.move.z==0);
    assert(!search(body,forward,nullptr,0,.3f,[](Offset){return false;}).ok);
    const auto lose=[](Offset){return false;};
    assert(!enabled(false,true,false) && !enabled(true,false,false) && !enabled(true,true,true));
    assert(enabled(true,true,false));
    const Wall side[]={{1,0,.4f}};
    const auto arc=turn(body,0.f,180.f,side,1,.85f,pass);
    assert(arc.ok && arc.move.x>.74f);
    assert(!turn(body,0.f,180.f,side,1,.5f,pass).ok);
    assert(!turn(body,0.f,90.f,side,1,.85f,lose).ok);
    assert(turn(body,359.f,1.f,side,1,.1f,pass).ok);
    // Real sampling path against the same plane from either side of the
    // network authority gate. The fake world has a floor and a north wall.
    unsigned queries=0;
    auto world=[&](Point a,Point d,Hit& h) {
        ++queries;
        if (d.y<0) { h={{a.x,0,a.z},{0,1,0}}; return true; }
        if (d.z<0 && a.z>=-.48f && a.z+d.z<=-.48f) {
            h={{a.x,a.y,-.48f},{0,0,1}}; return true;
        }
        return false;
    };
    const auto enter=resolve(body,0,0,true,world);
    assert(enter.ok && enter.move.z>.66f && enter.move.z<.71f);
    const auto blocked=resolve(body,90,0,false,world);
    assert(!blocked.ok);
    const auto voidFloor=[](Point,Point,Hit&){return false;};
    assert(!resolve(body,0,0,true,voidFloor).ok);
    assert(queries<150);
    // At an oblique angle the two outside rays must end on the rounded
    // capsule, or the sweep rejects even a valid small wall correction.
    const auto pivot=resolve(body,74,70,false,world);
    assert(pivot.ok && pivot.move.z>.06f && pivot.move.z<.07f);
    const Body soldier{.53f,.83f,.40f};
    assert(resolve(soldier,90,90,true,world).ok);
    const auto oblique=resolve(soldier,86,82,false,world);
    assert(oblique.ok && oblique.move.z>.05f && oblique.move.z<.06f);
    assert(!resolve(soldier,90,0,false,world).ok);
    // On a blocked fast turn, retain only a swept subset of the arc.
    float permitted=0;
    const auto part=resolve(soldier,90,0,false,world,&permitted,.04f);
    if (!part.ok || permitted>=90 || permitted<=0 || part.move.z>.0401f ||
        !resolve(soldier,90,permitted,false,world).ok) return 2;
    // A solid low kerb is not a full wall. Air under a rail, a wall
    // directly behind the kerb or a gap under the pelvis are not safe.
    for (int kind=0;kind<5;++kind) {
        const auto ledge=[&](Point a,Point d,Hit& h) {
            const bool curb=a.z>=.38f;
            const float top=kind==1?.40f:.26f;
            if (d.y<0) {
                if (kind==4) return false;
                h={{a.x,curb?top:0,a.z},{0,1,0}};
                return h.point.y<=a.y && h.point.y>=a.y+d.y;
            }
            if (d.z<=0) return false;
            const bool face=a.y<=top && (kind!=2 || a.y>.19f);
            const float plane=face?.38f:.53f;
            if ((!face && kind!=3) || a.z>plane || a.z+d.z<plane) return false;
            h={{a.x+(plane-a.z)*d.x/d.z,a.y,plane},{0,0,-1}};
            return true;
        };
        auto r=resolve(soldier,0,0,false,ledge);
        if (r.ok!=(kind==0) || (r.ok && r.move.z!=0)) {
            std::printf("kerb %d incorrect\n",kind);
            return 3;
        }
    }
    for (int hz : {30,60,144,165}) {
        Offset remaining{.48f,.36f};
        int i=0;
        while (++i<hz) {
            const auto step=advance(remaining,1.f/hz);
            assert(step.x*step.x+step.z*step.z<=.0073f);
            remaining.x-=step.x; remaining.z-=step.z;
            if (remaining.x==0 && remaining.z==0) break;
        }
        assert(i<hz && float(i)/hz<.41f);
    }
    std::puts("back front corner narrow invalid cap sweep rotation ceiling authority arc wrap rays OK");
}
