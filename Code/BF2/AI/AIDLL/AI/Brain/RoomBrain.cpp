// [CHOSEN, not recovered] docs/bot-brain.md, "Inside a house".

#include "RoomBrain.h"

#include <algorithm>
#include <cstdio>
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
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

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

const float kCell = 3.0f, kWide = 48.0f;    // metres between two looks, and from the objective
const float kFloors[] = {0.4f, 3.5f, 6.5f}; // above the ground
const int kFloorCount = sizeof(kFloors) / sizeof(kFloors[0]), kAcross = 2 * static_cast<int>(kWide / kCell) + 1;

struct Houses
{
    Vec3 middle = {0.0f, 0.0f, 0.0f}, ground = {0.0f, 0.0f, 0.0f};
    int step = 0;
    bool done = false;
    std::vector<Vec3> rooms;
};
std::vector<Houses> quarters;
double searched = -1.0;

struct Claim
{
    int side = 0;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    double until = -1.0;
};
std::map<unsigned int, Claim> claims;       // by bot

} // namespace

RoomAnswer findPost(BotMain* bot, Information* own, const RoomWish& wish, double time, RoomPost& post)
{
    const Tuning& t = tuning();
    if (!(t.Room_posts > 0.0f))
        return RoomNone;
    const unsigned int id = bot->getBotId();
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
    {
        if (sayDue(0x700B0000u | id, 30.0))
            say(LogBot, "bot %u: room: a roof, but too few walls to be one", id);
        return RoomNone;
    }
    std::vector<Gap> gaps;
    findGaps(metres, gaps);
    // Five degrees are 40 cm at 5 m: with an edge that wrong he stands in the door. Closer to it by halves.
    const auto edgeAt = [&](int wall, int free, float& x, float& z) {
        float in = gapAngle(wall), out = gapAngle(free), far = metres[(wall % kRoomRays + kRoomRays) % kRoomRays];
        for (int half = 0; half < 5; ++half)
        {
            const float angle = 0.5f * (in + out);
            const Vec3 to = {eyes.x + std::cos(angle) * kRoomReach, eyes.y, eyes.z + std::sin(angle) * kRoomReach};
            Vec3 hit = to;
            const float reach = hitsBefore(eyes, to, own->getAIObject(), hit) ? flat(eyes, hit) : kRoomReach;
            if (std::fabs(reach - far) < 0.5f)
            {
                in = angle;
                far = reach;
            }
            else
                out = angle;
        }
        x = std::cos(in) * far;
        z = std::sin(in) * far;
    };
    for (std::size_t i = 0; i < gaps.size(); ++i)
    {
        float ax = 0.0f, az = 0.0f, bx = 0.0f, bz = 0.0f;
        edgeAt(gaps[i].first, gaps[i].first + 1, ax, az);
        edgeAt(gaps[i].last, gaps[i].last - 1, bx, bz);
        setGap(gaps[i], ax, az, bx, bz);
    }

    const Clue* const clue = clueFor(bot, true);
    FootNavigator feet(own);
    float best = 0.0f;
    int others = 0, noFloor = 0, tooFar = 0, outside = 0, behind = 0, full = 0;
    bool beside = true;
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
        bool found = false;
        // The nearer side of it first; and where the wall does not hide him, a little further along it.
        for (int turn = 0; turn < 6; ++turn)
        {
            float x = 0.0f, z = 0.0f, ox = 0.0f, oz = 0.0f;
            besideGap(gap, 1.0f, x, z);
            besideGap(gap, -1.0f, ox, oz);
            if ((x * x + z * z > ox * ox + oz * oz) != (turn % 2 == 1))
            {
                x = ox;
                z = oz;
            }
            const float dx = x - gap.middleX, dz = z - gap.middleZ, along = dx * -gap.outZ + dz * gap.outX, more = 0.35f * (turn / 2) * (along < 0.0f ? -1.0f : 1.0f);
            const float in = 0.15f * (turn / 2);        // the floor of the mesh ends a little before the wall
            x += -gap.outZ * more - gap.outX * in;
            z += gap.outX * more - gap.outZ * in;
            Vec3 to = {at.x + x, at.y, at.z + z};
            const Vec3 wanted = to;
            const bool floor = feet.settle(at, to) && flat(to, wanted) < 0.8f && std::fabs(to.y - at.y) < 0.8f;
            const bool far = flat(at, wanted) > t.Room_within, away = wish.within > 0.0f && flat(wanted, wish.centre) > wish.within + 2.0f;
            const bool hidden = floor && !clearLine(eyes, above(to, kLooks), own->getAIObject());
            noFloor += floor ? 0 : 1;
            tooFar += far ? 1 : 0;
            outside += away ? 1 : 0;
            behind += hidden ? 1 : 0;
            if (!floor || far || away || hidden)
                continue;
            if (clearLine(above(beyond, kEyes), above(to, 1.6f), own->getAIObject()))
                continue;                   // whoever stands out there sees him
            bool free = true;
            for (std::map<unsigned int, Guard>::const_iterator it = guards.begin(); it != guards.end() && free; ++it)
                free = it->first == id || time >= it->second.until || flat(it->second.stand, to) > 0.9f;
            full += free ? 0 : 1;
            if (!free)
                continue;
            found = true;
            beside = true;
            best = worth;
            others = watched;
            post.stand = to;
            post.beyond = beyond;
            post.door = door;
            middle = where;
            break;
        }
        // No room beside it: he keeps his eyes on it from where he is, if nothing better comes.
        if (!found && worth * 0.5f > best)
        {
            best = worth * 0.5f;
            beside = false;
            others = watched;
            post.stand = at;
            post.beyond = beyond;
            post.door = door;
            middle = where;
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
    {
        char why[96] = "";
        if (!beside)
            std::snprintf(why, sizeof(why), " (%d no floor, %d too far, %d off his ground, %d behind a wall, %d taken)", noFloor, tooFar, outside, behind, full);
        say(LogBot, "bot %u: room: %d openings, takes the %s at %.1f/%.1f, %s %.1f/%.1f, %.1f m from here%s%s%s", id, static_cast<int>(gaps.size()),
            post.door ? "door" : "window", middle.x, middle.z, beside ? "stands beside it at" : "watches it from", post.stand.x, post.stand.z, flat(at, post.stand),
            others ? ", with another one" : "", clue && time - clue->heard.last < 6.0 ? ", hears steps" : "", why);
    }
    return RoomPosted;
}

void searchHouses(Information* own)
{
    const double time = now();
    if (time == searched || !own || !MeshNavigator::serves())
        return;
    searched = time;
    std::size_t which = 0;
    while (which < quarters.size() && quarters[which].done)
        ++which;
    if (which == quarters.size())
        return;
    Houses& one = quarters[which];
    const int all = kAcross * kAcross * kFloorCount;
    const IAITerrain* const terrain = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    for (int asked = 0; asked < 40 && one.step < all; ++one.step)
    {
        const int cell = one.step / kFloorCount;
        const float x = (cell % kAcross - kAcross / 2) * kCell, z = (cell / kAcross - kAcross / 2) * kCell;
        if (x * x + z * z > kWide * kWide)
            continue;
        ++asked;
        Vec3 on = {one.ground.x + x, 0.0f, one.ground.z + z};
        on.y = terrain->getTerrainAltitude(on.x, on.z) + kFloors[one.step % kFloorCount];
        bool walks = false;
        if (!MeshNavigator::floorAt(one.ground, on, 1.4f, 1.6f, 1.6f, walks) || !walks || isWet(on, 0.2f))
            continue;
        bool twin = false;
        for (std::size_t i = 0; i < one.rooms.size() && !twin; ++i)
            twin = flat(one.rooms[i], on) < 2.0f && std::fabs(one.rooms[i].y - on.y) < 1.5f;
        if (!twin && one.rooms.size() < 120 && isShelter(on))
            one.rooms.push_back(on);
    }
    if (one.step < all)
        return;
    one.done = true;
    say(LogSquad, "houses around %.0f/%.0f: %d places in them", one.middle.x, one.middle.z, static_cast<int>(one.rooms.size()));
}

bool houseFor(BotMain* bot, Information* own, const Vec3& objective, const Vec3& centre, float within, float reach, double time, Vec3& out)
{
    if (!MeshNavigator::serves())
        return false;
    std::size_t which = 0;
    while (which < quarters.size() && flat(quarters[which].middle, objective) > 12.0f)
        ++which;
    if (which == quarters.size())
    {
        if (quarters.size() >= 24)
            quarters.erase(quarters.begin());
        Houses one;
        one.middle = one.ground = objective;
        one.done = !MeshNavigator().settle(standsAt(own), one.ground);
        quarters.push_back(one);
        return false;
    }
    const Houses& one = quarters[which];
    if (!one.done)
        return false;
    const Vec3 at = standsAt(own);
    const unsigned int id = bot->getBotId();
    FootNavigator feet(own);
    float best = 0.0f;
    for (std::size_t i = 0; i < one.rooms.size(); ++i)
    {
        const Vec3& room = one.rooms[i];
        const float away = flat(at, room);
        if (flat(room, centre) > within || away > reach)
            continue;
        int others = 0;
        bool free = true;
        for (std::map<unsigned int, Claim>::const_iterator it = claims.begin(); it != claims.end() && free; ++it)
        {
            if (it->first == id || time >= it->second.until || it->second.side != bot->getSide() || std::fabs(it->second.at.y - room.y) > 1.5f)
                continue;
            const float beside = flat(it->second.at, room);
            free = beside > 1.8f;
            others += beside < 7.0f ? 1 : 0;
        }
        // Two or three to a room, no more; the near one before the far one.
        const float worth = (free && others < 3 ? 1.0f : 0.0f) * (1.0f - 0.6f * away / std::max(reach, 1.0f)) * (0.8f + 0.4f * chance(id, static_cast<unsigned int>(i), 181));
        if (worth <= best || !feet.reaches(at, room))
            continue;
        best = worth;
        out = room;
    }
    if (!(best > 0.0f))
        return false;
    Claim& claim = claims[id];
    claim.side = bot->getSide();
    claim.at = out;
    claim.until = time + 25.0;
    say(LogBot, "bot %u: room: goes into a house at %.1f/%.1f/%.1f, %.0f m from here, %.0f m from %.0f/%.0f", id, out.x, out.y, out.z, flat(at, out), flat(out, objective),
        objective.x, objective.z);
    return true;
}

bool isInHouse(BotMain* bot, const Vec3& at, double time)
{
    const std::map<unsigned int, Claim>::const_iterator it = claims.find(bot->getBotId());
    return it != claims.end() && time < it->second.until + 30.0 && flat(it->second.at, at) < 7.0f && std::fabs(it->second.at.y - at.y) < 1.5f && isShelter(at);
}

void leavesRoom(Bot* bot) { guards.erase(bot->getBotId()); }

void forgetRooms()
{
    guards.clear();
    claims.clear();
    quarters.clear();
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
