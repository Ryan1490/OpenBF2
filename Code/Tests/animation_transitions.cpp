// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#10.
#include "../BF2/Geom/VisualTransitions.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>
using namespace dice::hfe;
using namespace dice::hfe::geom::visual;

int main()
{
    Mat4 rig[80]{};
    for (auto& m : rig) m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1;
    rig[0].m[13] = 1;
    rig[47].m[13] = 1.8f;
    History h{};
    assert(!h.step(rig, 1, 0));
    rig[0].m[13] = 0.62f;
    rig[47].m[13] = 1.42f;
    Mat4 saved[80];
    std::memcpy(saved, rig, sizeof(rig));
    assert(h.step(rig, 2, 0.016) == Stance);
    const float y = h.shown[0].m[13];
    assert(y > 0.62f && y < 1.0f);
    assert(h.step(rig, 2, 0.020) == Stance && h.shown[0].m[13] == y);
    assert(!std::memcmp(saved, rig, sizeof(rig)));
    rig[0].m[13] = 1;
    rig[47].m[13] = 1.8f;
    assert(h.step(rig, 3, 0.032) == Stance);
    assert(h.shown[0].m[13] >= y && h.shown[0].m[13] < 1);
    assert(!h.step(rig, 4, 0.14));
    for (auto& m : rig) m.m[12] += 0.16f;
    assert(!h.step(rig, 5, 0.156));
    rig[4].m[14] = 0.31f;
    rig[2].m[0] = rig[2].m[5] = 0;
    rig[2].m[1] = 1;
    rig[2].m[4] = -1;
    assert(h.step(rig, 6, 0.172) == Gait);
    assert(h.shown[4].m[14] > 0 && h.shown[4].m[14] < 0.31f);
    auto& a = h.shown[2].m;
    assert(a[0] > 0 && a[1] > 0 && std::fabs(a[0]*a[5]-a[1]*a[4]-1) < 1e-5f);
    rig[0].m[12] += 5;
    assert(!h.step(rig, 7, 0.19));
    assert(!h.step(rig, 30, 0.4));
    for (unsigned hz : {30u, 60u, 144u}) {
        History turn{};
        for (auto& m : rig) {
            std::memset(m.m, 0, sizeof(m.m));
            m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1;
        }
        rig[4].m[12] = .25f;
        turn.step(rig, 0, 0, None, 0);
        for (unsigned f = 1; f <= hz; ++f) {
            const float a = f % 2 ? 1.2f : -1.2f;
            const float c = std::cos(a), s = std::sin(a);
            for (auto& m : rig) {
                m.m[0] = m.m[10] = c;
                m.m[2] = s; m.m[8] = -s;
            }
            rig[4].m[12] = .25f*c; rig[4].m[14] = .25f*s;
            const auto mode = turn.step(rig, f, double(f)/hz, f == 3 ? Stance : Gait,
                                        f == 1 || f == 3 ? 150 : 0);
            if (f <= 3) assert(mode == (f == 3 ? Stance : Gait));
            if (std::fabs(turn.shown[4].m[2]-s) > 1e-5f) {
                std::printf("FAIL hz=%u frame=%u shown=%f target=%f\n",hz,f,turn.shown[4].m[2],s);
                return 1;
            }
            assert(std::fabs(turn.shown[4].m[12]-.25f*c) < 1e-5f);
            assert(std::fabs(turn.shown[4].m[14]-.25f*s) < 1e-5f);
        }
        assert(turn.active == None);
    }
    std::puts("turn 30/60/144=OK stance=OK interrupt=OK gait=OK rigid=OK teleport=OK shadow=OK source=OK");
}
