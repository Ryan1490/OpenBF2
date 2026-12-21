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
    State moving{};
    const unsigned run = pack(0,3,4);
    moving.advance(run | direction(0,1));
    assert(!moving.advance(run | direction(.1f,.99f)).ms);
    const auto side = moving.advance(run | direction(1,0));
    const auto reverse = moving.advance(run | direction(-1,0));
    assert(side.ms >= 50 && reverse.ms > side.ms && !reverse.stance);
    assert(moving.advance(pack(1,1,1) | direction(1,0)).stance);
    Cadence clock{};
    for (unsigned f=0; f<120; ++f) {
        const unsigned ms = clock.step(f/2, double(f)/60);
        if (f > 6 && !(f%2)) assert(ms >= 30 && ms <= 34);
        else if (f%2) assert(!ms);
    }
    assert(!clock.step(300, 3));
    for (unsigned i=1; i<=60; ++i) assert(!clock.step(300+i, 3+i/60.));
    std::puts("walk run sprint reverse posture priority direction 30-to-60 native-60 reset OK");
}
