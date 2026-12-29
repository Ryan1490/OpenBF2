// [CHOSEN, not recovered] docs/retail-fixes.md: Weapons say what bots use them for.
// What bots do with weapons that have a weaponTemplate.weaponType. Nothing here touches a weapon
// without one.

#ifndef AI_AIDLL_AI_AIBOT_GADGETUSE_H
#define AI_AIDLL_AI_AIBOT_GADGETUSE_H

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class BotScript;
class Information;
class SensedObject;
class WeaponInfo;

namespace gadget {

// A sniper, by the weapon's declared type, or by the spawn kit as retail does.
bool sniper(Bot* bot, const WeaponInfo* weapon);

// ---- choice of target and weapon (BBFire)

// Whether the bot must not use this weapon on this target now.
bool holds(Bot* bot, WeaponInfo* weapon, Information* target, const SensedObject* sensed);
// The bot chose this weapon for this target.
void chose(Bot* bot, WeaponInfo* weapon, Information* target, const SensedObject* sensed);
// How much more this target is worth to a sniper.
float targetFactor(const WeaponInfo* weapon, Information* target);
// The metres around the target point that a grenade keeps off friends.
float friendlyRadius(const WeaponInfo* weapon);

// A bot's weapon fired.
void fired(Bot* bot, WeaponInfo* weapon);

// ---- reviving (BBRevive)

// How far the bot looks for wounded.
float reviveRadius(Information* self);
// Why this wounded soldier has to wait, or null.
const char* reviveWaits(Bot* bot, Information* self, Information* wounded);

// ---- plans of their own: smoke, change of position (BotMain::decisionMaking)

enum Step { StepNone, StepKeep, StepNew, StepEnd };
// `plan` is the bot's running plan, null without one. StepNew: delete it and ask build for the next.
// StepEnd: it was one of ours and is over.
// `busy`: he begins nothing but a throw.
Step decide(BotMain* bot, BotScript* plan, bool busy = false);
// He is about to throw smoke or a grenade: the brain gives him the moment it takes (docs/bot-brain.md).
bool throws(Bot* bot);
// The same until the end of the gesture: what he throws stays in his hands (SquadMember::update puts the rifle back otherwise).
bool holdsThrow(Bot* bot);
// He holds the grenade back for a softer throw: the second button, until he has the strength for it.
bool pullsBack(Bot* bot);
// From when he pulls it back until it is out of his hand.
bool dosesThrow(Bot* bot);
// He is about to fire a launcher at several men he sees: worth more than a burst of his rifle.
bool lobsAtGroup(Bot* bot);
// Which way he throws it from `from`, for his aim. False: he throws nothing of ours.
bool throwWay(Bot* bot, const Vec3& from, Vec3& way, Vec3& ends);
BotScript* build(BotMain* bot);

} // namespace gadget
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOT_GADGETUSE_H
