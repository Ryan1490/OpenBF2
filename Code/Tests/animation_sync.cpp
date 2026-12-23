// [TEMP] #11. Two asymmetric contacts, the loop seam and authored backward offsets.
#include "../BF2/Animation/BoneAnimation/FootMarkers.h"
#include <cassert>
#include <cstdio>
using namespace dice::anim::feet;
int main() {
    Table tab{};
    int walk, extra;
    assert(tab.line("Walk 0 850 420") && tab.line("Walk 1 400 920"));
    assert(!tab.line("Walk 1 400 920"));
    assert(!tab.line("Run 1 0 999"));
    assert(!tab.line("Run 4 0 500") && !tab.line("Run 2 0 500 junk"));
    tab.bind(&walk,"walk");
    tab.bind(&extra,"other");
    assert(tab.sample(&extra,1,.75f,.5f)==.25f);
    assert(tab.sample(&walk,2,.75f,.5f)==.25f);
    assert(std::fabs(tab.sample(&walk,1,0,.5f)-.400f)<.00001f);
    assert(std::fabs(tab.sample(&walk,0,.5f,0)-.420f)<.00001f);
    assert(std::fabs(tab.sample(&walk,0,0,0)-.850f)<.00001f);
    for (unsigned i=1;i<=2000;++i) {
        float t=i/2000.f;
        float d=locomotion::stride::wrap(tab.sample(&walk,0,t,0)-tab.sample(&walk,0,t-.0005f,0));
        assert(d>0 && d<.001f);
    }
    tab.unbind(&walk);
    assert(tab.sample(&walk,0,.25f,0)==.25f);
    std::puts("4.4 asymmetric contacts, seam, fallback, unbind OK");
}
