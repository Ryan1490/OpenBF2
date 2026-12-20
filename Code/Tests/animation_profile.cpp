// [TEMP] [CHOSEN, not recovered] Ryan1490/OpenBF2#5. No game objects or assets.
#include "../BF2/Animation/BoneAnimation/AnimationProfile.h"
#include <thread>
#include <cstdio>

namespace ap = dice::anim::profile;

int main()
{
    ap::Totals totals;
    ap::record(totals, ap::Blend, 100, 30, 7);
    ap::record(totals, ap::Blend, 80, 20, 2);
    const ap::Counter& c = totals.values[ap::Blend];
    if (c.calls != 2 || c.inclusive != 180 || c.exclusive != 130 || c.units != 9)
        return 1;
    auto work = [] {
        BF2_ANIM_SCOPE(Controller, 1);
        for (int i = 0; i < 10; ++i)
        {
            BF2_ANIM_SCOPE(Triggers, 1);
            BF2_ANIM_SAMPLE();
        }
    };
    std::thread second(work);
    work();
    second.join();
    ap::Registry& r = ap::registry();
    if (r.fileName[0])
    {
        if (r.issued.load() != 2)
            return 2;
        for (unsigned i = 0; i < 2; ++i)
        {
            const auto& v = r.slots[i].values;
            if (v[ap::Controller].calls != 1 || v[ap::Triggers].calls != 10 ||
                v[ap::Sample].calls != (r.fine ? 10u : 0u))
                return 3;
            if (v[ap::Controller].inclusive != v[ap::Controller].exclusive + v[ap::Triggers].inclusive ||
                v[ap::Triggers].inclusive != v[ap::Triggers].exclusive + v[ap::Sample].inclusive)
                return 4;
        }
    }
    else if (r.issued.load())
        return 5;
    std::puts("animation_profile: nested accounting OK");
}
