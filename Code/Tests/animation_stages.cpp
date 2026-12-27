// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/8
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../BF2/Animation/BoneAnimation/BoneAnimation.h"
#include <cstdio>

int main()
{
    using namespace dice::anim;
    BoneAnimation clip;
    clip.m_boneCount = 0;
    clip.m_boneIds = nullptr;
    Skeleton rig;
    rig.m_boneCount = 0;
    auto& queue = rig.m_pendingStages;
    unsigned growths = 0;
    // Alternate small and larger workloads. The first cycle primes both sizes.
    for (unsigned cycle = 0; cycle != 65; ++cycle)
    {
        for (unsigned count : {2u, 32u, 0u})
        {
            if (!queue.empty())
                return 1;
            for (unsigned i = 0; i < count; ++i)
            {
                const auto capacity = queue.capacity();
                if (i % 2)
                    rig.applyAnimations(&clip, &clip, float(i), 0, 0.5f, 1, 1);
                else
                    rig.applyAnimation(&clip, float(i), 1, 1);
                if (cycle && queue.capacity() != capacity)
                    ++growths;
            }
            const auto capacity = queue.capacity();
            rig.buildApplyAnimationData(false);
            if (queue.size() != count || queue.capacity() != capacity)
                return 2;
            for (unsigned i = 0; i < count; ++i)
                if (queue[i].m_timeA != float(i) || queue[i].m_animA != &clip ||
                    queue[i].m_animB != (i % 2 ? &clip : nullptr))
                    return 3;
            rig.executeAnimations();
            if (!queue.empty())
                return 4;
#if defined(_WIN32) && (DEDICATED || !defined(BF2_ANIM_REUSE_STAGES) || !BF2_ANIM_REUSE_STAGES)
            if (queue.capacity() != 0)
                return 5;
#else
            if (queue.capacity() != capacity)
                return 6;
#endif
        }
    }
    std::printf("cycles=64 poses=192 growths=%u retained=%zu\n", growths, queue.capacity());
#if defined(_WIN32) && (DEDICATED || !defined(BF2_ANIM_REUSE_STAGES) || !BF2_ANIM_REUSE_STAGES)
    return growths == 0 ? 7 : 0;
#else
    return growths != 0 ? 8 : 0;
#endif
}
