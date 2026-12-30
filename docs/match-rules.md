# Rules of a match on one's own computer

What *Solo* and *Create a match* of [the menu](modern-menu.md) set beside the map: the bots, the vehicles, who heals, who can be hurt.
`[CHOSEN, not recovered]` What a player leaves alone is as the mod, the level and the server have it, and nothing is said about it.

## What the mod does not have

Some rules need something of the mod: [a function](mod-functions.md), a system of the bots, healing, weather. The page reads the files of the mod and of the level (`matchrules::defaultsOf`), and a rule without its line there is grey, below the others
of its tab: *This mod does not offer it. The mod has to write: openbf2.combat.killerView, in openbf2.con*. It cannot be set, and a match that was saved in another mod does not turn it on either (`linesOf`, `functions::host`).

| Rule | Line | File |
|---|---|---|
| Intelligence of the bots | `aiSettings.botSystem` | `ai/AIDefault.ai` |
| Bot commander | `aiSettings.commanderSystem` | `ai/AIDefault.ai` |
| Bots return in waves | `aiSettings.spawnWaves` | `ai/AIDefault.ai` |
| Healing, and how fast | `gameLogic.regenEnabled` | `GameLogicInit.con` |
| Weather | `openbf2.weather.mode` | `openbf2.con`, or `openbf2_weather.con` of the level |
| Kits, idle leader, wait counted from the death, unlockable weapons, card of the killer, look at the killer, numbers of a hit, battle plan, installations at a lost flag, range of the commander, cameras of the mates, marks of the squad, missile warning, radars, shaking of the view, stunned by bombs, thrown by hits, suppression | `openbf2.kits.mixing`, `squads.idleLeader`, `kits.waitAfterDown`, `kits.unlocks`, `combat.killerPanel`, `combat.killerView`, `combat.damageNumbers`, `command.plans`, `command.postsNeedFlag`, `command.range`, `command.cameras`, `squads.marks`, `combat.missiles`, `radar.system`, `feel.shake`, `feel.stun`, `feel.hits`, `feel.suppression` | `openbf2.con` |

*Bot Brain* turns on each system of the bots that the mod has a line for, its navigation as well, and no other one.

## Lines of a mod's own

The tabs, their lines and what each can be set to are lists of [contents.con](pages.md#what-the-pages-list-and-how-long-and-how-many): `match.tabs`, `match.rules`, `match.spawnTime.values`, ... A mod takes lines away, moves them, offers other values, and adds its own:

```
rem Menu/Pages/Night.con
pageBuilder.addToList match.rules night
pageBuilder.setList match.night.values 0 1 2
pageBuilder.setValue match.night.line "run scripts/night.con #"
pageBuilder.setText rule.night "Night" english
pageBuilder.setText rule.night2 "Without a moon" english
```

The console is told that line when the scripts of the level have run, with the value in the place of `#`, on the computer that makes the match. `match.night.start` is what it is until somebody changes it; then nothing is told. Without a
list of values it is off or on. The value is kept with the match under its name; another mod does not know it and leaves it alone.

| Part | Where |
|---|---|
| The rules, what they offer, as text and as console lines; what suits a map | `Game/MatchRules.*` |
| The same in the engine | `Game/MatchRulesEngine.*` |
| The matches of a player: the last one, the bots of each map, what he saved | `Menu/Modern/ModernMenuSetup.h` |
| The page | `Menu/Modern/ModernMenuRules.*` |
| Tests, without a game | `Code/Tests/match_rules.cpp` |

## Solo and Multiplayer

The main menu has two ways to a match, as retail has. Both pages offer the same rules, bots, list of maps and saved matches; each keeps its own
last match and its own list (`modernmenu::turnTo`, `lastOf`). What was saved on one serves on the other, without its mode and size (`recalled`).

**Configurations** stand above the tabs: the name of the one that he works with, *changed* once a rule differs from what was saved, and the buttons to save it again or under another name. A press on the name unfolds
all of them, that of the mod first; to delete one takes two presses. Which one it is stays in the file (`config`).

| | Solo | Multiplayer, *Create a match* |
|---|---|---|
| Layouts | `sp1`, `sp2`, `sp3` of the level | cooperative, conquest and its other modes |
| Bots | always | in cooperative alone |
| Who sees it | nobody | the local network |

**Solo.** The size comes first, as the game itself takes `sp1` for up to 16 places, `sp2` for up to 32 and `sp3` for more
(`SwiffHost::hostServer`, PE 0x493580). A level that has more than one of them in a size shows which. They are found in its `server.zip`, not in its
`.desc`, which rarely names them; `MapList` asks the `.desc` of all but `sp1`, so the page answers for its own matches (`MapList::s_ownMatch`).
A level that has none of the three, as all of AIX, is played on what its bots know in cooperative. One without strategic areas is left out: the
game ends while it loads bots without them.

Retail sets the rules of a solo match itself: 16 places, tickets at 200 %, 15 s to spawn, no end (`setSingleplayerSettings` of its Flash page, as
BF2CE has read it). Its engine runs the same server as for Multiplayer, though, and the script of conquest where a mode has none of its own (`PythonHost::initializeGameMode`), so every
rule works there. In `sp1` it wants 16 bots whatever the menu says (`BFGame::getAISettingsFromGame`): that is the default the page shows, and a number
that was chosen is said after it.

**Multiplayer.** *Cooperative* is the mode with bots, conquest and every other one is for people (`modernmenu::chooseMode`). There is no second
switch that could disagree with it. A match with bots in conquest, from an older file, comes back as a cooperative one. A level that has no
cooperative layout of a size but strategic areas in that of conquest gives the bots this one: bf2's own levels have cooperative for 16 players alone
(`layerOf` in `ModernMenuGame.cpp`). A map that the bots do not know says so in the list, and its cooperative mode is pale. Each player who joins takes
the place of a bot (`maxBotsIncludeHumans 1`), the host does not.

## Nobody sees a solo match

It is for this computer alone (`matchrules::closed`):

- the server listens to `127.0.0.1`, so no packet from elsewhere reaches it;
- no GameSpy service is started, so it is in nobody's list, and the search for servers has nothing to answer;
- it still has a password of twenty random letters, which nobody is told and no file keeps. The server reads its own file, password and all,
  just before it starts, so the letters are set after that (`matchrules::serverStarts`). The player of this computer does not go through
  the network and needs none.

## Why the level does not undo them

A level's scripts run after the server's settings and have the last word: `aiSettings.setMaxNBots` in an `AIDefault.ai`, in
`Objects/` or run by `GamePlayObjects.con` overrides whatever a menu asked for. The rules are therefore said **after**
`GamePlayObjects.con` (`matchrules::levelScriptsRan`, called by `GameLogic`), and only those that were chosen.

What was not chosen is told as well: the page shows the value that the scripts come to, with *default* or *as the mod has it* below its name
(`matchrules::defaultsOf`, `ofMod`, out of `AI/AIDefault.ai`, the scripts of the layout and the files of the mod that they run; the seconds on the
ground and before a round are those of the server's own file). A value that was changed has the default beside it.

They end with the match: `hostServer` and `joinServer` forget them, the console lines are undone before the next level's
scripts run (`linesToUndo`), and what they change in `serverSettings` is put back. The server's own file is not written for
the time on the ground, the wait at the start, the balance of the sides and the realistic mode.

## The bots of a map

Number, share of each side, level of each side, reach of the weapons and which AI: kept **for each layout** (map, mode, size)
in `OpenBF2Matches.txt` of the profile. Another size of the same map has the same bots but not the same number; a map
without anything of its own has what *For every map* kept, else the mod's.

The same file counts the rounds that the player has ended on each map, those that his side won, and his best score; the loading page
shows them. A round counts once, when its page with the result opens.

| Rule | How |
|---|---|
| Number | `aiSettings.setMaxNBots`, `maxBotsIncludeHumans`: 0, or 1 in an open match |
| Share | the weights of `PlayerManager::getTeamToAddPlayer`, for bots only, in co-op too, where the engine otherwise goes by `sv.coopBotRatio`; the automatic balance is off meanwhile |
| Level | `aiSettings.botDifficulty <0..4> <side>` of [Bot Brain](bot-brain.md); the original AI has one skill for both sides |
| Reach | a factor on `weaponTemplate.maxRange` as it is read (`WeaponObject::getMaxRange`), so that no weapon has to be named |

### Advice

`adviceFor` reads the layout's own scripts: seven bots for a flag, at least 12 and at most 63; five in a hundred more men for a side
for each quarter of the flags that it holds less; Veteran; weapons that reach as far as on a layout of 16 players up to 900 m
and 1.4 times as far on 2 km. These numbers are those of AIX, which sets 1.2 and 1.4 by hand on its levels of 32 and 64
players. A layout that sets ranges itself is advised 1.0: ranges set weapon by weapon say more than one factor for all, so they are
worth keeping. The factor of the page multiplies what they give.

## Vehicles of the commander

*Commander*, *Dropped vehicles*: which vehicles the commander of each side can let fall (`docs/command-assets.md`, *Vehicles*). The list begins with what the scripts of the map give. Each can be taken out, moved to the
front, and set: its time, how many in a round and at the same time, not before, with how many players. *Add a vehicle* offers those of the map, those of that side first, and then every vehicle of the mod.
What is changed is for this match and is remembered for that map, with its bots; *As on the map* takes it back. A side with an empty list has no vehicles. The rule *Vehicles* goes before it: without tanks none falls either.

It is one word at the end of the line of a match in `OpenBF2Matches.txt`, with the name of the map (`write` and `matchOf` in `Game/Command/DropList.h`); on another map it says nothing. `matchrules::plan` hands it to the
server, and `drops::levelRan` puts it in the place of what the map has said, once its scripts have run. The page is `ModernMenuDrops`.

## What the commanders have

*Commander* has a switch for each thing that the commanders of this mod have, the five of the game and those in `Weapons/common/RemoteControlledObjects` ([command-assets.md](command-assets.md)). One that is switched off is not there for either side in this
match, for players and for bots. It is a word at the end of the line of a match, `drone,jammercontrolobject` (`GameSetup::without`), and `matchrules::withoutOfMatch` tells it when the book of the assets is read.

One that the chosen map does not have (its guns, its dish or its trailer do not stand on it in this size, or nothing is let fall there) is grey and says so; one that a side alone has says which one (`Rules::assetRow`).

## Several maps

A list of layouts that follow each other, up to 64 on each side, kept in the same file (`list` lines, `shuffled`). Each entry has all of its own
settings: bots, tickets, time, rounds, vehicles and the rest. They are written below the name of the map, and *Change* opens them on the other tabs, which then belong to that entry until one goes back; the page's own settings wait meanwhile. The server's own map list carries it: `matchrules::plan` says what belongs to each entry, and
`levelBegins` takes that of the entry that is current. A match without an end never reaches the next map, so an entry has two
rounds at least where none were chosen. Cooperative and conquest can follow each other: `matchrules::mapBegins` says before each map
whether it has bots, where the engine would go by the one before.

## The others

| Rule | How |
|---|---|
| Vehicles | `ObjectSpawnerTemplate::setObjectTemplate` takes no vehicle of a kind that is left out. `sv.noVehicles` needs a list in the mod that none has. Boats stay: a side can start on a ship |
| Return of the vehicles | a factor on the delay of a spawner, for what one drives |
| Wait at the start | `m_startDelay`; with bots the engine has always used 0, and still does unless it is chosen |
| Healing | `gameLogic.regen*` of [armour regeneration](armor-regeneration.md); `regenAIDefault` lets bots heal where a model says that only players do |
| Weather | `openbf2.weather.*` of [the weather](weather.md): what the map [sets itself](weather.md#the-weather-of-a-map), its original sky without any weather, one that changes as the climate of the map has it, or one kind for the whole match |
| Until; then; until; … | `openbf2.weather.then` ([weather.md](weather.md#what-comes-in-the-course-of-a-round)): the weather of a match goes on like a programme, six of them at most. Each stays for so many minutes, until a side is down to so much of its tickets, or till the round ends; then comes another one, or all of it begins again. What comes after is asked only where something can, and nothing of it beside *The map's settings* |
| Kits to put together | `openbf2.kits.mixing` of [the kits](kits.md) |
| Wait counted from the death | `openbf2.kits.waitAfterDown`: with it the time on the ground and the wait are two numbers of their own; without it, as in retail, the first is taken off the second |
| Unlockable weapons | `openbf2.kits.unlocks`: locked, all open, or by [the career](career.md) of the player |
| Free camera | `sv.allowFreeCam`: whether the dead may fly over the map; a realistic match never has it |
| Bots return | one after the other, or a whole side together every 10 to 60 seconds: `aiSettings.spawnWaves` of [bots in waves](bot-waves.md) |
| Orders one after the other | `openbf2.command.plans`: whether an order of the commander can wait until the squad is done with [the one before](commander.md#an-arrow-is-an-order) |
| Bot commander | `aiSettings.commanderSystem` and `Command.assist` of [the bot commander](bot-commander.md): as the mod has it (nothing is said), off, or ours, who then has with him those of our bots, squads and navigation that the mod has a line for. Not with the original bots |
| Artillery, drones, scans and paradrops of the bot commander | seconds between two that he uses by himself, or never: `Command.guns`, `Command.drones`, `Command.scan`, `Command.men` of [the bot commander](bot-commander.md) |
| Commander near his installations | `openbf2.command.range`, [how far he may go](commander.md): anywhere, 60, 120, 200 or 300 m |
| Installations at a lost flag | `openbf2.command.postsNeedFlag`: off for whoever has lost it, or as in the original game |
| Cameras of the mates | `openbf2.command.cameras`: over the [dish](cameras.md), always, never |
| An idle squad leader is replaced | `openbf2.squads.idleLeader` of [the squads](squads.md), for a match that others can join; alone with bots nobody waits for a leader |
| Realistic | no mark on a hit, no view from outside, no free camera |
| Rounds, tickets, time, respawn, friendly fire | the server's settings |

In `OpenBF2Matches.txt` a rule stands with its name, `spawnTime=5_regen=2`, and only if it was chosen (`textOf`). The lines of before, numbers in a fixed order, are still read.

`MatchRules:` on stderr tells what was said, and what the console answered to it.
