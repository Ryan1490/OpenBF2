#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: BotStats.log, how soldiers behave under either system.
//   aiSettings.setBrain Observer.active 1
// It only measures: unlike the brain it knows where everyone is, and nothing reads its figures.

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotBehaviour;
class BotMain;

namespace brain {

void observe(BotMain* bot, BotBehaviour* const* behaviours, int count);      // at each decision of a bot
// What a wall does for them: how often they leaned on one, how long it took them, how often they left it and came back within 3 s.
struct WallStats { int times = 0, again = 0; double waited = 0.0, seconds = 0.0; };
WallStats& wallStats(int side);
void observeWay(BotMain* bot);               // every frame: how often he turns back
void observeShot(Bot* bot, bool hit);        // a bullet that hit him, or passed within 10 m
void observeBlast(const Vec3& at, float radius);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
