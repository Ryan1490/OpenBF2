// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#8.
#include "../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../BF2/Animation/BoneAnimation/Bundle.h"
#include "../BF2/Animation/BoneAnimation/BundlePlayer.h"
#include "../BF2/Animation/BoneAnimation/Trigger.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <thread>

namespace dice { namespace anim { extern thread_local unsigned testDynamicPlayers; }}
using namespace dice::anim;

static bool check()
{
    AnimationSystemTemplate definition;
    Trigger trigger, other;
    std::unique_ptr<Bundle> bundles[40];
    for (int i = 0; i < 40; ++i)
    {
        bundles[i].reset(new Bundle(nullptr));
        bundles[i]->length = float(i + 1);
        bundles[i]->m_events.emplace_back(0.0f, Bundle::BundleEvent("sound:3"));
        bundles[i]->m_events.emplace_back(0.5f, Bundle::BundleEvent("effect:2"));
    }
    AnimationSystem system(definition);
    float length, time;
    testDynamicPlayers = 0;
    for (int cycle = 0; cycle < 64; ++cycle)
    {
        auto* source = cycle % 2 ? &trigger : &other;
        for (int i = 31; i >= 0; --i)
        {
            auto* p = system.playBundle(source, bundles[i].get(), i, 0, 1);
            assert(p->m_trigger == source && p->m_prio == i && p->m_time == 0);
            assert(!p->m_forceTimeSet && !p->m_isMovement && p->m_blendIndexA == -1);
            assert(p->m_eventIt == bundles[i]->m_events.begin());
            assert(system.playBundle(source, bundles[i].get(), i, 0, 1) == p);
            assert(p->update(nullptr, 0.25f));
            assert(p->m_eventIt != bundles[i]->m_events.end() && p->m_eventIt->first == 0.5f);
            p->m_time = 0.5f;
            p->m_forceTimeSet = true;
            p->m_isMovement = true;
            p->m_blendIndexA = 1;
        }
        system.getPlayingAnimationLength(length, time, false);
        assert(length == 32 && time == 0.5f);
        system.stopAllPlaying();
        system.getPlayingAnimationLength(length, time, false);
        assert(length == -1);
    }
    const unsigned steady = testDynamicPlayers;
    for (int i = 0; i < 40; ++i)
        system.playBundle(&trigger, bundles[i].get(), i, 0, 1);
    system.getPlayingAnimationLength(length, time, false);
    assert(length == 40);
    const unsigned overflow = testDynamicPlayers - steady;
    system.playBundle(&other, bundles[0].get(), 9001, 0, 1);
    system.getPlayingAnimationLength(length, time, false);
    assert(length == 1);
    std::printf("cycles=64 dynamic=%u overflow=%u priority=OK reset=OK events=OK\n", steady, overflow);
#if BF2_ANIM_REUSE_PLAYERS
    return steady == 0 && overflow == 8;
#else
    return steady == 2048 && overflow == 40;
#endif
}

int main()
{
    bool passed = false;
    std::thread worker([&] { passed = check(); });
    worker.join();
    return check() && passed ? 0 : 5;
}
