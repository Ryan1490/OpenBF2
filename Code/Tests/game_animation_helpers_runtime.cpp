// [TEMP] [CHOSEN, not recovered] Synthetic animation, wreck-table and dedicated diagnostic fixtures.
#include "Animation/BoneAnimation/AnimationManager.h"
#include "Animation/BoneAnimation/BoneAnimation.h"
#include "Animation/BoneAnimation/Skeleton.h"
#include "Core/Debug.h"
#include "Core/Ids.h"
#include "Game/Common/PlayerAction.h"
#include "Game/IGameLogic.h"
#include "Game/Objects/IPlayer.h"
#include "Game/Objects/Object.h"
#include "Game/Objects/ItemTemplate.h"
#include "Game/Objects/Base/SimpleObjectTemplate.h"
#include "Game/Objects/PlayerControlObjectTemplate.h"
#include "Game/Objects/Game/TargetObject.h"
#include "Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "Game/Objects/GameLogicComp/DamageEffects.h"
#include "IO/File/FileChangeManager.h"
#include "Math/Quat.h"
#include "Math/Vec3.h"
#include "Scene/Object/PlayerManager.h"
#include "Scene/Object/ObjectPredicator.h"
#include "Sound/NullSound.h"
#include <limits>
#include <climits>
#include <csignal>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <limits>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

[[noreturn]] static void fixtureUnsupported(const char* name)
{
    std::fprintf(stderr, "Unexpected fixture call: %s\n", name);
    std::abort();
}
#include "hud_kit_observers.h"

using namespace dice::hfe;
using namespace dice::hfe::world;
using namespace dice::anim;
namespace {
int checks, failures;
void check(bool condition, const char* name)
{
    ++checks;
    if (!condition) { ++failures; std::fprintf(stderr, "FAIL %s\n", name); }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.00001f; }
float floatBits(std::uint32_t bits)
{
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

struct FileChanges : io::FileChangeManager
{
    int removals = 0;
    bool removeListener(io::IFileChangeListener*) override { ++removals; return false; }
};

void shortNames()
{
    FileChanges changes;
    io::FileChangeManager* previous = io::fileChangeManager;
    io::fileChangeManager = &changes;
    {
        AnimationManager manager;
        BoneAnimation* plain = manager.getAnimation("plain");
        BoneAnimation* nested = manager.getAnimation("dir/a.baf.backup.baf");
        BoneAnimation* backslash = manager.getAnimation("dir\\walk.BAF");
        check(manager.getShortName(plain) == "plain", "short name without slash or extension");
        std::string copy = manager.getShortName(nested);
        check(copy == "a", "short name truncates at first lowercase extension");
        copy[0] = 'z';
        check(manager.getName(nested) == "dir/a.baf.backup.baf"
              && manager.getShortName(nested) == "a", "short name returns an independent value");
        check(manager.getShortName(backslash) == "dir\\walk.BAF",
              "short name preserves backslashes and uppercase extension");
        check(manager.getShortName(manager.getAnimation("dir/")) == "", "trailing slash yields empty name");
        check(manager.getShortName(manager.getAnimation(".baf")) == "", "extension at start yields empty name");
        BoneAnimation absent;
        check(manager.getShortName(&absent) == "no animation", "unregistered animation uses name fallback");
        check(manager.getActiveAnimation() == manager.getAnimation(".baf"), "name queries preserve active animation");
    }
    check(changes.removals == 1, "animation manager removes its listener on destruction");
    io::fileChangeManager = previous;
}

void poses()
{
    BoneAnimation animation;
    Skeleton skeleton;
    Skeleton::Bone bones[6];
    skeleton.m_bones = bones;
    skeleton.m_boneCount = 6;
    const Mat4 untouched = bones[5].m_transform;
    animation.applyOnSkeletonBone(skeleton, 5, 0.5f, 1.0f, 7);
    check(!std::memcmp(&untouched, &bones[5].m_transform, sizeof(Mat4))
          && animation.m_lastTime == -1, "unloaded application preserves bone and cache");
    Quat rotation = {7, 8, 9, 10};
    Vec3 position = {11, 12, 13};
    check(!animation.getBonePose(5, 0.5f, rotation, position)
          && rotation.x == 7 && rotation.w == 10 && position.x == 11
          && animation.m_lastTime == -1, "unloaded pose preserves outputs and cache");

    animation.m_boneCount = 1;
    animation.m_boneIds = new unsigned short[1]{5};
    animation.m_boneIdToIndex = new unsigned short[6]{0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0};
    animation.m_maxBoneId = 5;
    animation.m_minBoneId = 5;
    animation.setLength(2.0f);
    animation.m_compressed.frameCount = 2;
    animation.m_compressed.boneCount = 1;
    animation.m_compressed.boneData = new BoneData[1];
    BoneData& data = animation.m_compressed.boneData[0];
    data.samples = new unsigned short[21];
    // Two synthetic frames: identity -> half-turn around Z; translation (0,1,-1) -> (1,-1,0).
    const short samples[7][2] = {{0,0}, {0,0}, {0,32767}, {32767,0},
                                  {0,32767}, {32767,-32767}, {-32767,0}};
    for (int channel = 0; channel != 7; ++channel)
    {
        data.samples[channel * 3] = 0x0302;
        data.samples[channel * 3 + 1] = static_cast<unsigned short>(samples[channel][0]);
        data.samples[channel * 3 + 2] = static_cast<unsigned short>(samples[channel][1]);
        if (channel < 6) data.channelEnd[channel] = static_cast<unsigned short>((channel + 1) * 3);
    }
    animation.m_loaded = true;
    check(!animation.getBonePose(6, 0.5f, rotation, position)
          && rotation.x == 7 && position.x == 11 && animation.m_lastTime == 0.5f,
          "out-of-range bone preserves outputs after updating cache");
    check(!animation.getBonePose(4, 0.5f, rotation, position)
          && rotation.x == 7 && position.x == 11, "unmapped bone preserves outputs");
    check(animation.getBonePose(5, 0.5f, rotation, position)
          && near(rotation.z, std::sqrt(0.5f)) && near(rotation.w, std::sqrt(0.5f))
          && near(position.x, 0.5f) && near(position.y, 0) && near(position.z, -0.5f),
          "pose interpolates mapped quaternion and translation");
    animation.applyOnSkeletonBone(skeleton, 5, 0.5f, 1.0f, 99);
    check(near(bones[5].m_transform.m[0], 0) && near(bones[5].m_transform.m[1], -1)
          && near(bones[5].m_transform.m[12], 0.5f)
          && near(bones[5].m_transform.m[13], 0)
          && near(bones[5].m_transform.m[14], -0.5f), "single-bone application samples rotation and translation");
    const Mat4 mapped = bones[5].m_transform;
    animation.applyOnSkeletonBone(skeleton, 6, 0.25f, 1.0f, 0);
    animation.applyOnSkeletonBone(skeleton, 4, 0.25f, 1.0f, 0);
    check(!std::memcmp(&mapped, &bones[5].m_transform, sizeof(Mat4))
          && animation.m_lastTime == 0.25f, "absent application updates cache without touching bone");
    check(animation.getBonePose(5, -0.5f, rotation, position)
          && animation.m_frameA == 1 && animation.m_frameB == 0
          && near(position.x, 0.5f), "negative looping time wraps across last frame");
    animation.looping = false;
    check(animation.getBonePose(5, -2, rotation, position)
          && animation.m_frameA == 0 && animation.m_frameB == 1 && animation.m_frameFraction == 0
          && near(position.y, 1), "nonlooping time before start clamps to first frame");
    check(animation.getBonePose(5, 4, rotation, position)
          && animation.m_frameFraction == 1 && near(position.x, 1) && near(position.y, -1),
          "nonlooping time after end clamps to last frame");
    animation.setLength(1.1f);
    animation.applyOnSkeletonBone(skeleton, 5, 1.1f, 1, 0);
    check(animation.m_frameA == 0 && animation.m_frameB == 1 && animation.m_frameFraction == 0
          && bones[5].m_transform.m[12] == 0,
          "unrounded time product stays below endpoint before modff rounds its argument to one");
    animation.setLength(2);
    animation.m_compressed.precisionBits = 24;
    data.samples[13] = 0;
    data.samples[14] = 1;
    animation.m_jitterChance = 10;
    animation.m_jitterAmplitude = 100;
    check(animation.getBonePose(5, 1, rotation, position)
          && position.x > 0 && position.x < 0.00000006f,
          "pose interpolates translation below epsilon");
    animation.applyOnSkeletonBone(skeleton, 5, 1, 1, 0);
    check(bones[5].m_transform.m[12] == position.x,
          "other translation axes force interpolation of the sub-epsilon X delta");
    // Make all translation deltas smaller than epsilon; application selects frame A.
    data.samples[16] = data.samples[17] = 0;
    data.samples[19] = data.samples[20] = 0;
    animation.applyOnSkeletonBone(skeleton, 5, 1, 1, 0);
    check(bones[5].m_transform.m[12] == 0, "application keeps translation epsilon shortcut");
    // Also map root bone: getBonePose must not consume the jitter random stream.
    animation.m_boneIdToIndex[0] = 0;
    std::srand(731);
    const int nextRandom = std::rand();
    std::srand(731);
    check(animation.getBonePose(0, 1, rotation, position) && std::rand() == nextRandom,
          "root pose ignores jitter and preserves random stream");
    std::srand(731);
    animation.applyOnSkeletonBone(skeleton, 0, 1, 1, 0);
    check(std::rand() == nextRandom, "root application ignores jitter and preserves random stream");
    skeleton.m_bones = nullptr;
}

void stagingQueueCapacity()
{
    Skeleton skeleton;
    skeleton.m_boneCount = 0;
    skeleton.m_pendingStages.reserve(4);
    const std::size_t capacity = skeleton.m_pendingStages.capacity();
    skeleton.buildApplyAnimationData(false);
    check(skeleton.m_pendingStages.capacity() == capacity, "staging without clear retains queue allocation");
    skeleton.buildApplyAnimationData(true);
#if defined(_WIN32) && (DEDICATED || !defined(BF2_ANIM_REUSE_STAGES) || !BF2_ANIM_REUSE_STAGES)
    check(skeleton.m_pendingStages.empty() && skeleton.m_pendingStages.capacity() == 0,
          "PE staging clear releases queue allocation");
#else
    check(skeleton.m_pendingStages.empty() && skeleton.m_pendingStages.capacity() == capacity,
          "staging clear retains queue allocation");
#endif
}

void relativeTransforms()
{
    Skeleton skeleton;
    Skeleton::Bone bones[2];
    skeleton.m_bones = bones;
    skeleton.m_boneCount = 2;
    Mat4& matrix = bones[1].m_transform;
    const Quat identity = {0, 0, 0, 1}, halfTurn = {0, 0, 1, 0};
    const Vec3 initial = {2, 4, 8}, target = {6, 12, 24};
    skeleton.setRelativeBoneTransform(1, identity, &initial, 1);
    skeleton.setRelativeBoneTransform(1, halfTurn, nullptr, 1);
    check(matrix.m[0] == -1 && matrix.m[5] == -1 && matrix.m[12] == 2
          && matrix.m[13] == 4 && matrix.m[14] == 8, "null translation survives rotation replacement");
    skeleton.setRelativeBoneTransform(1, identity, &initial, 1);
    skeleton.setRelativeBoneTransform(1, halfTurn, &target, 0.5f);
    check(near(matrix.m[0], 0) && near(matrix.m[1], -1)
          && matrix.m[12] == 4 && matrix.m[13] == 8 && matrix.m[14] == 16,
          "relative transform blends rotation and position");
    skeleton.setRelativeBoneTransform(1, identity, nullptr, 0);
    check(matrix.m[12] == 4 && matrix.m[13] == 8 && matrix.m[14] == 16,
          "null translation survives blended rotation");
    skeleton.setRelativeBoneTransform(1, identity, &initial, 1);
    skeleton.setRelativeBoneTransform(1, identity, &target, -0.5f);
    check(matrix.m[12] == 0 && matrix.m[13] == 0 && matrix.m[14] == 0,
          "negative weight extrapolates without clamping");
    skeleton.setRelativeBoneTransform(1, halfTurn, &target, 2);
    check(matrix.m[0] == -1 && matrix.m[12] == target.x, "weight above one replaces without extrapolation");
    const float oldAxis = floatBits(0xc01442d0), newAxis = floatBits(0x409db164);
    const Vec3 oldPosition = {oldAxis, oldAxis, oldAxis}, newPosition = {newAxis, newAxis, newAxis};
    skeleton.setRelativeBoneTransform(1, identity, &oldPosition, 1);
    skeleton.setRelativeBoneTransform(1, identity, &newPosition, floatBits(0x3e813872));
    check(matrix.m[12] == floatBits(0xbef9f3cf)
          && matrix.m[13] == floatBits(0xbef9f3d0) && matrix.m[14] == floatBits(0xbef9f3d0),
          "X keeps the extended product while Y and Z reload float products");
    skeleton.setRelativeBoneTransform(1, identity, &target, std::numeric_limits<float>::quiet_NaN());
    check(std::isnan(matrix.m[12]), "unordered weight takes blend path");
    check(bones[0].m_transform.m[0] == 1 && bones[0].m_transform.m[12] == 0,
          "relative transform changes only selected bone");
    skeleton.m_bones = nullptr;
}

void relativePoses()
{
    Skeleton skeleton;
    Skeleton::Bone bone;
    skeleton.m_bones = &bone;
    const Quat identity = {0, 0, 0, 1};
    const Quat halfTurn = {0, 0, 1, 0};
    const Vec3 target = {10, 14, 18};
    auto reset = [&]() {
        bone.m_transform = Mat4::getIdentity();
        bone.m_transform.m[12] = 2;
        bone.m_transform.m[13] = 4;
        bone.m_transform.m[14] = 6;
    };
    reset();
    skeleton.setRelativeBoneTransform(0, halfTurn, &target, 0.5f);
    check(near(bone.m_transform.m[0], 0) && near(bone.m_transform.m[5], 0)
          && near(std::fabs(bone.m_transform.m[1]), 1)
          && near(bone.m_transform.m[12], 6) && near(bone.m_transform.m[13], 9)
          && near(bone.m_transform.m[14], 12), "relative pose blends rotation and translation");
    reset();
    skeleton.setRelativeBoneTransform(0, halfTurn, nullptr, 0.5f);
    check(near(bone.m_transform.m[0], 0) && bone.m_transform.m[12] == 2
          && bone.m_transform.m[13] == 4 && bone.m_transform.m[14] == 6,
          "relative rotation blend preserves translation without a position");
    for (float weight : {1.0f, 2.0f})
    {
        reset();
        skeleton.setRelativeBoneTransform(0, halfTurn, &target, weight);
        check(near(bone.m_transform.m[0], -1) && bone.m_transform.m[12] == 10
              && bone.m_transform.m[13] == 14 && bone.m_transform.m[14] == 18,
              "relative pose replaces rather than extrapolates at weights at least one");
        reset();
        skeleton.setRelativeBoneTransform(0, halfTurn, nullptr, weight);
        check(near(bone.m_transform.m[0], -1) && bone.m_transform.m[12] == 2,
              "relative rotation replacement preserves translation without a position");
    }
    reset();
    skeleton.setRelativeBoneTransform(0, identity, &target, -0.5f);
    check(near(bone.m_transform.m[12], -2) && near(bone.m_transform.m[13], -1)
          && near(bone.m_transform.m[14], 0), "negative relative weight extrapolates translation");
    reset();
    skeleton.setRelativeBoneTransform(0, halfTurn, &target, 0);
    check(near(bone.m_transform.m[0], 1) && bone.m_transform.m[12] == 2,
          "zero relative weight preserves the pose");
    reset();
    skeleton.setRelativeBoneTransform(0, identity, &target, std::numeric_limits<float>::quiet_NaN());
    check(std::isnan(bone.m_transform.m[12]), "unordered relative weight follows the blend branch");
    skeleton.m_bones = nullptr; // [TEMP] The fixture owns the stack bone.
}

void weakInterfaces()
{

    IgnorePredicator filter;
    filter.m_ignoredRoot = nullptr;
    filter.m_flags = 0x12345678;
    filter.m_ignoreSoldiers = false;
    ObjectPredicator* base = &filter;
    check(base->getFlags() == 0x12345678 && base->performCulling(nullptr),
          "ignore predicate exposes its mask and accepts culling");
    check(!filter.predicate(nullptr), "ignore predicate rejects the matching null root before flags");

    // [TEMP] These objects have process lifetime; normal teardown requires world registration.
    auto* itemTemplate = new ItemTemplate;
    itemTemplate->setItemType(7);
    itemTemplate->setTeam(2);
    const IObjectTemplate* templateInterface = itemTemplate;
    IObject* object = templateInterface->createObject();
    IItemObject* item = static_cast<IItemObject*>(object->queryInterface(IID_IItemObject));
    check(item && item->getItemType() == 7 && static_cast<Item*>(object)->getTeam() == 2,
          "item template factory creates an item carrying template type and team");
    filter.m_ignoredRoot = object;
    check(!filter.predicate(object), "ignore predicate rejects the object's root");
    filter.m_ignoredRoot = nullptr;
    filter.m_flags = 0;
    check(filter.predicate(object), "ignore predicate accepts an unrelated object with a zero mask");
    filter.m_flags = 0x80000000u;
    check(!filter.predicate(object), "ignore predicate rejects missing required flags");

    NullSoundEngine sound;
    sound.setSWReverb(1, 2, 3, 4, 5);
    check(sound.getListenerReverb() == 0, "null software reverb leaves listener reverb unchanged");
}

struct Armor : ArmorGLComp
{
    explicit Armor(ArmorGLCompTemplate* value) : ArmorGLComp(value) {}
    void use(std::map<int, DamageEffects*>* value) { m_wreckEffects = value; }
};

void wreckEffects()
{
    ArmorGLCompTemplate objectTemplate;
    Armor armor(&objectTemplate);
    check(!armor.getWreckEffect(1), "null wreck-effect table");
    std::map<int, DamageEffects*> effects;
    armor.use(&effects);
    check(!armor.getWreckEffect(0), "empty wreck-effect table");
    DamageEffects negative, zero, middle, highest;
    effects[-100] = &negative; effects[0] = &zero; effects[30] = &middle; effects[90] = &highest;
    check(armor.getWreckEffect(-100) == &negative && armor.getWreckEffect(0) == &zero,
          "nonpositive state exact match");
    check(armor.getWreckEffect(-1) == &zero && armor.getWreckEffect(INT_MIN) == &zero,
          "nonpositive state falls back to zero");
    check(armor.getWreckEffect(1) == &middle && armor.getWreckEffect(30) == &middle
          && armor.getWreckEffect(31) == &highest && armor.getWreckEffect(90) == &highest,
          "positive state selects least key greater than or equal to request");
    check(!armor.getWreckEffect(91) && !armor.getWreckEffect(INT_MAX), "state above top key has no effect");
    effects.erase(0);
    check(!armor.getWreckEffect(-1) && armor.getWreckEffect(-100) == &negative,
          "missing fallback does not select another negative key");
    effects.erase(-100); effects.erase(30);
    check(armor.getWreckEffect(1) == &highest, "single positive entry");
    effects.clear(); effects[-100] = &negative;
    check(!armor.getWreckEffect(1), "positive state above an entirely negative table");
}

struct Players : PlayerManager
{
    dice::hfe::world::IPlayer* local = nullptr;
    int reads = 0;
    dice::hfe::world::IPlayer* getLocalHumanPlayer() override { ++reads; return local; }
};
struct Player : PlayerBoundary
{
    IObject* vehicle = nullptr;
    mutable int reads = 0;
    IObject* getVehicle() const override { ++reads; return vehicle; }
    bool getIsAlive() const override { fixtureUnsupported("Player::getIsAlive"); }
    int getTeam() const override { fixtureUnsupported("Player::getTeam"); }
    int getSquadId() const override { fixtureUnsupported("Player::getSquadId"); }
    bool getIsSquadLeader() const override { fixtureUnsupported("Player::getIsSquadLeader"); }
    int getKit() const override { fixtureUnsupported("Player::getKit"); }
    int getChosenUnlockLevel(int, int) const override { fixtureUnsupported("Player::getChosenUnlockLevel"); }
    void setChosenUnlockLevel(int, int, int) override { fixtureUnsupported("Player::setChosenUnlockLevel"); }
    bool isUnlocked(int, int, int) override { fixtureUnsupported("Player::isUnlocked"); }
};
struct SeatTemplate : PlayerControlObjectTemplate
{
    void watch(int type) { m_targetObjectTypesToWatch.insert(type); }
};

int diagnosticPipe;
void observeDiagnostic(DebugType type, const std::string&, const std::string&, int line,
                       const std::string& function, const std::string& text,
                       const std::string& file, void*)
{
    const bool correct = type == DebugTypeError && function.empty()
        && file == "Game/Objects/Game/TargetObject.cpp"
        && ((line == 320 && text == "SingletonServer::getINametagManager()->addTouchItem(this);")
         || (line == 331 && text == "SingletonServer::getINametagManager()->removeItem(geom::TTTarget, this);"));
    const char result = correct ? 'y' : 'n';
    if (write(diagnosticPipe, &result, 1) != 1) std::_Exit(90);
}
void expectDiagnostic(TargetObject* target, bool add)
{
    int channel[2];
    if (pipe(channel)) fixtureUnsupported("pipe");
    const pid_t child = fork();
    if (child < 0) fixtureUnsupported("fork");
    if (!child)
    {
        close(channel[0]); diagnosticPipe = channel[1];
        const rlimit limit = {0,0}; setrlimit(RLIMIT_CORE, &limit);
        setDebugCallback(DebugTypeError, observeDiagnostic, nullptr);
        if (add) target->addToNametagManager(); else target->removeFromNametagManager();
        std::_Exit(91);
    }
    close(channel[1]);
    char observed = 0;
    const ssize_t count = read(channel[0], &observed, 1);
    close(channel[0]);
    int status = 0;
    if (waitpid(child, &status, 0) != child) fixtureUnsupported("waitpid");
    check(count == 1 && observed == 'y' && WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT,
          add ? "watched target emits original add diagnostic and aborts"
              : "target removal emits original diagnostic and aborts");
}

void targetDiagnostics()
{
    Players players;
    Player player;
    PlayerManager* previous = playerManager;
    playerManager = &players;
    // [TEMP] World objects have process lifetime here: their teardown requires ObjectManager registration.
    auto* targetTemplate = new TargetObjectTemplate;
    auto* target = new TargetObject(targetTemplate);
    target->addToNametagManager();
    check(players.reads == 1, "target add with no local player returns");
    players.local = &player;
    target->addToNametagManager();
    check(player.reads == 1, "target add with no vehicle returns");
    auto* ordinaryTemplate = new SimpleObjectTemplate;
    player.vehicle = new Object(ordinaryTemplate);
    target->addToNametagManager();
    check(player.reads == 2, "target add ignores non-seat template");
    auto* seat = new SeatTemplate;
    player.vehicle = new Object(seat);
    target->addToNametagManager();
    check(player.reads == 3, "target add ignores unwatched target type");
    seat->watch(2);
    expectDiagnostic(target, true);
    expectDiagnostic(target, false);
    turnOffAllDebug(DebugTypeError);
    target->addToNametagManager(); target->removeFromNametagManager();
    turnOnAllDebug(DebugTypeError);
    check(player.reads == 4, "filtered dedicated target diagnostics return");
    playerManager = previous;
}

void printAction()
{
    PlayerAction action;
    std::memset(&action, 0xA5, sizeof(action));
    unsigned char before[sizeof(action)]; std::memcpy(before, &action, sizeof(action));
    int channel[2];
    if (pipe(channel)) fixtureUnsupported("pipe");
    std::fflush(stdout);
    const int saved = dup(STDOUT_FILENO);
    if (saved < 0 || dup2(channel[1], STDOUT_FILENO) < 0) fixtureUnsupported("dup");
    close(channel[1]);
    action.print(); std::fflush(stdout);
    if (dup2(saved, STDOUT_FILENO) < 0) fixtureUnsupported("restore stdout");
    close(saved);
    char output;
    check(read(channel[0], &output, 1) == 0 && !std::memcmp(before, &action, sizeof(action)),
          "dedicated action print emits nothing and preserves every byte");
    close(channel[0]);
}
}

int main()
{
    shortNames(); poses(); relativeTransforms(); stagingQueueCapacity(); relativePoses(); weakInterfaces(); wreckEffects(); printAction(); targetDiagnostics();
    std::printf("game/animation helpers: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
