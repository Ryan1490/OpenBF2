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
        assert(first>hit && first<.5f);
        for (int i=1;i<hz;++i) s.limit(eye,dt,free);
        assert(s.distance>5.99f);
        const auto edge=[](Point p,Point){return p.y<-.05f?.35f:1.f;};
        assert(s.limit(eye,dt,edge)<.35f);
        assert(s.limit({0,0,0},dt,free)==1.f);
        assert(s.limit({0,0,-6},dt,free)==1.f);
        assert(s.limit(eye,dt,[](Point,Point){return .01f;})<.01f);
    }
    std::puts("3P chase oblique wall edge near contact reverse and recovery 30/60/144/165 OK");
}
