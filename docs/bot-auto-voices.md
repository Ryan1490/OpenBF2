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
| `aiComm.autoVoiceHumanPriority <seconds>` | After a human's radio message (not his `AUTO_` callouts), bots within the zone radius keep quiet this long. | `3` |
| `aiComm.autoVoiceHearing <metres>` | A bot speaks only if a human of either team is this close: the line is played as the bot's 3D voice. | `25` |
| `aiComm.autoVoiceFriendlyFireDamage <percent>` | A bot says `friendlyfire` once one teammate has done this share of its hit points; `0` uses the score manager's team-damage limit. | `0` |
| `aiComm.autoVoiceFriendlyFireRepeat <seconds>` | Pause between two `friendlyfire` of one victim for one attacker. | `10` |
| `aiComm.autoVoiceSorryDelay <seconds>` | Delay before the attacking bot's `sorry`. | `1.5` |
| `aiComm.autoVoiceGoodToGoDelay <seconds>` | Delay before a revived bot's `goodtogo`. | `2` |
| `aiComm.autoVoiceGrenadeRadius <metres>` | Warning radius of a thrown grenade whose template leaves `detonation.detectionRadius` at its default (1.5). | `12` |

The local player's own callouts for the same occasions go in `Sound/VoiceMessages_AutomaticallyTriggered.con`:

| Command | Effect | Default |
|---|---|---|
| `gamelogic.messages.addAutoVoice <message> <chance> <cooldown>` | The human says `message` at its occasion (`friendlyfire`, `gotlock`, `incominggrenade`, `leavingcombatarea`). | none |
| `gamelogic.messages.friendlyFireVoiceDamage <percent>` | The human's `friendlyfire` threshold, as above; above `0` the retail HUD line is replaced by this one, so the server must declare the voice too. | `0` |

A message is dropped at the first guard that refuses it, in this order: the feature and the
declaration, the message in the mod's voices, a living bot with a body, a living human who would
hear it (within `autoVoiceHearing`, or the human it is addressed to), human
priority, chance, the bot's pause, the bot's and the team's pause for that message, the same
message nearby, the zone and the map-wide rate. The human radio spam filter does not count these
messages.

## Occasions

| Message to declare | When | Channel |
|---|---|---|
| a weapon's `Radio.failMessage` / `Radio.useMessage` | as for a human | `TCLocalTeam` |
| `AUTO_MOODGP_friendlyfire` | a teammate hurts the bot | `TCPlayer` to a human attacker, else `TCLocalTeam` |
| `PLAYER_CONFIRM_sorry` | the bot hurt a teammate, `autoVoiceSorryDelay` later | `TCLocalTeam` |
| `AUTO_MOODGP_mandownscream` | the bot goes down | `TCLocalTeam` |
| `AUTO_MOODGP_goodtogo` | the bot is revived, `autoVoiceGoodToGoDelay` later | `TCLocalTeam` |
| `AUTO_MOODGP_reloading` | every reload, not only a dry trigger pull | `TCLocalTeam` |
| `AUTO_MOODGP_gotlock` | a lock-on weapon locks | `TCLocalTeam` |
| `AUTO_MOODGP_incominggrenade` | a thrown frag grenade (the first projectile after the `throwingfraggrenade` use message), falling or slower than 5 m/s and 0.3 s after its launch, within its warning radius of a soldier: the nearest, an enemy, or a teammate when `sv.soldierSplashFriendlyFire` is above 0. The radius is the projectile's `ObjectTemplate.detonation.detectionRadius` (0: no warning; the default 1.5: `autoVoiceGrenadeRadius`); retail reads that value only for the vehicle mine icon of projectiles with `showMineIndicationIcon`. | `TCPlayer` to a human thrower's enemy, else `TCLocalTeam` |
| `AUTO_MOODGP_leavingcombatarea` | the bot leaves the combat area | `TCLocalTeam` |

Bots speak through `radioMessageFromPlayer`, as their own radio does, so the relay treats the bot
as the sender. Once a voice is declared or the feature is on, `AutoVoice.log` (working directory)
records each occasion and why a line was or was not said.
For a grenade: `thrown`, `launched … warning radius`, then `near <soldier> at <m>` (the warning) or
`gone … closest soldier` / `watch over` (no soldier came within its radius). A thrown grenade gets no
`GenericProjectile::handleUpdate`: the watch reads its place each server tick in `botAutoVoice::update`.

Limits: on a dedicated server a remote human's use message never reaches the server (retail), so his grenades are not watched; the distance ignores walls and floors.

An undeclared weapon message keeps the retail path. The game picks the voice (grunt, squad leader,
commander) and the sample as it does for a human.

Source: `Code/BF2/Game/GameLogic/BotAutoVoice.cpp`. This is not retail behaviour; an issue is to be
opened before it is proposed upstream.
