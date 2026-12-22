// [CHOSEN, not recovered] Ryan1490/OpenBF2#15. Pure client policy, no game or network.
#include "../../BF2/Game/GameLogic/RadioMix.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace dice::hfe::radio_mix;
    assert(spotKey("spotted") && spotKey("heli_spotted") && spotKey("TaNk_SpOtTeD"));
    assert(!spotKey("incominggrenade") && !spotKey("spotted_help") && !spotKey("unspotted"));
    assert(!spotKey("mod_alert"));
    replaceAlias("", "Mod_Alert");
    replaceAlias("", "mod_alert");
    replaceAlias("mod_alert", "");
    assert(spotKey("mod_alert"));
    replaceAlias("Mod_Alert", "");
    assert(!spotKey("mod_alert"));
    History h;
    Source a(1, 2, 255, 1), b(1, 2, 13, 1), c(1, 3, 255, 1), changed(1, 2, 255, 2);
    assert(!h.duplicate(a, 2, 0, false));
    assert(!h.duplicate(a, 2, 0));
    assert(h.duplicate(a, 2, 500));
    assert(!h.duplicate(b, 2, 500));
    assert(!h.duplicate(c, 2, 500));
    assert(!h.duplicate(a, 3, 500));
    assert(h.duplicate(a, 2, 2999));
    assert(!h.duplicate(a, 2, 3000));
    assert(!h.duplicate(changed, 2, 3100));
    assert(!h.duplicate(a, 2, 3200));
    assert(!h.duplicate(Source(), 2, 3300));
    assert(!h.duplicate(Source(), 2, 3400));
    assert(h.duplicate(a, 2, 3450)); // a scripted call with no listener did not change team
    for (int i=0; i<512; ++i) assert(!h.duplicate(a, i, 6900));
    assert(!h.duplicate(a, 2, 6901));
    Mix levels;
    assert(levels.factor(false,0)==1 && levels.factor(true,0)==1);
    levels.repeat.set(0,100);
    assert(levels.factor(false,101)==1 && levels.factor(true,101)==0);
    levels.repeat.set(50,101);
    levels.spotted.set(60,101);
    assert(levels.factor(true,120)>0 && levels.factor(true,120)<0.6f);
    assert(levels.factor(false,150)==0.6f && levels.factor(true,150)==0.3f);
    levels.spotted.set(0,160);
    assert(levels.factor(false,160)==0 && levels.factor(true,160)==0);
    levels.spotted.set(180,170);
    levels.repeat.set(-1,170);
    assert(levels.spotted.percent==100 && levels.repeat.percent==0);
    std::puts("OK radio: keys, aliases, 3 s, team, channel, source, bounded history, gain");
}
