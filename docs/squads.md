# Squads

**Status: [CHOSEN, not recovered].** None of this is in Battlefield 2 1.50.

A page of the squad beside the page of the spawn, the squad at the side of the screen while one plays, and on the server a few rules about who leads a
squad and who stays out of it. The squads themselves, their orders, their voices and their points to come in are those of the game.

Each part goes away by itself: [what a mod and a player can change](#what-can-be-changed).

## The page

`Menu/Modern/pages/squad.rml`. It has the second tab of the [page of the spawn](kits.md#the-page-of-the-spawn), so it is there while a player waits to
come in, and when he opens that page from the match (Enter in retail). Next time the page opens at the first tab again.

Two views, and a button for each: *My squad* and *All squads*. Whoever has no squad, or commands, has the second one alone.

- **Who is in the squad**: he himself on top, and then who needs something: who lies on the ground, then who has less than 40 % of his health, then who has called for
  a medic, for ammunition or for a repair in the last 12 seconds (as long as the map of the game shows it), then the others in the order of the squad.
  The order changes with these states alone, not with every point of health: a list that jumps cannot be clicked. The number beside a name is the one on the
  map, and stays with the player.
- **One of them** is chosen: his health, class, vehicle and distance. A leader also sees what the members of his squad hold. Nobody sees
  that of other squads.
- **While the player is dead** the game is seen through [the camera](cameras.md) of whoever is chosen, under the rules of `openbf2.kits.squadView`. Where a commander's cameras need a
  dish that does not stand, *His eyes* is grey and the page says why.
  From one mate to the next the picture of before is kept and fades out over the new one. In that one picture the view stays as it was, with its own tilt and width: the vehicle of
  the next mate has no say in it yet.
- **While he lives the map** has the middle of the page, as large as that of a commander: all of his side in blue, his squad in green with its numbers, the enemies that have been seen in red
  ([which ones](commander.md#the-enemies-on-it)), what falls out of the sky, and where the squad has been sent: a chip with the order, green from its leader and orange from the commander, and a line to it.
  In the list of all squads each has the colour of its men on the map.
- **What a leader does**: names the next leader, removes somebody (a second press confirms it), invites, locks and opens the squad with the padlock beside its name,
  and accepts or declines the order of the commander. While he lives he has a column at the right for all that is between him and his commander: *What he asks for*, below. Whoever he picks in the list
  takes the place of that column, and the cross gives it back; the map does not move for that.
- **A squad of his own** takes one press, and has the next name of the game. *Name it* beside that opens a line for ten letters, as the original screen had (`CreateSquadNameBox`); Enter or *Create* makes it, Escape
  puts the line away. Only plain letters are sent: every client of his side writes them with the letters of its own HUD (`spawning::squadNamed`).
- **All squads**, one below the other as in the original game: number, name, padlock, how many are in it, the button to join, to ask or to leave, and below each the men that are in it once it
  is unfolded. Its men stand out on the map then. Whoever has no squad is at the end. A leader with room left has a button to invite beside each name.
- **A bot who is invited comes at once**, also out of the squad of another bot, as `SquadManager::inviteToSquad` does it in retail. On a server of ours one who lies there or waits to come back
  comes once he stands, within a minute; he stays, for the AI moves him to no other squad; and one whose leader is another player is not taken away from him (`squads::calls`).
- **What a member does**: comes in at the leader, mutes a player, leaves, or goes straight to another squad. The HUD of retail wants him to leave his own
  first; its server moves him by itself (`Squad::addToSquad`).
- **The key of the squad screen** opens it in a match, whether he leads or not; for a commander it opens [his page](commander.md). Both screens that the game has for squads (`BF2HudManager`, modes 17 and 18) are
  replaced wherever something asks for them (`OwnSpawnPage::squads`). Where a mod has taken the page away (`squadPage 0`) they are there as before.
- **Without a squad** he can also make a new one. Who has died and is not back yet can neither make nor join one, as in retail (`SquadManager::addToSquad`), and the page says so. In a full squad
  with bots one of them makes room ([the commander of the bots](bot-commander.md)).
- **Into a squad that a bot leads** he comes as a member. The game asks him whether he wants to lead it (HUD 36), as retail does, and *Take the lead* stays on the page.

## Orders

A leader who lives has a row of orders below the map, for his whole squad or for the bots that he picks in the row above it, those of [the wheel](bot-commander.md) (`wheel.orders` in `contents.con`). Attack, cover, go and
destroy wait for a press on the map, which takes the flag it is on; so does *into a vehicle* when he is on foot, and the empty vehicles stand out until then. The others are about him or about where each of them stands, and go off at once. A press of **the right button** on the map puts away what he has in his hand; with an empty hand it opens a menu with all of that for the place that he is on
([the same menu](commander.md#the-right-button) as that of a commander). The players of his squad get the order of the game itself, its bots what it does not know as well (`ordering::gives`, judged by the server like those
of the wheel).

**One man alone.** With somebody chosen in the list, or by his mark on the map, an order goes to him and to nobody else. A bot does it. A player reads it on his page, *For you alone*, with its ring on the map, and so
does his leader; it ends when he is there, after five minutes, when he changes his squad, or when the leader takes it back (*Take his order back*; `personal` line of the state, `tellAlone` in `CommandServer.cpp`).

**What his bots do with it.** On a flag an order is what it is in the original. Elsewhere, and only from the leader of the squad (`fromOrder` and `boards` in `CommanderBrain.cpp`, `judge` in `CommandRules.h`):

| Order | On a flag | Anywhere else |
|---|---|---|
| Attack | They take it | They clear the place, 25 m around it, and hold it until nobody has shown himself there for 45 s |
| Cover | One of ours: they guard it | They do not go there: each takes another place 20 to 60 m away from which he sees it, behind something if he can, and shoots at whoever shows himself (`watchOver` in `SquadBrain.cpp`). A vehicle of theirs keeps 45 m off, on the side that it comes from (`keepsAway`), and lets them out there |
| Go | | As fast as they can, without a stop to fight, whoever shoots, in anything that gets them there; a driver waits 6 s for the others, and lets them out there. 30 s later they are free again |
| Into a vehicle | | Into the empty one that he points at, the wheel first, the nearest men first. One seat is kept for him when he stands beside it, and who has no seat goes with him. There they wait for the next order, and drive off with it. With nothing to take there: into the one he sits in |
| Destroy | An installation within 40 m: they destroy it | An enemy vehicle that his side has seen in the last minute, or that he has before his eyes: they go after it wherever it drives and stop 40 m from it, from where the launchers and the charges go on by themselves. A minute without a sight of it ends it. With nothing of the kind there it is an attack |
| Hold, regroup, follow | | As before |

- One man alone does the same, and his own order goes before that of the squad. The last word counts.
- A sniper of theirs lies in wait only for what they attack or hold, there and at no other flag; for anything else he is with them ([bot-snipers.md](bot-snipers.md)). Who sits at a gun that stays where it is gets up
  when the place is more than 40 m from it.
- A place that nobody climbs, the top of a tank for one, is reached when they stand at its foot. Who falls on the way to a vehicle has done with that order: he comes back far from it.
- The server alone judges. A computer sends a place and nothing else, and hears of no enemy vehicle that its player could not see for himself: what he points at has to be in a clear line from him, within 400 m.
- A commander's orders mean what they did, also when a leader takes one over by saying yes to it.
- With the game's own order for the players of the squad goes the line for the bots. Whichever of the two comes first, *follow me* and its like stay what they are.
- The mod sets the numbers, in a file of `ai/Brain`: `aiSettings.setBrain Orders.clears 25`, `Orders.clearHolds 45`, `Orders.coverNear 20`, `Orders.coverFar 60`, `Orders.goStays 30`, `Orders.rideReach 12`, `Orders.huntReach 40`, `Orders.huntKnown 60`,
  `Orders.huntOff 40` (`BrainSettings.h`).

## What he asks for

`Menu/Modern/ModernMenuAsking.cpp`: the column of a leader. Nothing is used from here, whoever commands: they are requests.

- **The order of his commander**: what, where, how far, since when; accept, decline, show it on the map.
- **What he can ask for**, one line each, in the order of `squad.asks` of `contents.con` (`jam`, `land` and `ship` are what a mod has added of that kind). A press or the key of the line, then a press on the
  map; a scan needs no place. The letters are those of the page of the commander (`command.key.*`), and the jammer has one of its own here (`command.key.jam`). A letter that also opens the line to write in is for
  the request on this page, and the chat has its others.
- **How he would like to have it.** The arrow at the end of a line unfolds the same dials as on the page of the commander (`ModernMenuDials.cpp`): how many shells, how far around, how long, how many crates. While he has
  one in his hand the circle goes with the pointer, and the wheel makes it wider. That goes to the server before the request (`set artillery -1,40,3`), stands in it for the commander, whose yes sends it so, and a
  bot who commands does as he is told. What he has not touched is as the commander likes.
- **The chat** is stacked from below, on this page and on the one to come in: the line he writes in is always there, and of the last `chat.shown` lines the oldest go out at the top, each as a
  whole, where there is no room for all.
- **What has been said**: what he has asked for, what the commander has answered, and what his squad and his commander say by radio. *Show all* gives it the whole column.

| The line says | When |
|---|---|
| ready, or which vehicles can fall | the commander has it now |
| in 0:41, running, busy | as on the page of the commander |
| destroyed, its flag is lost, nothing left | he cannot have it: the line cannot be pressed |
| asked for 0:06 ago | he waits for an answer: 60 seconds, then it is forgotten |
| granted, in 0:41 | it is his as soon as it is ready |
| accepted, comes to Reactor Towers | it is on its way |
| refused: the guns reload | and why, as far as anybody has said it |

The server tells every leader how the assets of his side stand; no more than his commander knows, and nothing of the enemy. On a server of the original game he sees what his own copy knows: which installations stand.

**Who answers.** A bot at the post: `answer` in `CommanderBrain.cpp`, at once, or when it is ready if that is soon. A player at the post: with the buttons of his page, or yes and no of [the radio](orders.md#the-radio).
For shells, a drone, a crate and a vehicle that is the request of the original game, so it works with everybody, and what comes back is his voice (`artillery_accept`, `uav_deny` ...). A scan and what a mod adds the game
has no request for (the squad that has asked for a scan sees what it finds, on its own maps): our server keeps those for him for a minute (`want` lines of `CommandLink.h`, `s_wants` in `CommandServer.cpp`), and his page has them among the others. With a commander who plays the original game
those lines are not there. After 15 seconds the AI answers in his place, where it helps him at all, and never what he has already turned down.

`Game/Orders/AskBook.h` keeps what has become of each request, without the engine: `Code/Tests/ask_book.cpp`.

## During the match

`Menu/Modern/pages/field.rml`: the squad at the left of the screen. *Options, Interface* says how much of it there is.

| Mate | Discreet | Normal | Full |
|---|---|---|---|
| lies on the ground, is hurt, calls for somebody | all of him | all of him | all of him |
| is fine, or waits to come back | - | name and health | all of him |

While the player talks himself, a line above it says to whom: his squad, or the commander.

"All of him" is his class, his name, what is wrong and how far away he is. For who lies on the ground that is how many seconds he can still be helped up:
the server tells for how long one lies there, and the client counts from when it saw him fall. The names over the heads are those of the game, which has
an icon there for his vehicle and for his calls. *Your squad* (`field.squad`) goes over that: never, only who needs something, or always
everything. A key that the player chooses (`field.key`, none at first) hides it and brings it back; the next level begins with it again.

It is there while the HUD shows the match itself, a rose of orders or the choice of a weapon, and not over its maps and lists, for the commander, or
without the HUD (`renderer.drawHud 0`). It lies in a document of its own that stays loaded. The match is asked five times a second, and nothing is laid out
again until something in it changes.

## Marks

With `openbf2.squads.marks <seconds>` in the `openbf2.con` of a mod each member can point at something with a key (*Options, Interface, Quick mark*; it has none at first). His squad sees where, bots as well, for so many
seconds; the same key twice within half a second means danger. Each member has two marks at a time, and may set one every 0.6 seconds.

What it looks like is the business of the HUD of the mod: `Mark1` to `Mark8` ([the HUD](hud-extended.md#marks-contacts-the-missile)). Without such lines nothing is drawn.

The mark is the place that he looks at, as his client has traced it to the first thing in the way. The server passes it on as it is, to his squad alone, and says nothing about what stands there: a mark on an enemy
stays on the ground when that one walks away. Bots of the squad look there.

## Who leads

The rules of the game stay: a squad has a leader, and when he leaves the next one is found as in retail. On top of that, on a server of ours:

- **The leader names the next one.** Once a minute at most, and the squad cannot come in at the new one for 20 seconds. Without both, a squad would
  jump across the level from one leader to the next.
- **A leader who does nothing is replaced.** When no key, no button and no movement of the mouse has come from him for three minutes, the members can take
  the lead. The first who presses has it. The time begins anew with each round.
- **Nobody has to lead.** Where a bot leads, the game asks whoever has come in whether he wants to. *Stay a member* on the page says no for as long as he is in that squad, like the no in the game itself, and so does
  naming somebody else: the question does not come back.
- **A bot gives the lead to a player who asks**, at once. Where the bots know orders ([the commander of the bots](bot-commander.md)) a leader may name a bot, and so be rid of the lead.
- **Who was removed stays out** until the end of the round. Retail takes only the invitation away, which counts for a locked squad alone, so
  he is back a second later. An invitation of the leader lets him in again. He is remembered by name, which one player has at a time: the number of
  a player goes to the next one. When nobody is left in the squad, it is forgotten: the next squad with that number has removed nobody.

`Game/Squads/SquadRules` has the rules without the engine, `SquadEngine` the server.

## Console

For a server, in its settings, by its console, Python or remote administration:

| Command | Default | |
|---|---|---|
| `openbf2.squads.nameAgain <seconds>` | 60 | between two leaders whom a squad names itself; 0: no limit |
| `openbf2.squads.spawnAfter <seconds>` | 20 | until the squad may come in at the leader whom it has named; 0: at once |
| `openbf2.squads.idleLeader <seconds>` | 180 | a leader who does nothing for so long may be replaced; 0: never |

All of them go up to 3600. The page *Create a match* has the last one for a match that others can join (`idleLeader`, [match rules](match-rules.md)).

## What can be changed

| Who | Where | What |
|---|---|---|
| a player | *Options, Interface* | `field.level`, `field.squad`, `field.key` |
| a player | *Arrange this page* | where the blocks of the page of the squad stand |
| a mod | `openbf2.pages.squad` | the page of the squad, and the tabs |
| a mod | `openbf2.hud.squadList` | his squad at the side of the screen |
| a mod | `openbf2.squads.nameAgain`, `openbf2.squads.idleLeader` | leaders are named and replaced, and after how many seconds; on the server |
| a mod | `Menu/Pages/squad.con`, `Menu/Pages/field.con` | place, size, colours and letters of every block ([pages](pages.md)) |

None of it needs Python or a file of the mod.

**Yes and no** (`GIYes`, `GINo`) are on Page Up and Page Down in retail, far from the hand that is asked. They get Y and U as their second keys, once for each
profile (`player::offerKeys`). A second key that the player has already stays, and a key that anything else uses is not taken. *Options, Controls* changes them.

## Between server and clients

| What | How | Who gets it |
|---|---|---|
| when the squad may name again and come in at its leader, whether he does nothing, for how long one lies on the ground | data block `SQDS` | who has answered `KITR` ([kits](kits.md#between-server-and-clients)), when it changes in a way that he cannot count down himself |
| to name a leader, to take the lead | data block `SQDO`, at most 64 bytes | the server, from a client that has got `SQDS` |

Both are text, one fact a line; a line that nobody knows is skipped, so either side may be newer (`SquadLink.h`). The server judges every wish by what it
knows itself: who leads, who is in the squad, how long the leader has been quiet.

- **On a retail server** the page and the list work. Naming and replacing a leader are not offered.
- **A retail client on our server** gets no block that it does not know. It feels the 20 seconds, and that who was removed stays out: the HUD tells him that
  the squad is closed (`ECHud` 12), as for a locked one.

## Tests

`Code/Tests/squad_rules.cpp` has the rules and the two blocks, `Code/Tests/squad_engine.cpp` the real `SquadEngine.cpp` on a server of a few lines, without a
network and without files of the game. `Code/Tests/ModernMenu/page_picture.cpp` draws the page and the list (`squad`, `field`).
