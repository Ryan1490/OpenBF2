#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "At arm's length": he turns onto a man close by himself, and shoots. The fire plan of the original waits for an aim
// that he never gets at somebody who moves four metres from him.

struct Vec3;

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class Information;

namespace brain {

bool fightsClose(BotMain* bot, Information* own, bool blind, double time);     // there is one, and he has something to shoot with
bool closeLook(Bot* bot, Vec3& direction);
int closeWeapon(Bot* bot);                  // the one to take, -1: he has it in his hands
void worksClose(Bot* bot, bool fights);     // the trigger
void forgetClose();

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
