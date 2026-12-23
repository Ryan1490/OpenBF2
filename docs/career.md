# The career of a player

**Status: [CHOSEN, not recovered].** In Battlefield 2 1.50 ranks and unlocks came from a service of EA that is gone. Here the player of this
computer has a career of his own, in the matches that he hosts, alone or with others. Nothing is sent anywhere, and no script of Python takes part:
a mod with scripts of its own changes nothing in it.

## What counts

Once a second the server of this computer looks at the counters that the game keeps for its player anyway: score, teamwork, kills, deaths, kills on
his own side. What has come since the last look goes into the career; a new round, whose counters begin at nothing, is noticed. A round counts when
it ends, as won when his side has won it. On somebody else's server nothing counts.

The record is `OpenBF2Career.txt` beside the other files of the profile, what is counted for the awards is in `OpenBF2Awards.txt`. They are written at
the end of a round, with a new rank or award and every twenty seconds. "Start over" on the page puts both aside as `....before.txt` and begins with
nothing. Each file ends with a line `end`: half a file, from a computer that was switched off, is not read.

## The page

In the main menu, a click on the name of the player: *Rank* with the way to the next ones, the last round and the awards that are near; *Weapons* of
each class, with what one gains by the next one and the accessories; *Awards*; *Statistics*. A weapon can be opened there as well as on the page of
the spawn. No level is loaded then, and nothing knows the weapons of the mod: each match writes those of its classes into `OpenBF2CareerWeapons.txt`,
a part for each mod, and until the first one the page says so.

## Ranks

The 22 ranks have the names and pictures of the original game, which every mod has. Where points alone decided there, the numbers are those that EA
gave (150, 500, 800, 2 500, 5 000, 8 000, 20 000, 50 000, 60 000, 75 000...); the ranks that also took medals lie between. A new rank is told the way
the game does it: its picture, a line in the chat, the voice of the commander. The list of the players shows it.

## Weapons

From the second rank on each one opens a weapon, of a class of the player's choice, one after the other within a class. He does so on the page of the
spawn: a locked weapon that he may have now says so, and is pressed twice. This counts in matches that say so:

| `openbf2.kits.unlocks` | On this server |
|---|---|
| 0 | whoever has earned it by the service of EA, which means nobody. Retail, and the default of a server |
| 1 | everybody has everything. What a match of our own page begins with |
| 2 | the player of this computer has what his career has opened, everybody else has everything |

In a match with 2, [accessories](accessories.md) open with the use of the weapon that they go on: the first after 10 enemies killed with it, then 25,
40, 60 and 80, in the order of the mod's files. Kills count for the weapon whatever is on it, in every match that he hosts. A camouflage (an accessory
of the type `camo`) is always free: a colour helps nobody. The server decides here as well, so that a page that is changed gives nothing away.

## Badges, medals and ribbons

The 20 badges with their three levels, the 19 medals and the 20 ribbons whose names and pictures every mod has. What each of them asks for is ours
(`Awards.cpp`, `standardBook`), and a mod can say it otherwise. What is counted comes from the engine, where the thing happens, and from no script: a
kill where the armour takes the damage, help where the engine gives the points for it, a flag when it changes sides while he stands at it. A new
award is told by the display of the original game, with its picture, its line and its voice.

| Count | Of what |
|---|---|
| `kills`, `killsAs0` to `killsAs6` | enemies killed, and by the class: special forces, sniper, assault, support, engineer, medic, anti-tank |
| `killsKnife`, `killsPistol`, `killsBlast` | with the first and second place of the kit; with what is thrown or laid |
| `killsArmour`, `killsHeli`, `killsAir`, `killsAntiAir`, `killsGround` | out of a vehicle, by `vehicleHud.vehicleType`; with a weapon that stands somewhere, by `setVehicleType` |
| `firstAid`, `repairs`, `resupplies`, `flags`, `jumps` | healed or revived, repaired, supplied; flags taken; parachutes opened |
| `points`, `teamwork`, `deaths` | the counters of the game |
| `timeAll`, `timeCommands`, `timeLeads`, `timeSquad`, `timeArmour`, `timeHeli`, `timeAir`, `timeDrives` | seconds; the last one at the wheel with a friend on board |
| `timeUs`, `timeMec`, `timeChina`, `timeEu`, `timeAgainstUs`, `timeAgainstMec`, `timeAgainstChina` | seconds, by `gameLogic.setTeamName` |
| `first`, `second`, `third`, `cleanRounds` | rounds of five minutes and more: his place among at least eight players, bots included; without killing one of his own |

## A file of the mod

`Menu/Career.con`; without it everything is as above. A line that cannot be understood is told in the log, and the others count.

```
Career.rank 1 100
Career.rank 2 300
Career.unlocks 5 2
Career.points 50
Career.accessories 5 15 30
Career.award 1031406 1 killsKnife round 1
Career.award 2190303 1 kills all 200 flags all 20
Career.noAward 3240102
```

| Line | Meaning |
|---|---|
| `Career.rank <1 to 21> <points>` | what this rank takes. One that would come before the rank below it takes the place right after it |
| `Career.unlocks <1 to 21> <0 to 20>` | how many weapons this rank opens |
| `Career.points <1 to 10000>` | how many of a hundred points of a round count |
| `Career.accessories <kills> <kills> ...` | after how many each accessory of a weapon opens; the last number holds for all that follow, 0 alone opens all of them |
| `Career.award <id> <level> <count> <round or all> <least> ...` | what an award asks for, three words for each condition, all of which must hold. `round`: in one round. The level is 1 to 3 for a badge (its number begins with 1), 1 for a medal (2) or a ribbon (3). An unknown number makes a new award: its name is the text `AWARD_Name_<id>`, for a badge `AWARD_Name_<id>_<level>`, its picture `Menu/External/FlashMenu/images/awards/front/AWARD_NAME_<id>.png` |
| `Career.noAward <id>` | there is no such award |

## Code

`Game/Career/Career` counts and decides without the engine (`Code/Tests/player_career.cpp`), `Awards` does so for the awards and `Shelf` keeps the weapons
of the classes (`Code/Tests/player_awards.cpp`). `CareerEngine` ties them to the match, the profile and `ServerGameLogic::setUnlocks`. The page is
`Menu/Modern/ModernMenuCareer` on the engine's side and `ModernMenuCareerPage` on the other, with `pages/career.rcss`.
