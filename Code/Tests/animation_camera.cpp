// [CHOSEN, not recovered] Ryan1490/OpenBF2#12
#include "../BF2/Game/Objects/Base/ChaseClearance.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main() {
    using namespace chaseclear;
    for (int hz : {30,60,144,165}) {
        State s{};
        int calls=0;
        const auto free=[](Point,Point){return 1.f;};
        const auto wall=[&](Point p,Point d){
            ++calls;
            return (1.f-p.z-.5f*p.x)/(d.z+.5f*d.x);
        };
        const Point eye={0,0,6};
        const float dt=1.f/hz;
        assert(s.limit(eye,dt,free)==1.f);
        float hit=s.limit(eye,dt,wall);
        assert(hit*6<.87f && hit*6>.6f && calls==5);
        float first=s.limit(eye,dt,free);
        assert(first==hit);
        // Brief gaps between posts must not pump the camera in and out.
        for (int i=0;i<hz;++i) {
            if (i%(hz/10)==0) assert(s.limit(eye,dt,wall)==hit);
            else assert(s.limit(eye,dt,free)==hit);
        }
        assert(s.limit(eye,0,free)==hit);
        for (int i=0;i<hz/3;++i) s.limit(eye,dt,free);
        assert(s.distance>2.f && s.distance<5.9f);
        for (int i=1;i<hz;++i) s.limit(eye,dt,free);
        assert(s.distance>5.99f);
        const auto edge=[](Point p,Point){return p.y<-.05f?.35f:1.f;};
        assert(s.limit(eye,dt,edge)<.35f);
        assert(s.limit({0,0,0},dt,free)==1.f);
        assert(s.limit({0,0,-6},dt,free)==1.f);
        assert(s.limit(eye,dt,[](Point,Point){return .01f;})<.01f);
        const auto rail=[](Point p,Point){return p.y<-.4f?.38f:1.f;};
        State foot{};
        assert(foot.limit(eye,dt,rail)==1);
        assert(foot.limit(eye,dt,rail,true)<.38f);
        assert(foot.limit(eye,.4f,free,true)==1);
        // Native distance remains responsive unless actually constrained.
        State driver{};
        const auto corner=[](Point p,Point){return p.y>.1f && p.x>.2f?.5f:1.f;};
        assert(driver.limit(eye,dt,corner)==1);
        assert(driver.limit({0,0,12},dt,free,false,true)==1);
        assert(driver.limit(eye,dt,corner,false,true)<.48f);
        const auto closer=[](Point,Point){return .20f;};
        assert(driver.limit(eye,dt,closer,false,true)<.18f);
        assert(driver.limit({0,0,.7f},dt,free,false,true)==1.f);
        assert(driver.limit({0,0,-12},dt,free,false,true)==1.f);
        assert(driver.limit({0,0,-12},dt,corner,false,true)<.5f);
        for (int i=0;i<hz;++i) driver.limit({0,0,-12},dt,free,false,true);
        assert(driver.distance>11.99f);
    }
    std::puts("3P chase wall rail gaps prone vehicle corners reverse and recovery 30/60/144/165 OK");
}
