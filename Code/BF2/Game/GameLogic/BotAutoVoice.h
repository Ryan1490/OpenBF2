#pragma once

// [CHOSEN, not recovered] Automatic voices for bots: a server-side gate that lets a bot say one of
// the game's automatic voice messages (VoiceMessages_AutomaticallyTriggered.con) when something
// happens to it. Retail bots say none of them. Every setting comes from AI/AIRadioMessages.ai
// (aiComm.autoVoice*, aiComm.addAIAutoVoice); without those lines nothing changes. See
// docs/bot-auto-voices.md.

#include <string>


namespace dice {
namespace hfe {
namespace Math { struct Vec3; }
using Math::Vec3;
namespace world { class IPlayer; }

namespace botAutoVoice {

// The settings, all set from AI/AIRadioMessages.ai.
void setEnabled(bool enabled);                           // aiComm.autoVoiceEnabled, default false
void setBotCooldown(float seconds);                      // aiComm.autoVoiceBotCooldown, default 8
void setZone(int count, float radius, float seconds);    // aiComm.autoVoiceZone, default 1 30 4
void setNoRepeat(float radius, float seconds);           // aiComm.autoVoiceNoRepeat, default 50 10
void setMaxPerSecond(float count);                       // aiComm.autoVoiceMaxPerSecond, default 2
void setHearing(float metres);                            // aiComm.autoVoiceHearing, default 25
void setGrenadeRadius(float metres);                      // aiComm.autoVoiceGrenadeRadius, default 12
void setFriendlyFireRepeat(float seconds);                 // aiComm.autoVoiceFriendlyFireRepeat, default 10
void setSorryDelay(float seconds);                         // aiComm.autoVoiceSorryDelay, default 1.5
void setGoodToGoDelay(float seconds);                      // aiComm.autoVoiceGoodToGoDelay, default 2
float goodToGoDelay();
void setHumanPriority(float seconds);                    // aiComm.autoVoiceHumanPriority, default 3
// aiComm.addAIAutoVoice <message> <chance 0-100> <bot cooldown s> <team cooldown s>. Only a
// message declared here is ever said by a bot.
void addVoice(const std::string& message, float chance, float botCooldown, float teamCooldown);

// Whether bots may say this message at all: the gate is on and the message was declared.
bool handles(const std::string& message);

// Says `message` for the bot when every guard lets it through. A human `target` hears it over
// TCPlayer; otherwise it goes out over TCLocalTeam. Returns whether it was sent.
bool say(world::IPlayer* bot, const std::string& message, world::IPlayer* target = 0);
// The same after `delay` seconds, if the bot still has a body then.
void sayLater(world::IPlayer* bot, const std::string& message, float delay);

// A human's radio message: bots near him hold their own for the human-priority time.
void noteHumanRadio(world::IPlayer* human);

// Sends the delayed messages that are due and watches bots leaving the combat area. Called from
// the server's update.
void update();

// aiComm.autoVoiceFriendlyFireDamage: per cent of a soldier's hit points a teammate must have done
// before a bot victim says AUTO_MOODGP_friendlyfire. 0 keeps the score limit. Default 0.
void setBotFriendlyFireDamage(float percent);

// --- Our own soldier (gamelogic.messages.*, Sound/VoiceMessages_AutomaticallyTriggered.con) ---
// gamelogic.messages.addAutoVoice <message> <chance 0-100> <cooldown s>: the local player says
// `message` himself at the occasions below. Only declared messages are said.
void addPlayerVoice(const std::string& message, float chance, float cooldown);
// gamelogic.messages.friendlyFireVoiceDamage: as setBotFriendlyFireDamage for a human victim.
// 0 keeps retail (the HUD voice at the score limit). Default 0.
void setPlayerFriendlyFireDamage(float percent);
float playerFriendlyFireDamage();

// The occasions. `who` may be a bot (server) or the local human (his own client); anyone else is
// ignored. They do nothing unless the message is declared for that kind of player.
void occasion(world::IPlayer* who, const std::string& message, world::IPlayer* target = 0);
// A teammate's hit on a soldier: `total` is all the damage he has done it, `maxHitPoints` its
// maximum and `scoreLimit` the score manager's team-damage per cent. Server only.
void teamDamage(world::IPlayer* victim, world::IPlayer* attacker, float total, float maxHitPoints,
                float scoreLimit);
// A frag grenade thrown by `thrower` (its weapon's useMessage). Server only.
void grenadeThrown(world::IPlayer* thrower);
// A projectile of `owner` launched: the first after a throw is the grenade, watched with its
// detonation.detectionRadius as warning radius (default: autoVoiceGrenadeRadius; 0: none).
void projectileLaunched(world::IPlayer* owner, const void* projectile, const char* name, float detection);
// A grenade is being watched (cheap test for the per-tick hooks below).
bool watchingGrenades();
// A projectile moved this tick: a watched grenade, falling or slower than 5 m/s, warns the nearest
// soldier within its radius (an enemy, or a team-mate when sv.soldierSplashFriendlyFire is on),
// who may say AUTO_MOODGP_incominggrenade. Server only.
void projectileMoved(world::IPlayer* owner, const void* projectile, const Vec3& position,
                     float speed, float verticalSpeed);
// A projectile detonated or was removed: it is no longer watched (objects are recycled).
void projectileGone(const void* projectile);

} // namespace botAutoVoice
} // namespace hfe
} // namespace dice
