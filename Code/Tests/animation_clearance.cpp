// [CHOSEN, not recovered] Ryan1490/OpenBF2#12
#include "../BF2/Game/Objects/Game/ProneClearance.h"
#include <cassert>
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
    std::puts("back front corner narrow invalid cap sweep rotation ceiling OK");
}
