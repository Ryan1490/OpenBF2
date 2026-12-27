// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. No assets or engine needed.
#include "../BF2/Animation/BoneAnimation/ViewPosture.h"
#include <cassert>
#include <cstdio>

int main() {
    using dice::anim::ViewPosture;
    // The hand-off is single-use, cannot consume a different rig and
    // must not bleed across camera changes, resets or real posture edges.
    ViewPosture::Entry cold;
    int body=0, gun=0;
    cold.arm(&body,1,0,0);
    if (cold.take(&gun,0) || !cold.take(&body,0) || cold.take(&body,0)) return 2;
    cold.arm(&body,1,2,2);
    if (cold.take(&body,0) || cold.take(&body,2)) return 3;
    cold.arm(&body,1,0,1);
    if (cold.take(&body,1)) return 4;
    cold.arm(&body,1,0,0);
    cold.arm(&gun,0,0,0);
    if (cold.take(&body,0) || cold.take(&gun,0)) return 5;
    cold.arm(&body,1,2,2);
    cold.forget(&body);
    if (cold.take(&body,2)) return 6;
    for (unsigned pose=0; pose<=3; ++pose) {
        for (unsigned visible=0; visible<=3; ++visible) {
            for (unsigned hidden=0; hidden<=3; ++hidden) {
                unsigned next=hidden;
                const bool changed=ViewPosture::adopt(visible,pose,next);
                if (visible!=pose || pose>=3 || hidden>=3 || (pose!=2 && hidden!=2)) {
                    assert(!changed && next==hidden);
                } else {
                    assert(next==pose && changed==(pose!=hidden));
                    assert(!ViewPosture::adopt(visible,pose,next));
                }
            }
        }
    }
    // A real stance change while switching still belongs to the native setter.
    unsigned next=0;
    assert(!ViewPosture::adopt(0,2,next) && next==0);
    next=2;
    assert(!ViewPosture::adopt(2,1,next) && next==2);
    // In both directions each real change triggers exactly once per active rig.
    for (int first=0; first!=2; ++first) {
        unsigned body[2]{}, item[2]{};
        unsigned changes=0,active=first;
        for (unsigned step=0;step<40;++step) {
            const unsigned pose=step%2==0?2u:0u;
            assert(body[active]!=pose && item[active]!=pose);
            ++changes;
            body[active]=item[active]=pose;
            for (int n=0;n<3;++n) {
                const auto other=1-active;
                ViewPosture::adopt(body[active],pose,body[other]);
                ViewPosture::adopt(body[active],pose,item[other]);
                assert(body[other]==pose && item[other]==pose);
                active=other;
            }
        }
        assert(changes==40);
    }
    std::puts("OK view posture: 64 combinations, 240 camera switches, genuine changes retained");
}
