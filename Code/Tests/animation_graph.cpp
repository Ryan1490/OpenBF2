// [CHOSEN, not recovered] Ryan1490/OpenBF2#11
#include "../BF2/Geom/LocomotionGraph.h"
#include <cassert>
#include <cstdio>
using namespace locomotion;
int main()
{
    State s{};
    assert(!s.advance(pack(0,3,0)).ms);
    assert(s.advance(pack(0,2,1)).ms && s.gait == Walk);
    assert(s.advance(pack(0,3,4)).ms && s.gait == Run);
    assert(s.advance(pack(0,4,6)).ms && s.gait == Sprint);
    assert(s.advance(pack(0,3,4)).ms && s.gait == Run);
    assert(s.advance(pack(1,1,1)).stance && s.gait == Walk);
    assert(s.advance(pack(2,0,0)).stance && s.gait == Idle);
    assert(!s.advance(pack(2,0,.15f)).ms);
    assert(!s.advance(pack(3,5,2)).ms && !s.ready);
    assert(!s.advance(pack(0,4,6)).ms);
    std::puts("walk run sprint reverse posture priority hysteresis reset OK");
}
