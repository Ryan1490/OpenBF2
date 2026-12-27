// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose".

#include "CoverPose.h"

#include <cstdio>
#include <cstring>
#include <list>
#include <map>
#include <set>

#include "CoverRig.h"
// [CHOSEN, not recovered] Ryan1490/OpenBF2#22. Retain the old policy for comparison.
#ifndef BF2_ANIM_COVER_GRAPH
#define BF2_ANIM_COVER_GRAPH 1
#endif
#if BF2_ANIM_COVER_GRAPH
#include "CoverGraph.h"
#include "CoverExit.h"
#endif
#include "../../Common/OpenBF2Channel.h"
#include "../../IGameLogic.h"
#include "../../../Animation/BoneAnimation/BoneAnimation.h"
#include "../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../Core/System.h"
#include "../../../IO/File/FileManager.h"
#include "../../../IO/File/IFileSystem.h"
#include "../../../Math/Mat4.h"
#include "../../../Math/Quat.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectPredicator.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../IPlayer.h"

namespace dice {
namespace hfe {
namespace world { extern IBase* heightmapCluster; }          // Core/Globals.cpp
namespace coverpose {

namespace {

struct Kept
{
    Pose wanted;
    Told told = {0, 0, 0, 0, 0};            // what the clients know
    Shown shown;
#if BF2_ANIM_COVER_GRAPH
    Motion graph;
    ExitFeet feet;
#else
    double time = -1.0;                     // of the game, when it was last eased
#endif
    float ground[2] = {0.0f, 0.0f};         // how much higher it lies under his left and his right foot than under him
    float groundAt[5] = {1e9f, 0.0f, 0.0f, 0.0f, 0.0f};         // when he stood so
};

std::map<int, Kept>& all()
{
    static std::map<int, Kept>* const kept = new std::map<int, Kept>;
    return *kept;
}

std::vector<Told>& waiting()
{
    static std::vector<Told> told;
    return told;
}

std::set<int>& knowing()                    // the connections that have been told all there was when they came
{
    static std::set<int>* const known = new std::set<int>;
    return *known;
}

void sendTo(int connectionId, const std::vector<Told>& told)
{
    for (std::size_t from = 0; from < told.size(); from += kPosesAtOnce)
    {
        unsigned char message[52];
        openbf2_channel::serverSendCoverPoses(connectionId, message, writePoses(told, from, message));
    }
}

void send()
{
    std::vector<Told>& told = waiting();
    const std::vector<int> peers = openbf2_channel::serverPeers(openbf2_channel::CAP_COVER_POSE);
    for (std::size_t i = 0; i < peers.size(); ++i)
    {
        if (knowing().insert(peers[i]).second)
        {
            // He comes in the middle of it: everybody who stands at a wall already, with what has changed just now.
            std::vector<Told> everybody;
            for (std::map<int, Kept>::const_iterator it = all().begin(); it != all().end(); ++it)
                if (active(it->second.told))
                    everybody.push_back(it->second.told);
            sendTo(peers[i], everybody);
        }
        else
            sendTo(peers[i], told);
    }
    told.clear();
}

// ---- the clips

enum { ClipStandRight, ClipStandLeft, ClipKneelRight, ClipKneelLeft, kClips };

// That of the mod, else ours: openbf2_animations.zip beside the program, mounted at kOurs (BF2Engine::mountOwnArchives).
anim::BoneAnimation* clip(int which)
{
    static const char* const names[kClips] = {"3p_cover_stand_right.baf", "3p_cover_stand_left.baf", "3p_cover_crouch_right.baf", "3p_cover_crouch_left.baf"};
    static const char* const folders[] = {"Objects/Soldiers/Common/Animations/3P/", "openbf2_animations/"};
    static anim::BoneAnimation* clips[kClips];
    static bool read = false;
    for (int i = 0; !read && i < kClips; ++i)
        for (int k = 0; k < 2 && !clips[i]; ++k)
        {
            const std::string path = std::string(folders[k]) + names[i];
            if (!io::fileManager->fileExists(path))
                continue;                   // the reader of the game would end the program
            anim::BoneAnimation* const one = new anim::BoneAnimation;
            bool whole = one->load(path) && one->m_boneCount > rig::kBones;
            for (int bone = 0; whole && bone <= rig::kBones; ++bone)
            {
                const int id = bone < rig::kBones ? bone : rig::kGunBone;
                whole = id <= one->m_maxBoneId && one->m_boneIdToIndex[id] != 0xFFFF;
            }
            if (whole)
                clips[i] = one;
            else
                std::fprintf(stderr, "Cover: %s lacks bones, it needs 0 to 47 and 64\n", path.c_str());
        }
    if (!read && (!clips[0] || !clips[1] || !clips[2] || !clips[3]))
        std::fprintf(stderr, "Cover: a clip is missing (openbf2_animations.zip beside the program): nobody puts his back to a wall\n");
    read = true;
    return clips[which];
}

rig::M3 axesOf(const Mat4& m)
{
    const rig::M3 axes = {{m.m[0], m.m[1], m.m[2]}, {m.m[4], m.m[5], m.m[6]}, {m.m[8], m.m[9], m.m[10]}};
    return axes;
}
rig::V3 placeOf(const Mat4& m) { const rig::V3 at = {m.m[12], m.m[13], m.m[14]}; return at; }
void put(Mat4& m, const rig::M3& axes, const rig::V3& at)
{
    const float all[16] = {axes.x.x, axes.x.y, axes.x.z, 0.0f, axes.y.x, axes.y.y, axes.y.z, 0.0f, axes.z.x, axes.z.y, axes.z.z, 0.0f, at.x, at.y, at.z, 1.0f};
    std::memcpy(m.m, all, sizeof(all));
}

// How high the ground lies there, of what stays where it is, half a metre above `level` at the most.
float groundUnder(const Vec3& at, float level)
{
    const Vec3 from = {at.x, level + 0.5f, at.z}, to = {at.x, level - 0.5f, at.z}, down = {0.0f, -1.0f, 0.0f};
    Vec3 hit = {0.0f, 0.0f, 0.0f}, normal = {0.0f, 0.0f, 0.0f};
    float best = -1e9f, share = 0.0f;
    unsigned char material = 0;
    if (world::heightmapCluster && static_cast<world::IHeightmapCluster*>(world::heightmapCluster)->intersectRayInWorldCoords(from, to, hit, share, normal, material, true))
        best = hit.y;
    world::IgnorePredicator still;          // nobody's legs
    still.m_ignoredRoot = 0;
    still.m_flags = 0x100;
    still.m_ignoreSoldiers = true;
    world::IObject* object = 0;
    int part = 0;
    if (world::objectManager && world::objectManager->intersectLine(object, hit, normal, part, from, down, &still, true, false, false, true, 0) && normal.y > 0.6f)
        best = hit.y > best ? hit.y : best;
    return best < -1e8f ? level : best;
}

// His bones at that moment of a clip.
void bodyOf(anim::BoneAnimation& from, float time, rig::Body& body)
{
    rig::M3 hand = rig::kStraight;
    rig::V3 handAt = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i <= rig::kBones; ++i)
    {
        Quat turned = {0.0f, 0.0f, 0.0f, 1.0f};
        Vec3 at = {0.0f, 0.0f, 0.0f};
        from.getBonePose(i < rig::kBones ? i : rig::kGunBone, time, turned, at);
        Mat4 local;
        turned.toMat(local);
        const rig::M3 own = axesOf(local);
        const rig::V3 place = {at.x, at.y, at.z};
        if (i == 0)
        {
            body.r[0] = own;
            body.p[0] = place;
            continue;
        }
        const int parent = i < rig::kBones ? rig::parentOf(i) : rig::RightHand;
        const rig::M3 turn = rig::over(body.r[parent], own);
        const rig::V3 there = body.p[parent] + rig::out(body.r[parent], place);
        if (i < rig::kBones)
        {
            body.r[i] = turn;
            body.p[i] = there;
        }
        else
        {
            hand = turn;
            handAt = there;
        }
    }
    body.gunR = hand;
    body.gunP = handAt;
}

} // namespace

// Whether everybody who plays sees it: else he would aim at a head that is not where the server has it.
bool seenByAll()
{
    static double asked = -1.0;
    static bool seen = true;
    const double time = WorldPref::getWorldTime();
    if (time >= asked && time < asked + 1.0)
        return seen;
    asked = time;
    seen = true;
    if (!world::playerManager)
        return seen;
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end() && seen; ++it)
    {
        world::IPlayer* const one = *it;
        if (one && !one->getIsAIPlayer() && one != world::playerManager->getLocalHumanPlayer())
            seen = (openbf2_channel::serverClientCapabilities(one->getId()) & openbf2_channel::CAP_COVER_POSE) != 0;
    }
    return seen;
}

void set(int playerId, const Pose& pose)
{
    static double sentAt = -1.0;
    const double time = WorldPref::getWorldTime();
    if (time > sentAt + 0.03 || time < sentAt)
    {
        send();                             // those of the frame before, together
        sentAt = time;
    }
    const Pose wanted = !seenByAll() ? Pose() : hasClips() ? pose : withoutClips(pose);
    const Told now = told(playerId, wanted);
    const std::map<int, Kept>::iterator has = all().find(playerId);
    if (has == all().end() && !active(now))
        return;
    Kept& kept = has == all().end() ? all()[playerId] : has->second;
    kept.wanted = poseFrom(now);            // as the clients have it
    if (now.same(kept.told))
        return;
    kept.told = now;
    waiting().push_back(now);
}

void forgetPeer(int connectionId) { knowing().erase(connectionId); }

void forget(int playerId) { all().erase(playerId); }

void forgetAll()
{
    all().clear();
    waiting().clear();
    knowing().clear();
}

void receive(const void* payload)
{
    std::vector<Told> told;
    if (!payload || (gameLogic && gameLogic->isServer()) || !readPoses(static_cast<const unsigned char*>(payload), told))
        return;
    for (std::size_t i = 0; i < told.size(); ++i)
        all()[told[i].player].wanted = poseFrom(told[i]);
}

bool hasClips() { return clip(ClipStandRight) && clip(ClipStandLeft) && clip(ClipKneelRight) && clip(ClipKneelLeft); }

bool shows(int playerId, bool down)
{
    if (all().empty())
        return false;
    const std::map<int, Kept>::iterator has = all().find(playerId);
    if (has == all().end())
        return false;
    Kept& kept = has->second;
    const double time = WorldPref::getWorldTime();
#if BF2_ANIM_COVER_GRAPH
    const double previous = kept.graph.stamp;
    kept.graph.advance(kept.shown, hasClips() ? kept.wanted : withoutClips(kept.wanted), down, time);
    if (kept.graph.stamp < previous)
        kept.feet = ExitFeet{};
    if (kept.shown.none())
    {
        if (kept.feet.follows(kept.graph.stamp))
            return true;
        kept.feet = ExitFeet{};
        return false;
    }
#else
    const float passed = kept.time < 0.0 || time < kept.time || time - kept.time > 1.0 ? 1.0f : static_cast<float>(time - kept.time);
    kept.time = time;
    kept.shown.go(hasClips() ? kept.wanted : withoutClips(kept.wanted), down, passed);
#endif
    return !kept.shown.none();
}

float leanOf(int playerId)
{
    if (all().empty())
        return 0.0f;
    const std::map<int, Kept>::const_iterator has = all().find(playerId);
    return has == all().end() ? 0.0f : has->second.shown.lean.at;
}

void lay(int playerId, anim::Skeleton& skeleton, const Mat4& mine, const float looks[3])
{
    const std::map<int, Kept>::iterator has = all().find(playerId);
    const int count = skeleton.m_boneCount;
    if (has == all().end() || !skeleton.m_boneTemplates || !skeleton.m_transforms || count <= rig::kGunBone || count > 128
        || skeleton.m_boneTemplates[rig::Head].m_parentIndex != rig::Neck
        || skeleton.m_boneTemplates[rig::RightHand].m_parentIndex != rig::RightHand - 1 || skeleton.m_boneTemplates[rig::kGunBone].m_parentIndex != rig::RightHand)
        return;                             // another skeleton than that of the game: as its animations have it
    for (int i = 1; i < rig::kBones; ++i)
        if (skeleton.m_boneTemplates[i].m_parentIndex != rig::parentOf(i))
            return;
    Kept& kept = has->second;
    const Shown& shown = kept.shown;
    Mat4 before[128];
    std::memcpy(before, skeleton.m_transforms, sizeof(Mat4) * static_cast<std::size_t>(count));
    rig::Body body;
    for (int i = 0; i < rig::kBones; ++i)
    {
        body.r[i] = axesOf(before[i]);
        body.p[i] = placeOf(before[i]);
    }
    body.gunR = axesOf(before[rig::kGunBone]);
    body.gunP = placeOf(before[rig::kGunBone]);
#if BF2_ANIM_COVER_GRAPH
    if (!shown.none())
        rig::lean(body, shown.lean.at, std::fabs(shown.lean.speed) * .30f);
#else
    rig::lean(body, shown.lean.at);
#endif
    const float wall = rig::held(shown.wall.at, 0.0f, 1.0f), arms = rig::held(shown.arms.at, 0.0f, 1.0f);
    if (!shown.none() && (wall > 0.002f || arms > 0.002f) && hasClips())
    {
#if BF2_ANIM_COVER_GRAPH
        const float time = static_cast<float>(kept.graph.stamp) + 1.7f * static_cast<float>(playerId);
#else
        const float time = static_cast<float>(WorldPref::getWorldTime()) + 1.7f * static_cast<float>(playerId);
#endif
        rig::Body there, down, both;
        const float knees = rig::held(shown.knees.at, 0.0f, 1.0f);
#if BF2_ANIM_COVER_GRAPH
        if (knees <= .002f || knees >= .998f)
            kept.graph.crouch.locked = false;
#endif
        if (knees < 0.998f)
            bodyOf(*clip(shown.right ? ClipStandRight : ClipStandLeft), time, there);
        if (knees > 0.002f)
        {
            bodyOf(*clip(shown.right ? ClipKneelRight : ClipKneelLeft), time, down);
            if (knees < 0.998f)
            {
#if BF2_ANIM_COVER_GRAPH
                rig::blend(there, down, knees, knees, both, &kept.graph.crouch);
#else
                rig::blend(there, down, knees, knees, both);
#endif
                there = both;
            }
            else
                there = down;
        }
        // The wall faces that way, seen from him; his body goes back to it. The ground is a metre below the middle of a soldier.
        const rig::V3 faces = {std::cos(shown.angle), 0.0f, std::sin(shown.angle)};
        const rig::V3 seen = rig::in(axesOf(mine), faces);
        const float angle = std::atan2(seen.x, seen.z);
        rig::V3 by = {-std::sin(angle) * shown.back(), -1.0f, -std::cos(angle) * shown.back()};
        rig::place(there, angle, by);
        // Looked at when he comes to it, and again when he has moved.
        const float stands[5] = {mine.m[12], mine.m[13], mine.m[14], shown.angle, (shown.right ? 2.0f : 0.0f) + (knees > 0.5f ? 1.0f : 0.0f)};
        bool same = true;
        for (int i = 0; i < 5; ++i)
            same = same && std::fabs(stands[i] - kept.groundAt[i]) < 0.04f;
        if (!same)
        {
            std::memcpy(kept.groundAt, stands, sizeof(stands));
            const float level = mine.m[13] - 1.0f;
            for (int k = 0; k < 2; ++k)
            {
                const rig::V3 foot = rig::out(axesOf(mine), there.p[k == 0 ? rig::LeftFoot + 1 : rig::RightFoot + 1]) + placeOf(mine);
                const Vec3 at = {foot.x, foot.y, foot.z};
                kept.ground[k] = rig::held(groundUnder(at, level) - level, -0.3f, 0.35f);
            }
        }
#if BF2_ANIM_COVER_GRAPH
        kept.graph.followGround(kept.ground[0], kept.ground[1]);
        rig::standOn(there, kept.graph.floor[0].at, kept.graph.floor[1].at, .0001f);
        const rig::Body from = body;
        rig::blend(from, there, wall, arms, body, &kept.graph.step, kept.graph.weightShift());
#else
        rig::standOn(there, kept.ground[0], kept.ground[1]);
        const rig::Body from = body;
        rig::blend(from, there, wall, arms, body);
#endif
        const rig::V3 at = {looks[0], looks[1], looks[2]};
#if BF2_ANIM_COVER_GRAPH
        rig::look(body, rig::in(axesOf(mine), at), wall, &kept.graph.gaze);
#else
        rig::look(body, rig::in(axesOf(mine), at), wall);
#endif
    }
#if BF2_ANIM_COVER_GRAPH
    kept.feet.apply(body, kept.graph.stamp, wall, shown.lean.at, arms);
#endif
    for (int i = 0; i < count; ++i)
    {
        if (i < rig::kBones)
        {
            put(skeleton.m_transforms[i], body.r[i], body.p[i]);
            continue;
        }
        const int parent = skeleton.m_boneTemplates[i].m_parentIndex;
        if (parent < 0 || parent >= i)
            continue;
        const rig::M3 old = axesOf(before[parent]), now = axesOf(skeleton.m_transforms[parent]);
        const rig::V3 at = rig::in(old, placeOf(before[i]) - placeOf(before[parent]));
        put(skeleton.m_transforms[i], rig::over(now, rig::within(old, axesOf(before[i]))), placeOf(skeleton.m_transforms[parent]) + rig::out(now, at));
    }
}

} // namespace coverpose
} // namespace hfe
} // namespace dice
