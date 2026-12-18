# Automatic voices for bots

Retail bots never say the game's automatic voice messages (`VoiceMessages_AutomaticallyTriggered.con`):
the reload and grenade callouts of a weapon's `ObjectTemplate.Radio.*` reach a bot but are usually
refused by the radio spam filter, and the friendly-fire, man-down and revive lines are only ever
spoken by the local human player. This optional feature lets bots say them, with guards against a
crowd of bots talking at once. It is off by default: a mod without these commands behaves as
retail.

All commands belong in `AI/AIRadioMessages.ai`, beside `aiComm.addAIRadioMessage`.

| Command | Effect | Default |
|---|---|---|
| `aiComm.autoVoiceEnabled <bool>` | Turns the feature on. | `0` |
| `aiComm.addAIAutoVoice <message> <chance> <bot cooldown> <team cooldown>` | Lets bots say `message`: the chance in per cent at each occasion, then the seconds before one bot, and before anyone of its team, says it again. Only declared messages are said. | none |
| `aiComm.autoVoiceBotCooldown <seconds>` | Pause between any two messages of one bot. | `8` |
| `aiComm.autoVoiceZone <count> <radius> <seconds>` | At most `count` bot messages within `radius` metres in `seconds`. | `1 30 4` |
| `aiComm.autoVoiceNoRepeat <radius> <seconds>` | The same message is not said again within `radius` metres for `seconds`. | `50 10` |
| `aiComm.autoVoiceMaxPerSecond <count>` | Bot messages per second over the whole map. | `2` |
| `aiComm.autoVoiceHumanPriority <seconds>` | After a human's radio message, bots within the zone radius keep quiet this long. | `3` |

A message is dropped at the first guard that refuses it, in this order: the feature and the
declaration, the message in the mod's voices, a living bot with a body, a living human who would
hear it (a teammate within `aiComm.autoVoiceHearing` metres, default 25, an enemy within the same distance, or the human it is addressed to; `aiComm.autoVoiceGrenadeRadius` 12, `autoVoiceFriendlyFireRepeat` 10, `autoVoiceSorryDelay` 1.5, `autoVoiceGoodToGoDelay` 2. A grenade warns the nearest enemy, or team-mate when `sv.soldierSplashFriendlyFire` is above 0), human
priority, chance, the bot's pause, the bot's and the team's pause for that message, the same
message nearby, the zone and the map-wide rate. The human radio spam filter does not count these
messages.

## Occasions

| Message to declare | When | Channel |
|---|---|---|
| a weapon's `Radio.failMessage` / `Radio.useMessage` | as for a human | `TCLocalTeam` |
| `AUTO_MOODGP_friendlyfire` | a teammate hurts the bot | `TCPlayer` to a human attacker, else `TCLocalTeam` |
| `PLAYER_CONFIRM_sorry` | the bot hurt a teammate, 1.5 s later | `TCLocalTeam` |
| `AUTO_MOODGP_mandownscream` | the bot goes down | `TCLocalTeam` |
| `AUTO_MOODGP_goodtogo` | the bot is revived, 2 s later | `TCLocalTeam` |

An undeclared weapon message keeps the retail path. The game picks the voice (grunt, squad leader,
commander) and the sample as it does for a human.

Source: `Code/BF2/Game/GameLogic/BotAutoVoice.cpp`. This is not retail behaviour; an issue is to be
opened before it is proposed upstream.
