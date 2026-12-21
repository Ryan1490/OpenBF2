// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/7
#include "../BF2/Animation/BoneAnimation/AnimationCompare.h"
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>

using namespace dice;
using namespace dice::anim::compare;

#ifdef BF2_COMPARE_TEST_PLAYER
#include "../BF2/Animation/BoneAnimation/BundlePlayer.h"
#include "../BF2/Game/Objects/IObjectComponent.h"
#include "../BF2/Animation/BoneAnimation/Trigger.h"
#include "../BF2/Game/Objects/Object.h"

struct Receiver
{
    unsigned messages[80]{};
    unsigned count = 0;
    void handleMessage(hfe::world::TemplateMessage message, hfe::world::IPlayer* sender, bool flag)
    {
        assert(!sender && !flag && count < 80);
        messages[count++] = unsigned(message);
    }
};

struct TestObject : hfe::world::Object
{
    TestObject() : Object(nullptr) {}
    Receiver received;
    void handleMessage(hfe::world::TemplateMessage message, hfe::world::IPlayer* sender, bool flag) override
    {
        received.handleMessage(message, sender, flag);
    }
};

static void checkUpdate()
{
    // As in client_object_position_alias_runtime: no scene manager exists in this
    // process. Keep the synthetic object alive until exit instead of unregistering it.
    static TestObject* const object = new TestObject;
    anim::Trigger trigger;
    anim::Bundle bundle(nullptr);
    bundle.length = 1.0f;
    bundle.m_events.emplace_back(0.0f, anim::Bundle::BundleEvent("sound:3"));
    bundle.m_events.emplace_back(0.5f, anim::Bundle::BundleEvent("effect:2"));
    bundle.m_events.emplace_back(1.0f, anim::Bundle::BundleEvent("sound:4"));
    anim::BundlePlayer player(bundle, trigger);
    player.setIsPlaying(true);
    std::srand(127);
    const int next = std::rand();
    std::srand(127);
    const auto& received = object->received;
    for (int i = 0; i < 5; ++i)
    {
        const bool active = player.update(object, 0.25f);
        assert(active && received.count == unsigned(i / 2 + 1));
    }
    assert(player.m_time == 0.25f);
    player.update(object, 0.0f);
    player.update(object, 0.0f);
    assert(received.count == 4 && received.messages[0] == 57 && received.messages[1] == 46 &&
           received.messages[2] == 58 && received.messages[3] == 57);
    player.resetTime();
    player.setIsPlaying(true);
    player.update(nullptr, 0.0f);
    player.update(object, 0.0f);
    assert(received.count == 4 && std::rand() == next);
    std::puts("OK BundlePlayer::update / loop boundary / zero dt / null target / RNG");
}

static void checkDispatch()
{
    anim::Trigger trigger;
    anim::Bundle bundle(nullptr);
    bundle.m_events.emplace_back(0.0f, anim::Bundle::BundleEvent("sound:3"));
    bundle.m_events.emplace_back(0.0f, anim::Bundle::BundleEvent("unknown"));
    bundle.m_events.emplace_back(0.0f, anim::Bundle::BundleEvent("effect:2"));
    bundle.m_events.emplace_back(0.5f, anim::Bundle::BundleEvent("sound:3"));
    anim::BundlePlayer player(bundle, trigger);
    static TestObject* const object = new TestObject;
    const auto& receiver = object->received;
    player.setIsPlaying(true);
    std::srand(783);
    const int next = std::rand();
    std::srand(783);
    player.update(object, 0.0f);
    assert(receiver.count == 2 && receiver.messages[0] == 57 && receiver.messages[1] == 46);
    player.update(object, 0.0f);
    assert(receiver.count == 2);
    player.m_time = 0.5f;
    player.update(object, 0.0f);
    assert(receiver.count == 3 && receiver.messages[2] == 57);
    assert(player.m_eventIt == bundle.m_events.end());
    player.resetTime();
    player.setIsPlaying(true);
    player.update(nullptr, 0.0f);
    player.update(object, 0.0f);
    assert(receiver.count == 3);
    bundle.m_events.clear();
    for (int i = 0; i < 65; ++i)
        bundle.m_events.emplace_back(0.0f, anim::Bundle::BundleEvent("effect:1"));
    player.resetTime();
    player.setIsPlaying(true);
    player.update(object, 0.0f);
    assert(receiver.count == 68 && player.m_eventIt == bundle.m_events.end());
    for (int i = 3; i < 68; ++i)
        assert(receiver.messages[i] == 45);
    assert(std::rand() == next);
    std::puts("OK dispatch / single publication / 65 events / RNG");
}
#endif

struct Snapshot
{
    std::vector<hfe::Mat4> locals, transforms;
    std::vector<char> handleIndex, enabled;
    std::vector<anim::Skeleton::IkHandle> handles;
    std::vector<anim::Skeleton::ApplyStage> stages;
};

int main()
{
    Snapshot a;
    a.locals.resize(1);
    a.transforms.resize(1);
    a.handleIndex.push_back(0);
    a.enabled.push_back(1);
    a.handles.resize(1);
    a.handles[0].m_target.x = a.handles[0].m_target.y = a.handles[0].m_target.z = 0;
    a.handles[0].m_boneIndex = a.handles[0].m_effectorBoneIndex = 0;
    for (int i = 0; i < 16; ++i)
        a.locals[0].m[i] = a.transforms[0].m[i] = a.handles[0].m_transform.m[i] = 0;
    Snapshot b = a;
    assert(pose(a, b).field == Equal);
    reinterpret_cast<unsigned char*>(&b.transforms[0].m[12])[0] ^= 1;
    assert(pose(a, b).field == Transform && pose(a, b).component == 12);
    b = a;
    b.handles[0].m_target.y = -0.0f;
    assert(pose(a, b).field == Target);
    b = a;
    b.handles[0].m_effectorBoneIndex = 3;
    assert(pose(a, b).field == Constraint);
    b = a;
    b.enabled.clear();
    assert(pose(a, b).field == Shape);
    b = a;
    b.stages.resize(1);
    assert(pose(a, b).field == Shape);

    Event buffer[2];
    const Event sound{0.25f, 1, 2, 56}, effect{0.25f, 2, 12, 56};
    Events expected(buffer, 2);
    expected.expect(sound);
    expected.expect(effect);
    Events missing = expected, duplicate = expected, reversed = expected, full = expected;
    missing.observe(sound);
    assert(missing.finish().field == Missing && missing.finish().index == 1);
    duplicate.observe(sound);
    duplicate.observe(effect);
    duplicate.observe(effect);
    assert(duplicate.finish().field == Extra && duplicate.finish().index == 2);
    reversed.observe(effect);
    reversed.observe(sound);
    assert(reversed.finish().field == Order && reversed.finish().index == 0);
    full.expect(effect);
    assert(full.finish().field == Overflow);
    expected.observe(sound);
    expected.observe(effect);
    assert(expected.finish().field == Equal);
    std::puts("OK pose / IK / event order, omission, duplication, overflow");
#ifdef BF2_COMPARE_TEST_PLAYER
    checkDispatch();
    checkUpdate();
#endif
}
