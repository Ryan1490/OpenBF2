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
void observeWay(BotMain* bot);               // every frame: how often he turns back
void observeShot(Bot* bot, bool hit);        // a bullet that hit him, or passed within 10 m
void observeBlast(const Vec3& at, float radius);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
