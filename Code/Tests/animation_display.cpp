// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#9.
#include "../BF2/Animation/BoneAnimation/DisplayPose.h"
#include "../BF2/Animation/BoneAnimation/BoneManager.h"
#include "../BF2/IO/Stream/MemStream.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
using namespace dice::anim;
using dice::hfe::Mat4;
using dice::hfe::Vec3;
namespace io = dice::hfe::io;

struct Hit
{
    Vec3 point, normal;
    int part, bone;
    float fraction;
};

static bool trace(Skeleton& native, Hit& result, float z)
{
    return native.checkRayVsSkeleton(&result.point, &result.normal, &result.part,
        &result.bone, &result.fraction, {-1, -0.1f, z}, {1, -0.1f, z}, Mat4::getIdentity());
}

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(input)), {});
    if (bytes.empty()) return 3;
    io::MemStream stream;
    stream.write(bytes.data(), unsigned(bytes.size()));
    stream.seek(io::SEEKORIGIN_BEGIN, 0);
    bool loaded = false;
    Skeleton native(argv[1], &loaded, static_cast<io::IMemStream*>(&stream));
    SkeletonDefinition rig;
    if (!loaded || !rig.bind(native.m_boneTemplates, native.m_boneCount)) return 4;
    const auto& manager = BoneManager::getInstance();
    int arm = rig.find(short(manager.getBoneNameIndex("left_shoulder")));
    int wrist = rig.find(short(manager.getBoneNameIndex("l_wrist")));
    int opposite = rig.find(short(manager.getBoneNameIndex("right_shoulder")));
    if (arm < 0 || wrist < 0 || opposite < 0) return 5;
    for (int i : rig.order()) native.m_transforms[i] = Mat4::getIdentity();
    native.setSkeletonCollisionBone(native.m_boneTemplates[arm].m_nameId, 17, {0,0,0}, 0.2f, 0.4f);
    std::vector<Mat4> original(native.m_transforms, native.m_transforms + rig.size());
    Mat4 before, after;
    native.getCollisionBoneTransform(&before, Mat4::getIdentity(), arm, native.m_bones[arm]);
    Hit a{}, b{}, miss{};
    assert(trace(native, a, 0) && !trace(native, miss, 1));
    DisplayPose<128> display;
    assert(display.build(native, rig, arm, {0, 0, 1}));
    assert(display.data()[arm].m[14] == 1 && display.data()[wrist].m[14] == 1);
    assert(display.data()[opposite].m[14] == 0);
    native.getCollisionBoneTransform(&after, Mat4::getIdentity(), arm, native.m_bones[arm]);
    assert(trace(native, b, 0) && !trace(native, miss, 1));
    assert(std::memcmp(&before, &after, sizeof(before)) == 0);
    assert(std::memcmp(&a, &b, sizeof(a)) == 0);
    assert(std::memcmp(original.data(), native.m_transforms, original.size() * sizeof(Mat4)) == 0);
    assert(display.build(native, rig, arm, {0, 0, 0}));
    assert(std::memcmp(original.data(), display.data(), original.size() * sizeof(Mat4)) == 0);
    assert(!display.build(native, rig, -1, {}) && !display.data());
    std::printf("arm=%d wrist=%d hit=OK miss=OK collision=OK simulation=OK reset=OK\n", arm, wrist);
}
