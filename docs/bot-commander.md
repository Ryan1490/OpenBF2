# Bot commander and the orders of a player

[CHOSEN, not recovered] The top layer of the [bot brain](bot-brain.md): it knows what its side has, gives each
squad a mission, follows it to its end and writes down why. It also carries what a player orders, to a squad of
bots or to one bot. Everything runs on the server.

```text
rem ai\AIDefault.ai
aiSettings.commanderSystem Advanced
rem the squads and the soldiers below it
aiSettings.squadSystem Advanced
aiSettings.botSystem Advanced
```

`Legacy` is the default and leaves the shipped commander alone: without that line nothing here runs, and a match
is the same line for line. With `squadSystem Legacy` the squads get the same orders the shipped way, but only the
squad layer knows how to destroy, to repair, to follow or to regroup.

## Files

| Where | What |
|---|---|
| `Code/BF2/AI/AIDLL/AI/Brain/CommanderBrain.cpp` | the commander of each side: picture, plan, assets, missions, orders of players |
| `.../Brain/CommandRules.h` | his rules, without the engine; tested by `Code/Tests/bot_commander.cpp` |
| `.../Brain/WorkBrain.cpp` | a charge at an installation of theirs, a wrench on one of ours |
| `.../AIBot/SquadManagerStaff.cpp` | the AI squad of the bot at the post; bots without a squad |
| `Code/BF2/Game/Command/CommandServer.cpp` | the desk: what the server alone judges, and the messages |
| `Code/BF2/Game/Command/CommandDesk.h` | the interface between the two, `IBFCommander::desk()` |
| `Code/BF2/Game/Command/CommandLink.h` | the text of the messages, without the engine, same test |
| `Code/BF2/Game/Command/CommandEngine.h` | for a page of the client: `state()` and `send()` |

`aidll.dll` and the executable go together: the desk is a new virtual slot.

## What he does

Every `Command.think` seconds (twice that without a satellite and without a UAV trailer, if his side had one):

1. **Picture.** His squads, alive and where; his assets and their timers; the installations; the enemies *somebody of
   his side has seen* in the last `Command.knows` seconds, or whom the drone or the scan shows. Never the real position
   of anybody else. The drone and the scan are read in one place, `IDesk::sightings`.
2. **Need.** Tickets, flags and the time left give one number, how badly he has to attack (`needToAttack`).
3. **Jobs.** Each open objective is one: to take, or to hold when it is his. So is an installation of his with enemies
   near it, and one of theirs when a squad with a charge is close. When every flag is his, two squads out of three wait
   before their base. He reads `Objective` and `Stake`, never the mode: roles and sectors count (`isFor`).
4. **Who.** Always the pair of squad and job that is worth most, by value, distance, how many are on it already, and
   what the squad has in its hands. Who is on something stays on it. A flag of ours that a squad cannot reach in time
   is hardly worth it: it is lost before they are there.

A mission ends with a report: `taken`, `destroyed`, `repaired`, `quiet`, `there`; or it is given up: `lost`, `nobody`
(all dead), `place` (no way), `tool`, `stuck`, `time`. A squad that failed at something does not get it again at once.

The shipped order goes out with each mission, so every player sees it on his map, on any client, and a squad led by a
player can accept it or not. The shipped strategy keeps the spawn points and gives no orders any more.

### Assets

| Asset | When |
|---|---|
| Artillery | on enemies known at a flag that is not ours, `Command.strike`; never within `Command.spares` metres (150) of where the other side comes in from the beginning of the round, a base that nobody can take or the only flag that it began with, as long as it has it and no other flag is nearer, unless a player asks for it; never within `Command.safe` metres of one of ours, nor of where a squad of ours will be before the last shell. Between two salvos of his own 0.8 to 1.5 times `Command.guns` seconds (100; retail 60); a place where shells came down in the last three minutes counts `Command.again` of what it would (0.5) |
| Drone, and any other that looks | over the place that is about to be attacked and of which the least is known |
| Jammer | over that place instead once two of them are known there and ours are within 170 m; over one of ours whom a missile has found; decoys far from an attack, one time in four; `Command.jams` seconds apart, -1: never |
| Strikes and drops of a mod | see [the assets](command-assets.md#bots) |
| Scan | every `Command.scan` seconds; what only he sees he tells the nearest squad, once |
| Crate, vehicle | when a squad asks: hurt, or far to go on foot with nothing to drive. A player at the post is asked for them, and for shells, by the bots who lead ([his page](commander.md#what-he-is-asked-for)) |

Measured on the shipped guns: the first shell comes down 16 to 22 s after the word is given, the last after 46 s, up to
55 m off. Bots of both sides keep clear of a barrage for that long.

A retail dedicated server refuses the commander of the AI his three messages for want of a sender, so it never had any
of this there. The desk calls the managers of the game itself. Timers are those of the server.

Squad leaders ask by themselves; a player who leads asks with the shipped menu. Several requests for the same thing in
the same place get one answer, and a refusal says why (`cooldown`, `allies`, `destroyed`, `flag`, `none`, `place`).

An installation of ours that is damaged gets the nearest bot with a wrench, alone, unless enemies are about; when nobody
has one, the next to come back to life brings it.

Whoever has laid charges at one of theirs gets away from them, then waits until none of his side is where they go off, up to
twelve seconds; the bots among them are told, and go to where it does not reach them until it is over (`oursAt` in `WorkBrain.cpp`, `clearOut`). A look just before he presses.

### The post

When nobody has had the post for `Command.wait` seconds and the side has at least `Command.seatFrom` men, a bot takes it:
one who leads nobody, from the largest squad. He leaves his squad, as a player does, and stays at an installation. A
player who applies, or who starts a mutiny against him, has the post at once. A bot never takes it from a player, nor
while a player is a candidate. The side is led all the same when the post is empty.

The seat follows BF2CE (AndreasLauvhjell, commits `cd6737255` and `9ae04211c`, GPL-3.0).

### Beside a player at the post

`Command.assist`: `0` nothing; `1` he proposes, each piece of advice waits 40 s for a yes or a no; `2` (default) he orders
the squads the player has not ordered, answers requests that lie there for 15 s and uses the assets the player leaves,
and does everything after `Command.takes` seconds without a sign of him; `3` he decides.

What the player leaves: an asset that has been ready for `Command.leaves` seconds (45) while he has not used it. For 20 s after each thing he does none of them is touched, and moving the pointer on the page of the
commander is one of those things (`here`, once in 8 s), so that nothing is taken out of the hands of whoever is looking for a place for it.

## Orders of a player

From strongest to weakest: what the leader tells one of his bots, what he tells his squad, what a player at the post
orders, what the AI wants. A weaker word never replaces a stronger one that still runs.

- **To a squad**: the shipped orders, on the map or by radio, and `squad` below. A squad of bots obeys and reports. The
  bots of a squad led by a player do what *he* orders.
- **To one bot** of his squad: a mission of his own, or a stance: `follow`, `hold`, `regroup`, `mount`, `free`. `stance <who> mount <x/y/z>` is into the empty vehicle that stands there.
- **What a leader means** by attack, cover, go and destroy where no flag stands: [squads.md](squads.md#orders).
- **The last word counts.** An order to the whole squad ends what he has told all of them before (`stance all ...`), and `follow`, `hold` or `regroup` to all of them ends the order of the squad, on their
  maps too. A bot whom he has posted somewhere alone stays there, whatever the squad is told.
- **With him, or where he was put.** Who is to follow, to regroup or to hold does not go off to get into something by himself, as the shipped AI has him do: only into what his leader sits in, or with
  `mount`. Who sits at a mortar or a machine gun gets up, if he is to follow or to regroup; who is to hold keeps within ten metres. And as long as he is to come to his leader, no way to him is no reason to give up: that one may stand on a roof, so they get as near as they can.
- **Kit**: with which he comes back to life next time.
- **A leader who is dead or gone** for `Command.leader` seconds: his bots get missions again until he is back.

And, for squads: a bot gives his place to a player when the squad is full; a player who joins a squad led by a bot is
asked whether he wants to lead it; when a leader goes, a player comes before a bot; the AI never moves a player to another squad, nor a bot his leader
wants to keep, or has invited; a bot the game has not let into a squad gets another one.

The two commanders do not send a drone over the same place at the same time: while one of the enemy flies within 220 metres, or has done so a moment ago, a bot takes another place or waits. Covering somebody whom a
missile has found is the exception.

### To a squad that a player leads

Such a squad gets the commander's orders, too: what it would be worth most on, whoever is on that already. It is the shipped order, with its voice and
its mark on the map, and lies with the leader until he says yes or no with the shipped keys. With his yes it counts as his own, and his bots go. A no
is left alone for three minutes, and no answer within `Command.offers` seconds for a minute and a half. He is not asked while something of his own runs, nor when a player has
the post: what that one orders lies with him in the same way. `Command.offers 0`: never.

What he asks for and is not ready yet he gets as soon as it is, when that is within `Command.promise` seconds; it is spent on nothing else until then, and nothing else goes up that would keep it from him: a drone and a jammer with one trailer (`asset.group`) are one in this.
A line `ask <asset> x/y/z` asks for any of them, those of the mod included (docs/command-assets.md). Whatever becomes of it goes to him as a refusal, with
the asset and the reason: `soon` for what he only has to wait for, `comes` for what is on its way. With a player at the post the server keeps what the game has no request for, shows it to him
(`want <squad> <asset> x z`) and takes his no (`deny <squad> <asset>`): [What he asks for](squads.md#what-he-asks-for).

Bots answer over the radio: one for all of them, the one who is meant, or the bot who leads, who also accepts the order of a player at the post the
shipped way. "Negative" when it cannot be done, also later, when there is no way or it has come to nothing.

## Messages

Two data blocks, `CMDS` (0x434D4453, server to client) and `CMDO` (0x434D444F, client to server). The server says `v 1`
once to each player whose client has answered the block of the kits ([kits](kits.md#between-server-and-clients)); only who
answers (`hello`) hears more, at most twice a second and only when something has changed. A retail client gets none of it.
A client only writes to a server that has spoken, so never to a retail one.

| Line, server to client | To whom |
|---|---|
| `commander bot\|- <assist>` | the side |
| `asset satellite <health> <standing> <all>` | the side |
| `timer scan <left> <whole> <because of damage>` | the commander |
| `squad <n> <mission> <going\|engaged\|done\|abandoned\|refused> <target> <metres> <seconds> <why>` | the commander; a leader for his own |
| `bot <player> <stance> <kit> <mission> <state>` | the leader |
| `advice <n> <squad> <mission> <target> <why> <seconds left>`, `repair <post> <player> <metres> <seconds>` | the commander |
| `down <player> <seconds>` | his squad, the commander |
| `measured 1` | whoever gets what the drone sees as measurements ([radar](ability-radar.md#missions)) |
| `jam <map> <lock> <picture>` | whoever is jammed: 1 for what does not work now |
| `zone <n> own\|other <x> <z> <radius> <seconds> <effect> <squad>` | the side whose it is; `other`, about where it is, the commander of the other one |
| `goes <n> <x> <z>` | the same, for what flies: metres a second, eastwards and northwards |
| `personal <player> <mission> <x> <z>` | that player, who has been told something alone, and his leader |
| `set <squad> <asset> <notches>` | the commander: how that squad would like to have what it asks for |
| `refused <what> <why>` | whoever asked |

| Line, client to server | Who may |
|---|---|
| `squad <n> move\|take\|hold\|destroy\|repair\|none <x/y/z or object>` | the commander; a leader for his own |
| `bot <player> ...` the same, `stance <player\|all> ...`, `role <player\|all> <0..6\|free>`, `keep <player\|all> yes\|no` | the leader |
| `set <asset> <notches or ->` | a leader, before he asks for it |
| `advice <n> yes\|no`, `first <guns\|satellite\|uav>`, `asset <name> <x/y/z or s and a squad> [<notches>]` | the commander |

The server judges each line: side, rank, squad, inside the combat area, eight in a row and four a second. An object has to
be an installation: the place of anything that moves may be unknown to the team.

`aiSettings.command <player | -side> <words>` does the same from the server console; `-1` and `-2` speak for the commander
of a side, and for the leader of the squad a bot is in.

A client has `openbf2.command.say "<line>"` for the lines of the second table, `openbf2.command.state` for what the server
has told it, and `openbf2.command.ask post|resign|mutiny|leave|<squad>` for the buttons of the shipped squad menu.

## Settings

`aiSettings.setBrain <name> <value>` or `ai\Brain\Commandant.ai`. Defaults and limits: `BrainSettings.h`, group `Command`.

How often he uses what he has: `Command.guns`, `Command.drones`, `Command.scan`, `Command.jams`, `Command.men` (out of the sky) and `Command.ships`, in seconds between two of them besides the time that each needs until it is
ready; `-1`: never. He still answers what a player asks for. The page where a match is made has the first four of it but the jammer (*Commander*; [match-rules.md](match-rules.md)): `botGuns`, `botDrones`, `botScans`, `botMen`.
`Command.side 1` gives only that side a commander, to compare.

## Log

`Commander.log`: each mission with its reason, each contact, arrival, report and give-up; each asset with its reason or
why not; every 30 s tickets, flags, squads, what is known and the state of the assets. Each order of a player, and each
refusal.

## Not done

- Aircraft and boats: a mission says where, how is theirs.
- Mines (`SquadOrder` 9) are taken as an order to hold the place. Bridges are left to the shipped repair behaviour.
- The assets are the shipped five. Those a mod adds, the reach of the commander from his post, installations cut off with
  their flag, jamming and battle plans are designed, not built.
