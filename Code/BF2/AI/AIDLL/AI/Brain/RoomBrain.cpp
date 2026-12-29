// [CHOSEN, not recovered] docs/bot-brain.md, "Inside a house".

#include "RoomBrain.h"

#include <algorithm>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "EarBrain.h"
#include "MeshNavigator.h"
#include "RoomRules.h"
#include "ToolUse.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kLooks = 1.3f;                  // metres above the floor: over tables, through windows

struct Guard
{
    int side = 0;
    Vec3 gap = {0.0f, 0.0f, 0.0f}, stand = {0.0f, 0.0f, 0.0f};
    double until = -1.0;
};
std::map<unsigned int, Guard> guards;       // by bot

} // namespace

RoomAnswer findPost(BotMain* bot, Information* own, const RoomWish& wish, double time, RoomPost& post)
{
    const Tuning& t = tuning();
    if (!(t.Room_posts > 0.0f))
        return RoomNone;
    const Vec3 at = standsAt(own), eyes = above(at, kLooks);
    if (clearLine(above(at, 1.8f), above(at, 9.0f), own->getAIObject()))
        return RoomNone;                    // the sky over him: the one look that most of them take
    std::vector<float> metres(kRoomRays, kRoomReach);
    for (int i = 0; i < kRoomRays; ++i)
    {
        const Vec3 to = {eyes.x + std::cos(gapAngle(i)) * kRoomReach, eyes.y, eyes.z + std::sin(gapAngle(i)) * kRoomReach};
        Vec3 hit = to;
        if (hitsBefore(eyes, to, own->getAIObject(), hit))
            metres[i] = flat(eyes, hit);
    }
    if (!isRoom(true, metres))
        return RoomNone;
    std::vector<Gap> gaps;
    findGaps(metres, gaps);

    const unsigned int id = bot->getBotId();
    const Clue* const clue = clueFor(bot, true);
    FootNavigator feet(own);
    float best = 0.0f;
    int others = 0;
    Vec3 middle = at;
    for (std::size_t i = 0; i < gaps.size(); ++i)
    {
        const Gap& gap = gaps[i];
        const Vec3 where = {at.x + gap.middleX, at.y, at.z + gap.middleZ};
        const Vec3 beyond = {where.x + gap.outX * 3.0f, at.y, where.z + gap.outZ * 3.0f};
        int watched = 0;
        bool mine = false;
        for (std::map<unsigned int, Guard>::const_iterator it = guards.begin(); it != guards.end(); ++it)
            if (time < it->second.until && it->second.side == bot->getSide() && flat(it->second.gap, where) < 1.4f && std::fabs(it->second.gap.y - where.y) < 1.5f)
            {
                mine = mine || it->first == id;
                watched += it->first == id ? 0 : 1;
            }
        const bool door = MeshNavigator::isOpen(at, beyond) || feet.reaches(at, beyond) && MeshNavigator::isOpen({where.x - gap.outX * 0.6f, at.y, where.z - gap.outZ * 0.6f}, beyond);
        float heard = 0.0f;
        if (clue && time - clue->heard.last < 6.0)
        {
            const float x = clue->place.x - where.x, z = clue->place.z - where.z, away = std::max(std::sqrt(x * x + z * z), 0.5f);
            heard = away < 25.0f ? (x * gap.outX + z * gap.outZ) / away : 0.0f;
        }
        // Of two that are alike, the one that his task has him look to.
        const float lx = wish.look.x - at.x, lz = wish.look.z - at.z, length = std::sqrt(lx * lx + lz * lz);
        const float faces = length > 3.0f ? (lx * gap.outX + lz * gap.outZ) / length : 0.0f;
        const float worth = gapWorth(door, watched, heard, flat(at, where)) * (1.0f + 0.25f * faces) * (mine ? 1.3f : 1.0f);
        if (worth <= best)
            continue;
        for (int turn = 0; turn < 2; ++turn)
        {
            // The nearer side of it first.
            float x = 0.0f, z = 0.0f, ox = 0.0f, oz = 0.0f;
            besideGap(gap, 1.0f, x, z);
            besideGap(gap, -1.0f, ox, oz);
            if ((x * x + z * z > ox * ox + oz * oz) != (turn == 1))
            {
                x = ox;
                z = oz;
            }
            Vec3 to = {at.x + x, at.y, at.z + z};
            const Vec3 wanted = to;
            if (!feet.settle(at, to) || flat(to, wanted) > 0.6f || std::fabs(to.y - at.y) > 0.8f || flat(at, to) > t.Room_within
                || (wish.within > 0.0f && flat(to, wish.centre) > wish.within) || !clearLine(eyes, above(to, kLooks), own->getAIObject()))
                continue;
            bool free = true;
            for (std::map<unsigned int, Guard>::const_iterator it = guards.begin(); it != guards.end() && free; ++it)
                free = it->first == id || time >= it->second.until || flat(it->second.stand, to) > 0.9f;
            if (!free)
                continue;
            best = worth;
            others = watched;
            post.stand = to;
            post.beyond = beyond;
            post.door = door;
            middle = where;
            break;
        }
    }
    if (!(best > 0.0f))
    {
        if (sayDue(0x700A0000u | id, 20.0))
            say(LogBot, "bot %u: room: %d openings, no post for him", id, static_cast<int>(gaps.size()));
        return RoomTaken;
    }
    Guard& guard = guards[id];
    const bool other = time >= guard.until || flat(guard.gap, middle) > 1.4f;
    guard.side = bot->getSide();
    guard.gap = middle;
    guard.stand = post.stand;
    guard.until = time + 12.0;
    if (other)
        say(LogBot, "bot %u: room: %d openings, takes the %s at %.1f/%.1f, stands beside it at %.1f/%.1f, %.1f m from here%s%s", id, static_cast<int>(gaps.size()),
            post.door ? "door" : "window", middle.x, middle.z, post.stand.x, post.stand.z, flat(at, post.stand), others ? ", with another one" : "",
            clue && time - clue->heard.last < 6.0 ? ", hears steps" : "");
    return RoomPosted;
}

void leavesRoom(Bot* bot) { guards.erase(bot->getBotId()); }

void forgetRooms() { guards.clear(); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
