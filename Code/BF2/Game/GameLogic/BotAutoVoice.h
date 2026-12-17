#pragma once

// [CHOSEN, not recovered] Automatic voices for bots: a server-side gate that lets a bot say one of
// the game's automatic voice messages (VoiceMessages_AutomaticallyTriggered.con) when something
// happens to it. Retail bots say none of them. Every setting comes from AI/AIRadioMessages.ai
// (aiComm.autoVoice*, aiComm.addAIAutoVoice); without those lines nothing changes. See
// docs/bot-auto-voices.md.

#include <string>

namespace dice {
namespace hfe {
namespace world { class IPlayer; }

namespace botAutoVoice {

// The settings, all set from AI/AIRadioMessages.ai.
void setEnabled(bool enabled);                           // aiComm.autoVoiceEnabled, default false
void setBotCooldown(float seconds);                      // aiComm.autoVoiceBotCooldown, default 8
void setZone(int count, float radius, float seconds);    // aiComm.autoVoiceZone, default 1 30 4
void setNoRepeat(float radius, float seconds);           // aiComm.autoVoiceNoRepeat, default 50 10
void setMaxPerSecond(float count);                       // aiComm.autoVoiceMaxPerSecond, default 2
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

// Sends the delayed messages that are due. Called from the server's update.
void update();

} // namespace botAutoVoice
} // namespace hfe
} // namespace dice
