// [CHOSEN, not recovered] Test scaffolding for Ryan1490/OpenBF2#9.
#include "../BF2/Animation/BoneAnimation/DisplayPose.h"
#include "../BF2/Animation/BoneAnimation/BoneManager.h"
#include "../BF2/IO/Stream/MemStream.h"
#include "Game/Objects/Weapons/GenericFireArm.h"
#include "Game/Objects/GenericFireArmTemplate.h"
#include "Game/Objects/SingleFireCompTemplate.h"
#include "Game/Objects/Weapons/FireComponents/SingleFireComp.h"
#include "Core/EventManager.h"
#include "Core/ClassManager.h"
#include "Core/Ids.h"
#include "Scene/Object/ObjectManager.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/QuadTreeCuller.h"
#include "Physics/ResponsePhysicsManager.h"
#include "Animation/BoneAnimation/AnimationSystem.h"
#include "Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
using namespace dice::anim;
using dice::hfe::Mat4;
using dice::hfe::Vec3;
namespace io = dice::hfe::io;
using namespace dice::hfe::world;
namespace dice { namespace hfe { extern ClassManager* classManager; }}
namespace dice { namespace hfe { namespace world { extern ResponsePhysicsManager* responsePhysicsManager; }}}

struct TestClasses : dice::hfe::ClassManager
{
    dice::hfe::IBase* createInstance(unsigned int cid, unsigned int iid, dice::hfe::IBase* outer) override
    {
        using namespace dice::hfe;
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        return ClassManager::createInstance(cid, iid, outer);
    }
};

// Constructor-only fixture, like ThrowOwner in fx_sound_runtime.cpp. Read
// the actual simulation wrist each time, never an independent saved matrix.
struct WristWeapon : GenericFireArm
{
    const Mat4& socket;
    WristWeapon(const GenericFireArmTemplate* definition, const Mat4& wrist)
        : GenericFireArm(definition), socket(wrist) {}
    ~WristWeapon()
    {
        m_parent = this;
        m_isObjectDestroyed = true;
    }
    const Mat4& getAbsoluteTransformation() const override { return socket; }
};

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

static int exercise(int argc, char** argv)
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
    GenericFireArmTemplate weaponDefinition;
    WristWeapon owner(&weaponDefinition, native.m_transforms[wrist]);
    SingleFireCompTemplate fireDefinition;
    fireDefinition.setFireInCameraDof(false);
    fireDefinition.setProjectileStartPosition(Vec3{0.25f, 0.5f, 0.75f});
    SingleFireComp fire(&fireDefinition);
    fire.init(&owner);
    const Mat4 origin = fire.getProjectileOrigin();
    assert(origin.m[12] == 0.25f && origin.m[13] == 0.5f && origin.m[14] == 0.75f);
    assert(trace(native, a, 0) && !trace(native, miss, 1));
    DisplayPose<128> display;
    assert(display.build(native, rig, arm, {0, 0, 1}));
    assert(display.data()[arm].m[14] == 1 && display.data()[wrist].m[14] == 1);
    assert(display.data()[opposite].m[14] == 0);
    DisplayPose<80> preview;
    assert(!preview.previewLeftArm(native.m_transforms, 70, true));
    assert(!preview.previewLeftArm(native.m_transforms, 80, false));
    assert(preview.previewLeftArm(native.m_transforms, native.m_boneCount, true));
    assert(display.build(native, rig, arm, {0, 0.125f, 0}));
    assert(std::memcmp(preview.data(), display.data(), rig.size() * sizeof(Mat4)) == 0);
    Mat4 palette;
    palette.fullMult(Mat4::getIdentity(), preview.data()[wrist]);
    assert(palette.m[13] == 0.125f && native.m_transforms[wrist].m[13] == 0);
    native.getCollisionBoneTransform(&after, Mat4::getIdentity(), arm, native.m_bones[arm]);
    assert(trace(native, b, 0) && !trace(native, miss, 1));
    const Mat4 second = fire.getProjectileOrigin();
    assert(std::memcmp(&origin, &second, sizeof(origin)) == 0);
    assert(std::memcmp(&before, &after, sizeof(before)) == 0);
    assert(std::memcmp(&a, &b, sizeof(a)) == 0);
    assert(std::memcmp(original.data(), native.m_transforms, original.size() * sizeof(Mat4)) == 0);
    assert(display.build(native, rig, arm, {0, 0, 0}));
    assert(std::memcmp(original.data(), display.data(), original.size() * sizeof(Mat4)) == 0);
    assert(!display.build(native, rig, -1, {}) && !display.data());
    std::printf("dedicated=%d muzzle=%.3f,%.3f,%.3f bone=%d part=%d angle=%.9g\n",
                DEDICATED, second.m[12], second.m[13], second.m[14], a.bone, a.part, a.fraction);
    std::printf("arm=%d wrist=%d hit=OK miss=OK collision=OK simulation=OK reset=OK\n", arm, wrist);
    return 0;
}

int main(int argc, char** argv)
{
    using namespace dice::hfe;
    EventManager events;
    eventManager = &events;
    AnimationSystemTemplateManager animations;
    animationSystemTemplateManager = &animations;
    TestClasses classes;
    classManager = &classes;
    ObjectTemplateManager objects;
    objectTemplateManager = &objects;
    ResponsePhysicsManager responses;
    responsePhysicsManager = &responses;
    ObjectManager manager;
    objectManager = &manager;
    return exercise(argc, argv);
}
