#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "What he throws": which way, and how hard.

#include "ThrowRules.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class WeaponInfo;

namespace brain {

enum ThrowAnswer { ThrowLooks, ThrowThere, ThrowNever };

// Whether what this weapon throws can end within `good` metres of `at`, from `from`, and `clear` metres away from there. It takes him some
// ticks to know: ask again until it is something else than ThrowLooks. He may have gone `slack` metres on meanwhile.
ThrowAnswer throwWays(Bot* bot, const WeaponInfo* weapon, const Vec3& from, const Vec3& at, float good, float clear, float slack);
// What he knows of it; 0: he has not asked.
const ThrowSearch* throwOf(Bot* bot);
void forgetThrows();                        // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
