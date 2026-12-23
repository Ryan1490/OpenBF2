#include "../BF2/Animation/BoneAnimation/RadioPose.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace dice::anim::radio;
int main() {
    for(int hz:{30,60,144,240}) for(unsigned i=1;i<=9;++i) {
        Gesture g{};
        // The modulation can be attached to a parent of a RandomTrigger.
        g.start(i,1,1.4f,0,.3f,.3f);
        assert(g.attack==.3f && g.release==.3f);
        assert(g.advance(.1f,false) && g.weight<.27f);
        g.start(i,1,1.4f,.45f,.3f,.3f);
        assert(g.attack==.45f);
        g.start(i,1,1.4f,0,.3f,-1);
        assert(!g.code);
        g.start(i,1,1.4f,.2f,.3f);
        int n=0; float last=0;
        while(g.advance(1.f/hz,false)) {
            assert(g.code==i && g.variant==1 && g.weight<=1);
            assert(std::fabs(last-g.weight)<.26f);
            last=g.weight; ++n; assert(n<2*hz);
        }
        assert(!g.code && last<.045f && n>=int(1.4f*hz)-1);
        g.start(i,0,1.4f,.2f,.3f);
        for(int j=0;j<hz/2;++j) assert(g.advance(1.f/hz,false));
        assert(g.advance(1.f/hz,true));
        for(int j=0;j<hz/4;++j) g.advance(1.f/hz,false);
        assert(!g.code);
    }
    std::puts("5.5 single occurrence, nine inputs, interruptions, release OK");
}
