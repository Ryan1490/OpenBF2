# The battle plan

**Without a page of its own since December 2026.** What was drawn there step after step is pulled on the map of the commander now, squad by squad: [an arrow is an order](commander.md#an-arrow-is-an-order). The server
still takes the plan described here, for clients of earlier versions; nothing in the menu makes one, and plans that a player or a mod has kept are not read any more.

`[CHOSEN, not recovered]` as a whole. A commander draws what each squad does, step after step, and lets it run: every squad gets its part as an order of the commander, when its step begins.

| | Code |
|---|---|
| The plan, its text, what makes a step begin | `Game/Orders/BattlePlan` (no engine: `Code/Tests/battle_plan.cpp`) |
| The server, and what a client knows of it | `Game/Orders/PlanEngine` |

## Drawing

On the page of the commander, *Plan* over the map. Choose a squad, or all of them, and a tool:

- **Arrow**: press, pull, let go. Its end goes to a flag that is near; on a flag that is not his own it is an attack, on his own the squad helps to hold it.
- **Position, watch, meet**: one click. The first two are orders to defend.
- **Artillery, supplies, drone, vehicle**: used by the server when the step begins. When one is not ready the step goes on without it.

The right button takes away what is drawn there. A squad has one thing to do in a step: a new one takes the place of the old one. Eight steps are the most, with fourteen things in each.

## Steps

The first one begins when he gives the signal. Each other one waits for one of these:

| Begins | When |
|---|---|
| My signal | he gives it again. That also takes him on when a step waits for something else |
| Flag taken, flag lost | the flag is, or is no longer, his side's. The same button again: the next flag |
| After 30 s | since the step before; the same button again: another time |
| All in place | every leader who lives and has a part is within 45 m of its end |
| Enemy spotted | an enemy that the side knows of is within 120 m of what is drawn |

*If it goes wrong* is a step of its own, at the end. It never comes by itself.

## Who has it

The server has the plan, judges when a step begins and sends the orders (`ISquadManager::issueCommanderOrder`): squads of bots go, a player who leads accepts or refuses his part like any order. It reads
everything again: no more steps, squads or corners than there may be, no place outside of the level, one word of a commander a second. Only who holds the post is heard.

| | Sees |
|---|---|
| The commander, the leaders of squads | all of it |
| Everybody else of his side | the step that is on |
| The enemy | nothing: he is not told |

Who changes sides, squads or his rank is told what he may know now, which takes the rest from his screen. A client of the original game gets the orders and nothing else. When the commander dies or leaves, the
plan goes on; whoever has the post then can stop it. A new round begins without one.

On the wire it is one text block, `PLAN` (0x504C414E), both ways, for clients that have answered our own blocks.

## The text

```
plan 1 -1 Pincer
step signal -1 30
part arrow 2 -100 100 0 160 200 100
part position 3 -300 0
step taken 7 30
part artillery 0 100 -200
part arrow 1 0 0 100 -180
```

`plan <version> <number of the step for when it goes wrong, -1: none> <name>`, `step <signal|taken|lost|delay|placed|spotted> <control point> <seconds>`, `part <tool> <squad, 0: all> <x z> ...` in metres.

All of it is there with `openbf2.command.plans`, [a line of the mod](mod-functions.md).
