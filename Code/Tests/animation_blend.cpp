// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#8.
#include "../BF2/Animation/BoneAnimation/Bundle.h"
#include "../BF2/Animation/BoneAnimation/BundlePlayer.h"
#include "../BF2/Animation/BoneAnimation/Trigger.h"
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../BF2/Animation/BoneAnimation/BoneAnimation.h"
#include <cassert>
#include <cstdio>

using namespace dice::anim;
int main()
{
    BoneAnimation clips[12];
    Bundle bundle(nullptr);
    bundle.useSpeedAsTime = true;
    bundle.fadeInTime = 0;
    Trigger trigger;
    Skeleton rig;
    unsigned pairs = 0, stages = 0;
    for (int n = 0; n <= 12; ++n)
    {
        if (n)
            bundle.m_animations.emplace_back(0.0f, &clips[n - 1]);
        BundlePlayer player(bundle, trigger);
        player.setBlendAnimations(0.375f, 1, 0);
        assert(player.m_blendIndexA == (n > 1 ? 1 : -1));
        if (n > 1)
            assert(player.m_blendIndexB == 0 && player.m_blendFactor == 0.375f);
        player.m_time = 0.25f;
        player.m_blendFactor = 0.375f;
        player.m_blendTransition = 0.75f;
        for (int a = 0; a <= n + 1; ++a)
            for (int b = -1; b <= n + 1; ++b)
            {
                ++pairs;
                player.m_blendIndexA = a;
                player.m_blendIndexB = b;
                player.applyAnimations(&rig);
                if (a >= n || b < 0 || b >= n)
                {
                    assert(rig.m_pendingStages.empty());
                    continue;
                }
                assert(rig.m_pendingStages.size() == 1);
                const auto& s = rig.m_pendingStages.front();
                assert(s.m_animA == &clips[a] && s.m_animB == &clips[b]);
                assert(s.m_timeA == 0.25f && s.m_timeB == 0.25f);
                assert(s.m_blend == 0.375f && s.m_weight == 1 && s.m_weightFactor == 0.75f);
                rig.m_pendingStages.clear();
                ++stages;
            }
    }
    bundle.m_animations.clear(); // borrowed fixtures
    std::printf("pairs=%u valid=%u order=OK time=OK weights=OK\n", pairs, stages);
    return stages == 650 ? 0 : 1;
}
