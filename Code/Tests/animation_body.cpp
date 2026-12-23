// [CHOSEN, not recovered] Ryan1490/OpenBF2#19
#include "../BF2/Geom/HybridBody.h"
#include <cassert>
#include <array>
#include <cstdio>

int main() {
    using namespace dice::hfe::hybrid;
    struct Part { int partId; };
    const std::array<Part,5> parts={{{2},{9},{13},{47},{34}}};
    unsigned char v[52]{};
    auto test=[&](unsigned a,unsigned b,float weight) {
        v[28]=(unsigned char)a; v[29]=(unsigned char)b;
        std::memcpy(v+24,&weight,4);
        return corner(v,parts);
    };
    assert(test(0,1,.5f)==1 && test(2,1,.9f)==1);
    assert(test(3,4,.7f)==0 && test(2,3,.6f)==0 && test(2,4,1)==1);
    assert(test(2,9,1)==-1 && test(8,3,0)==-1 && test(1,2,NAN)==-1);
    assert(!format(v,7) && !format(nullptr,7));
    assert(!range(~0u,2,10) && !range(1,~0u,10) && range(2,8,10));
    locomotion::State graph{};
    auto drive=[&](unsigned index,float speed) {
        return graph.advance(locomotion::pack(0,index,speed)|locomotion::direction(0,1));
    };
    drive(4,0);
    assert(select(0,graph.gait,{0,1,0}).gait==0);
    drive(3,.19f); assert(graph.gait==locomotion::Idle);
    assert(drive(3,.23f).ms==130 && graph.gait==locomotion::Run);
    drive(3,.16f); assert(graph.gait==locomotion::Run);
    drive(2,3.f); assert(graph.gait==locomotion::Walk);
    drive(4,5.f); assert(graph.gait==locomotion::Sprint);
    assert(drive(4,0).ms==150 && graph.gait==locomotion::Idle);
    for (unsigned pose=0;pose<3;++pose) {
        auto walk=select(pose,locomotion::Walk,{-1,-1,1});
        assert(walk.primary==1 && walk.secondary==3 && walk.side==.5f);
        assert(walk.gait==(pose==0 ? 1 : pose==1 ? 5 : 7));
    }
    assert(select(0,locomotion::Run,{1,0,3}).gait==2);
    assert(select(0,locomotion::Sprint,{1,0,5}).gait==3);
    assert(select(0,locomotion::Walk,{.01f,1,1}).side==0);
    assert(clearance(1,0,0,0)==0);
    assert(std::fabs(clearance(0,0,0,0)-.37f)<.001f);
    assert(std::fabs(clearance(.1f,0,0,.2f)-.47f)<.001f);
    assert(clearance(0,-.8f,-.5f,-.4f)==0);
    for (int fps : {30,60,144}) {
        float last=0;
        for (int i=0;i<fps;++i) {
            float t=fade(float(i)/fps,.18f);
            assert(t>=last && t<=1);
            last=t;
        }
        assert(last==1);
    }
    std::puts("OK animation_body: mask, bounds, locomotion, transitions 30/60/144");
}
