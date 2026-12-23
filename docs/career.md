# The career of a player

**Status: [CHOSEN, not recovered].** In Battlefield 2 1.50 ranks and unlocks came from a service of EA that is gone. Here the player of this
computer has a career of his own, in the matches that he hosts, alone or with others. Nothing is sent anywhere, and no script of Python takes part:
a mod with scripts of its own changes nothing in it.

## What counts

Once a second the server of this computer looks at the counters that the game keeps for its player anyway: score, teamwork, kills, deaths, kills on
his own side. What has come since the last look goes into the career; a new round, whose counters begin at nothing, is noticed. A round counts when
it ends, as won when his side has won it. On somebody else's server nothing counts.

The record is `OpenBF2Career.txt` beside the other files of the profile. It is written at the end of a round, with a new rank and every twenty
seconds. "Start over" on the page puts it aside as `OpenBF2Career.before.txt` and begins with nothing.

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

## A file of the mod

`Menu/Career.con`; without it everything is as above. A line that cannot be understood is told in the log, and the others count.

```
Career.rank 1 100
Career.rank 2 300
Career.unlocks 5 2
Career.points 50
```

| Line | Meaning |
|---|---|
| `Career.rank <1 to 21> <points>` | what this rank takes. One that would come before the rank below it takes the place right after it |
| `Career.unlocks <1 to 21> <0 to 20>` | how many weapons this rank opens |
| `Career.points <1 to 10000>` | how many of a hundred points of a round count |

## Code

`Game/Career/Career` counts and decides without the engine (`Code/Tests/player_career.cpp`), `CareerEngine` ties it to the match, the profile and
`ServerGameLogic::setUnlocks`. Medals, ribbons and badges are not there yet.
