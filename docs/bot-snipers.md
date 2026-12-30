# Bots: snipers

[CHOSEN, not recovered] All of it. Under `aiSettings.botSystem Advanced`, on the engine's own navigation mesh (navmesh.md).

## Who is one

    aiTemplate.create sniper_soldier_AI
    ...
    aiTemplate.addType ITSniper

on the AI template of the soldier. Without the line nothing changes. The original has 27 of these types in a mask of 32 and leaves out a name it does not know, without a word: a mod with the line still runs there. Ours are kept beside that mask (`AITemplate::m_roles`), so there is room for more. A name nobody knows is written to AutoController.log; capitals count.

The type says who may be a sniper, the rifle in his hands whether he is: `weaponTemplate.weaponType Sniper`, or a gun that reaches 130 m and has fewer than 30 rounds in its magazine. A mod with one AI template for all its soldiers puts the line there.

## How many

`aiSettings.setBrain Sniper.perSide 5`: for a side of 32 men, in proportion below that (3 for 16, 2 for 12, 1 for 8), 0 for none. It is a number to reach and not to exceed. The original gives a bot this kit only when nothing else calls for one, by a draw. Now the next bot who comes back in a squad of four or more (three where a side has fewer than twelve men) takes it while some are missing, and another kit when there are enough. One of each squad, never the one who leads it.

## Where he lies

He does not go from bound to bound with his squad. He looks at one ground of his own choice: where his squad goes, or any flag within reach that is fought for (`groundWorth`: theirs before ours, and the more enemies are known
about it the better), whichever he sees best from the nest he can get. A new order of his squad does not call him off (`nestEnds`).

Nests.cpp looks for places 60 to 200 m from what the squad is after: windows, roofs and hills from which one sees the flag and the ways to it. Once for each objective, 45 places and two views a frame. Worth most: much of it in sight, high (six metres, and more up to fifteen), a roof over his head or something low before him, few directions from which one sees him. He takes one on the side his squad comes from, not where one of his side lies or was killed lately, nor where an enemy is known. The cells are taken scattered over the whole area (`scattered`), so that a town full of walls does not use up the search on one edge of it. Where there is nothing to climb,
a place on the ground 55 m off or more, behind something low, is better than none.

A roof right above a flag is too near for that. Above one of ours it is worth having all the same, from five metres up (`towerWorth`): from there he sees who comes. Those come from the lookouts of the squads (`Lookouts.h`, up to 45 m from the flag).

He gets there by stairs, ladders and slopes. A roof nothing leads to he takes with his grappling hook, when he has one (`weaponTemplate.weaponType Grapple`). A throw that misses is not made again from there, by anybody: he tries from another place. With a claymore (`MineAP`) he mines the head of the stairs a few steps from him.

He ducks under fire and comes up again. He leaves the nest when he has been under heavy fire there for five seconds in all, or it has cost him 45 % of his health; after `Sniper.shots` rounds once they shoot back, after three times
as many in any case; and when nobody has shown himself for `Sniper.stays` seconds, sooner when his squad is somewhere else by now. On his way there he shoots only at who is close and stands in it. He takes no seat in a vehicle and
tends to nobody. From a roof under fire he slides down a line, when he has one (`Zipline`).

A leader who is a player: told alone to hold a place, he takes the best one within 45 m of it. On an attack or a guard of the whole squad he takes a nest for that place and for no other flag. For anything else, "go there",
"cover", "follow me", he comes down and is with the others.


**The way there.** One nest in three that he took he reached; most of the others he was killed on the way to. Now it is one in two:

- on his way he does not stop in the open to aim through his scope at somebody who can shoot back: only at one more than 70 m off, while nobody fires at him (`aimsOnTheWay`), or behind something that hides him;
- no nest within 35 m of an enemy his side knows of, 22 m for one that is more than 6 m up;
- of his four best ones and the three nearest he asks for the way, all at once, and counts the metres of it in sight of the four nearest that his side has seen in the last 30 seconds (`routeWorth`). By itself this changed nothing.

bf2_edit, Great Wall and Karkand with 64, six matches of 300 s each: 52 nests of 153 before, 49 of 105 since, 0.38 and 0.41 killed a minute. AIX, Great Wall with 16, two matches each: 22 of 61 and 42 killed, 26 of 57 and 35 killed. Without
the shots from cover he reached as many and killed half as many there.

`BotBrain.log`: `takes a nest at ..., 60 m to go, 12 of them in their sight`, `takes a roof above a flag of ours at ...`.

## How he shoots

He does not use the fire plan of the original, which raises the scope and presses the trigger at the same time and adds the deviation of the AI. He takes the rifle, raises the scope, aims at the head when he can count on it from there and else at the chest, ahead of a man who moves and above him by what the round falls, waits until the rifle is steady, and presses. The rifle strays as it does for a player. What is his own comes from the level of difficulty (`handAt` in SniperRules.h):

| Accuracy of the level | First shot, a man who stands 150 m away | One who crosses at 5 m/s, 100 m away | Seconds he aims at 150 m |
|---|---|---|---|
| 0.20 | 32 % | 9 % | 4.0 |
| 0.60 | 45 % | 18 % | 3.0 |
| 0.80 | 64 % | 35 % | 2.2 |
| 0.93 | 78 % | 55 % | 1.5 |
| 1.00 | 93 % | 74 % | 0.9 |

These are the rules alone (Code/Tests/bot_sniper.cpp). At the second shot 60 % of his error is left.

Closer than `Sniper.close` metres he fights as any other, with his pistol; steps under him bring it into his hand.

First those who shoot, another sniper, a machine gunner, who carries a launcher, a medic; one near the flag before one far from it. He calls out whom he finds, as a player does.

Through the scope he makes out a man `Sniper.scopeSees` times as far off, within seven degrees to each side, and hardly anything beside that.

Never through the fog: neither the scope nor field glasses reach beyond the distance at which the fog of the level hides a man from a player (114 m on Strike at Karkand), and nests and targets end there too.

**No shaking.** His rifle turns by a part of what he asks for, which differs from rifle to rifle and with the scope up, and he has to find it out (`Turning`). He used to hold each frame against the one before; the rifle answers a frame or two later, so he took
it for stiffer than it is and went to and fro across his man, up to 35 times in six seconds. Now he goes by the last ten frames together: once, at most.

## Settings

`Sniper.perSide`, `Sniper.nearest`, `Sniper.furthest`, `Sniper.shots`, `Sniper.stays`, `Sniper.close`, `Sniper.trap`, `Sniper.rope`, `Sniper.scopeSees`: BrainSettings.h.

## In the logs

BotBrain.log, each with "sniper:" — `takes a nest`, `in his nest`, `has one in his scope`, `shot N at him`, `leaves his nest`. Squad.log: `nests around`. BotFire.log (`BF2_FIRE_LOG`) has every round.
