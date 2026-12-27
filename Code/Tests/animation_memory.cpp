// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/6
#include "../BF2/Animation/BoneAnimation/AnimationMemory.h"
#include <cassert>
#include <thread>
#include <vector>
#ifdef BF2_MEMORY_TEST_SKELETON
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../BF2/Animation/BoneAnimation/BoneAnimation.h"
#include "../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../BF2/Animation/BoneAnimation/Bundle.h"
#include "../BF2/Animation/BoneAnimation/BundlePlayer.h"
#include "../BF2/Animation/BoneAnimation/Trigger.h"
#endif

#if BF2_ANIM_MEMORY_ENABLED
static void nestedTransition()
{
    BF2_ANIM_TRANSITION();
}
#endif

int main()
{
    std::vector<int> queue;
    {
        BF2_ANIM_WATCH(queue);
        queue.reserve(8);
    }
    const auto capacity = queue.capacity();
    {
        BF2_ANIM_WATCH(queue);
        queue.push_back(1);
    }
    {
        BF2_ANIM_WATCH(queue);
        std::vector<int>().swap(queue);
    }
    BF2_ANIM_RECORD(Pose, 1, 0, 0, 0, 0);
#if BF2_ANIM_MEMORY_ENABLED
    using namespace dice::anim::memory;
    auto* local = counters();
    if (!local)
        return std::getenv("BF2_ANIM_MEMORY_OUT") ? 1 : 0;
    const auto& q = local->sites[Queue];
    assert(q.allocations == 1 && q.frees == 1 && q.bytes == capacity * sizeof(int));
    assert(q.peak == capacity && q.calls == 3 && local->sites[Pose].calls == 1);
    std::thread worker([] {
        BF2_ANIM_PLAYER(true, 76);
        assert(counters()->sites[Player].bytes == 76 && counters()->sites[Queue].calls == 0);
    });
    worker.join();
    assert(local->sites[Player].allocations == 0);
    {
        BF2_ANIM_TRANSITION();
        BF2_ANIM_PLAYER(true, 80);
        nestedTransition();
        BF2_ANIM_PLAYER(false, 80);
    }
    BF2_ANIM_PLAYER(true, 32);
    assert(local->sites[Player].bytes == 32);
    const auto& t = local->sites[Transition];
    assert(t.calls == 2 && t.bytes == 80 && t.allocations == 1 && t.frees == 1);
#endif
#ifdef BF2_MEMORY_TEST_SKELETON
    // Keep engine calls separate from the allocation witness in the CSV.
    std::thread engine([] {
    {
        dice::anim::Skeleton source, rig;
        source.m_boneCount = 0;
        rig = source;
        dice::anim::BoneAnimation clip;
        clip.m_boneCount = 0;
        clip.m_boneIds = nullptr;
        for (int i = 0; i < 16; ++i)
        {
            rig.applyAnimation(&clip, 0, 0, 1);
            assert(rig.m_pendingStages.empty());
            rig.applyAnimation(&clip, 0, 1, 1);
            rig.applyAnimations(&clip, &clip, 0, 0, 0.5f, 1, 1);
            assert(rig.m_pendingStages.size() == 2);
            rig.executeAnimations();
            assert(rig.m_pendingStages.empty());
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_REUSE_STAGES) && BF2_ANIM_REUSE_STAGES
            assert(rig.m_pendingStages.capacity() >= 2);
#elif defined(_WIN32)
            assert(rig.m_pendingStages.capacity() == 0);
#endif
        }
    }
#if BF2_ANIM_MEMORY_ENABLED
    const auto& sites = counters()->sites;
    const auto& stages = sites[Queue];
    assert(stages.calls == 48 && stages.allocations > 0 && stages.allocations == stages.frees);
    assert(sites[Pose].calls == 16);
    assert(sites[Create].allocations == 2 && sites[Release].frees == 2);
#endif
    });
    engine.join();
    std::thread playback([] {
        using namespace dice::anim;
        {
            AnimationSystemTemplate definition;
            Bundle bundle(nullptr);
            Trigger trigger;
            trigger.addBundle(&bundle);
            AnimationSystem system(definition);
            system.setTriggerPose(1);
            system.setTriggerPose(1);
            system.setTriggerPose(0);
            trigger.applyAnimations(system);
            trigger.applyAnimations(system);
        }
#if BF2_ANIM_MEMORY_ENABLED
        const auto& sites = memory::counters()->sites;
        assert(sites[memory::Transition].calls == 2);
        assert(sites[memory::PlayRequest].calls == 2);
        const auto& players = sites[memory::Player];
        assert(players.allocations == 1 && players.frees == 1 && players.bytes == sizeof(BundlePlayer));
#endif
    });
    playback.join();
#endif
    return queue.empty() && capacity >= 8 ? 0 : 1;
}
