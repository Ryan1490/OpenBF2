#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Inside a house": in a room each door and each window has one of them beside it, his back to the wall.

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class Information;

namespace brain {

struct RoomPost
{
    Vec3 stand = {0.0f, 0.0f, 0.0f};        // beside it, inside
    Vec3 beyond = {0.0f, 0.0f, 0.0f};       // three metres out of it: what he hides from there
    bool door = false;                      // one walks through it
};

struct RoomWish
{
    Vec3 look = {0.0f, 0.0f, 0.0f};         // where his task has him look
    Vec3 centre = {0.0f, 0.0f, 0.0f};       // he stays within so many metres of it, 0: wherever
    float within = 0.0f;
};

enum RoomAnswer { RoomNone, RoomTaken, RoomPosted };        // no room; a room, and nothing for him to do there; a post

RoomAnswer findPost(BotMain* bot, Information* own, const RoomWish& wish, double time, RoomPost& post);
// A place in a house for him, `within` metres of `centre` and no more than `reach` from where he is. The houses about `objective` are looked for once, a little every frame.
bool houseFor(BotMain* bot, Information* own, const Vec3& objective, const Vec3& centre, float within, float reach, double time, Vec3& out);
bool isInHouse(BotMain* bot, const Vec3& at, double time);              // in the one that he went into
void searchHouses(Information* own);        // this frame's share
void leavesRoom(Bot* bot);
void forgetRooms();                         // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
