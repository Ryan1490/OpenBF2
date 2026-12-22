# Rules of a match on one's own computer

What *Create a match* of [the menu](modern-menu.md) sets beside the map: the bots, the vehicles, who heals, who can be hurt.
`[CHOSEN, not recovered]` Every rule has a standard value that leaves the mod alone, and no mod has to know of them.

| Part | Where |
|---|---|
| The rules, what they offer, as text and as console lines; what suits a map | `Game/MatchRules.*` |
| The same in the engine | `Game/MatchRulesEngine.*` |
| The matches of a player: the last one, the bots of each map, what he saved | `Menu/Modern/ModernMenuSetup.h` |
| The page | `Menu/Modern/ModernMenuRules.*` |
| Tests, without a game | `Code/Tests/match_rules.cpp` |

## Bots, and the others of the network

Two switches. *Bots* decides who one plays against. *Open to the local network* decides whether other computers can join: a match that is
not open has a password of twenty random letters, which nobody is told and no file keeps; the player of this computer does not go through the
network and needs none. The server reads its own file, password and all, just before it starts, so the letters are set after that
(`matchrules::serverStarts`). In an open match with bots each player who joins takes the place of one
(`maxBotsIncludeHumans 1`), the host does not.

A map, a mode or a size that the bots do not know is shown pale and says why it cannot be chosen, instead of being left out.

## Why the level does not undo them

A level's scripts run after the server's settings and have the last word: `aiSettings.setMaxNBots` in an `AIDefault.ai`, in
`Objects/` or run by `GamePlayObjects.con` overrides whatever a menu asked for. The rules are therefore said **after**
`GamePlayObjects.con` (`matchrules::levelScriptsRan`, called by `GameLogic`), and only those that were chosen. The level's own
number of bots stays while the page says *As the map says*.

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

## Several maps

A list of layouts that follow each other, up to 64, kept in the same file (`list` lines, `shuffled`). Each entry has all of its own settings:
bots, tickets, time, rounds, vehicles and the rest; only the two switches above are the same for the list. They are written below the name of the map, and
*Change* opens them on the other tabs, which then belong to that entry until one goes back; the page's own settings wait meanwhile. The server's own map list carries it: `matchrules::plan` says what belongs to each entry, and
`levelBegins` takes that of the entry that is current. A match without an end never reaches the next map, so an entry has two
rounds at least where none were chosen. An entry that has no bots is left out of a match with bots.

## The others

| Rule | How |
|---|---|
| Vehicles | `ObjectSpawnerTemplate::setObjectTemplate` takes no vehicle of a kind that is left out. `sv.noVehicles` needs a list in the mod that none has. Boats stay: a side can start on a ship |
| Return of the vehicles | a factor on the delay of a spawner, for what one drives |
| Wait at the start | `m_startDelay`; with bots the engine has always used 0, and still does unless it is chosen |
| Healing | `gameLogic.regen*` of [armour regeneration](armor-regeneration.md); `regenAIDefault` lets bots heal where a model says that only players do |
| Weather | `openbf2.weather.*` of [the weather](weather.md): the map's own, one that changes as the climate of the map has it, or one kind for the whole match |
| Realistic | no mark on a hit, no view from outside, no free camera |
| Rounds, tickets, time, respawn, friendly fire | the server's settings |

`MatchRules:` on stderr tells what was said, and what the console answered to it.
