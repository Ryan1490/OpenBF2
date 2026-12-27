// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/8
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../BF2/Animation/BoneAnimation/UsedBoneBuffer.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

using dice::anim::Skeleton;
using dice::anim::UsedBoneBuffer;
using dice::hfe::Mat4;

static bool hierarchy(const std::vector<int>& indices)
{
    Skeleton rig;
    Skeleton::Bone bones[4];
    Skeleton::BoneTemplate templates[4];
    Mat4 world[4]{};
    rig.m_bones = bones;
    rig.m_boneCount = 4;
    rig.m_boneTemplates = templates;
    rig.m_transforms = world;
    templates[1].m_parentIndex = 0;
    templates[2].m_parentIndex = 1;
    templates[3].m_parentIndex = 0;
    for (int i = 0; i < 4; ++i)
        bones[i].m_transform.m[12] = float(i + 1);
    rig.transformUsedBones(nullptr, indices);
    const bool valid = world[0].m[12] == 1 && world[1].m[12] == 3 &&
                       world[2].m[12] == 6 && world[3].m[12] == 1;
    Mat4 snapshot[4];
    std::memcpy(snapshot, world, sizeof(world));
    rig.transformUsedBones(nullptr, std::vector<int>{2, 2});
    rig.m_bones = nullptr;
    rig.m_boneTemplates = nullptr;
    rig.m_transforms = nullptr;
    return valid && std::memcmp(snapshot, world, sizeof(world)) == 0;
}

int main()
{
    std::vector<int> waiting[8];
    unsigned growths = 0;
    for (unsigned cycle = 0; cycle != 66; ++cycle)
    {
        for (int i = 0; i < 8; ++i)
        {
            UsedBoneBuffer buffer;
            auto& ids = buffer.bones;
            if (!ids.empty())
                return 1;
            const auto before = ids.capacity();
            ids.reserve(80);
            if (cycle >= 2 && ids.capacity() != before)
                ++growths;
            ids.push_back(i);
            ids.push_back(64 + i);
            waiting[i].swap(ids);
        }
        for (int i = 0; i < 8; ++i)
            if (waiting[i].size() != 2 || waiting[i][0] != i || waiting[i][1] != 64 + i)
                return 2;
    }
    UsedBoneBuffer outer;
    outer.bones.push_back(2);
    {
        UsedBoneBuffer nested;
        if (!nested.bones.empty())
            return 3;
        nested.bones.assign(120, 1);
    }
    bool isolated = false;
    std::thread worker([&] {
        UsedBoneBuffer other;
        isolated = other.bones.empty() && other.bones.capacity() == 0;
        other.bones.push_back(3);
    });
    worker.join();
    outer.bones.push_back(2);
    if (!isolated || outer.bones != std::vector<int>{2, 2} || !hierarchy(outer.bones))
        return 4;
    std::printf("deferred=512 growths=%u nested=OK thread=OK hierarchy=OK\n", growths);
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_REUSE_BONES) && BF2_ANIM_REUSE_BONES
    return growths != 0 ? 5 : 0;
#else
    return growths != 512 ? 6 : 0;
#endif
}
