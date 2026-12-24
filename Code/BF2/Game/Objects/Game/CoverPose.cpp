// [CHOSEN, not recovered] docs/bot-soldiers.md, "The pose".

#include "CoverPose.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "CoverPoseRules.h"
#include "../../Common/OpenBF2Channel.h"
#include "../../IGameLogic.h"
#include "../../../Core/System.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../IPlayer.h"

#include <list>

namespace dice {
namespace hfe {
namespace coverpose {

namespace {

struct Kept
{
    Pose wanted;
    Told told = {0, 0, 0, 0};               // what the clients know
    Eased lean, gun, hips;
    double time = -1.0;                     // of the game, when it was last eased
};

// The poses of soldiers are worked out side by side (docs/jobs.md), each entry by one of them alone; entries come and go only
// on the thread of the game, before or after.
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

void send()
{
    std::vector<Told>& told = waiting();
    const std::vector<int> peers = told.empty() ? std::vector<int>() : openbf2_channel::serverPeers(openbf2_channel::CAP_COVER_POSE);
    for (std::size_t from = 0; !peers.empty() && from < told.size(); from += kPosesAtOnce)
    {
        unsigned char message[52];
        const unsigned int size = writePoses(told, from, message);
        for (std::size_t i = 0; i < peers.size(); ++i)
            openbf2_channel::serverSendCoverPoses(peers[i], message, size);
    }
    told.clear();
}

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

// BF2_COVER_POSE="lean gun hips;lean gun hips;...": everybody holds these on this machine, one each in turn, to look at them.
const Pose* shown(int playerId)
{
    static std::vector<Pose> poses;
    static bool read = false;
    for (const char* text = read ? 0 : std::getenv("BF2_COVER_POSE"); text; text = std::strchr(text, ';') ? std::strchr(text, ';') + 1 : 0)
    {
        Pose pose;
        if (std::sscanf(text, "%f %f %f", &pose.lean, &pose.gun, &pose.hips) == 3)
            poses.push_back(pose);
    }
    read = true;
    return poses.empty() ? 0 : &poses[static_cast<std::size_t>(playerId) % poses.size()];
}

} // namespace

void set(int playerId, const Pose& pose)
{
    static double sentAt = -1.0;
    const double time = WorldPref::getWorldTime();
    if (time > sentAt + 0.03 || time < sentAt)
    {
        send();                             // those of the frame before, together
        sentAt = time;
    }
    const Pose wanted = seenByAll() ? pose : Pose();
    const Told told = {static_cast<unsigned char>(playerId), packed(wanted.lean), packed(wanted.gun), packed(wanted.hips)};
    const bool none = told.lean == 0 && told.gun == 0 && told.hips == 0;
    const std::map<int, Kept>::iterator has = all().find(playerId);
    if (has == all().end() && none)
        return;
    Kept& kept = has == all().end() ? all()[playerId] : has->second;
    kept.wanted = wanted;
    if (told.lean == kept.told.lean && told.gun == kept.told.gun && told.hips == kept.told.hips)
        return;
    kept.told = told;
    waiting().push_back(told);
}

void forget(int playerId)
{
    const std::map<int, Kept>::iterator has = all().find(playerId);
    if (has != all().end())
        has->second.wanted = Pose();
}

void forgetAll()
{
    all().clear();
    waiting().clear();
}

void receive(const void* payload)
{
    std::vector<Told> told;
    if (!payload || (gameLogic && gameLogic->isServer()) || !readPoses(static_cast<const unsigned char*>(payload), told))
        return;
    for (std::size_t i = 0; i < told.size(); ++i)
    {
        Kept& kept = all()[told[i].player];
        kept.wanted.lean = unpacked(told[i].lean);
        kept.wanted.gun = unpacked(told[i].gun);
        kept.wanted.hips = unpacked(told[i].hips);
    }
}

bool turnsOf(int playerId, float yawDegrees, Turns& turns)
{
    static Kept posing[256];
    const Pose* const always = playerId >= 0 && playerId < 256 ? shown(playerId) : 0;
    const std::map<int, Kept>::iterator has = all().find(playerId);
    if (has == all().end() && !always)
        return false;
    Kept& kept = always ? posing[playerId] : has->second;
    if (always)
        kept.wanted = *always;
    const double time = WorldPref::getWorldTime();
    const float passed = kept.time < 0.0 || time < kept.time || time - kept.time > 1.0 ? 1.0f : static_cast<float>(time - kept.time);
    kept.time = time;
    kept.lean.go(kept.wanted.lean, passed, 11.0f);
    kept.gun.go(kept.wanted.gun, passed, 8.0f);
    kept.hips.go(kept.wanted.hips, passed, 6.5f);
    if (kept.lean.rests(0.0f) && kept.gun.rests(0.0f) && kept.hips.rests(0.0f))
        return false;
    // The bones take a turn about the axes of the soldier: x to his right, y up, z ahead.
    const float hips = kept.hips.at * kHipDegrees;
    Mat4 back = Mat4::getIdentity(), roll = Mat4::getIdentity();
    setRotateYDeg(turns.root, hips);
    turns.root.m[12] = kept.lean.at * kHipShift;
    turns.root.m[13] = 0.0f;
    turns.root.m[14] = 0.0f;
    setRotateYDeg(back, -hips / 3.0f);      // his spine turns back what his hips have turned
    setRotateZDeg(roll, kept.lean.at * kLeanDegrees / 3.0f);
    turns.spine = Mat4::getIdentity();
    turns.spine.rotMult(back, roll);
    setRotateZDeg(turns.head, -kept.lean.at * kLeanDegrees * 0.45f);
    // Both arms about the line from shoulder to shoulder: his hands stay on the gun, whatever gun it is.
    const float raised = kept.gun.at >= 0.0f ? -kept.gun.at * kGunUp : -kept.gun.at * kGunDown;
    Mat4 out = Mat4::getIdentity(), lift = Mat4::getIdentity(), in = Mat4::getIdentity(), half = Mat4::getIdentity();
    setRotateYDeg(out, -yawDegrees);
    setRotateXDeg(lift, raised);
    setRotateYDeg(in, yawDegrees);
    half.rotMult(out, lift);
    turns.arms = Mat4::getIdentity();
    turns.arms.rotMult(half, in);
    return true;
}

} // namespace coverpose
} // namespace hfe
} // namespace dice
