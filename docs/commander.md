# The page of the commander

`[CHOSEN, not recovered]` as a whole. The fourth tab of the page on which a player comes in, and what the key of the commander opens in place of the screen that the mod has for him. The
game's side is `Menu/Modern/ModernMenuCommanding.cpp`, the page `Menu/Modern/ModernMenuCommand.cpp` and `pages/command.rml`.

It uses the orders, the requests, the assets and the votes of the game, by the same calls as the original screen, so it works on any server. A server with our bots tells more
([the commander of the bots](bot-commander.md)): what each squad is at and how long it still needs, why an asset takes longer, and the state of the installations to everybody.

## For the commander

- **Squads**: who stands, how each man is, the order and how it goes. Without one: in amber. A click chooses a squad, the circle with its number adds one, and so do the keys 1 to 9. The arrow unfolds it: each man, his health, what he is in, and his camera. A click on a mark on the map chooses its
  squad, too. On the map its leader is a disc with the number, its men are small marks that point to where they look, and where it is sent stands a chip with
  the order and the number, with a line to it. The colours are those of the original map ([below](#the-colours-and-the-marks)); a chosen squad has a white line around it.
- **Orders**: attack, defend, go, destroy, repair wait for a click on the map, and take the flag or the installation that the pointer is on; regroup and hold go to where the leader of the squad is, and the page says so when he is
  dead and nobody has got them. A commander who waits to come in gives orders as well: every server takes them. **The right button** puts away what is armed; with an empty hand it opens [its menu](#the-right-button).
- **Requests**: what the squads want, two that want the same as one, and the advice of the AI. *See* shows the place. On the map each stands where it is wanted and blinks; a press on it asks yes or no there.
- **Assets**: ready, on, or how long still. A click arms one, and its circle goes with the pointer; the next click on the map uses it there, and where shells are on their way the circle stays until they are down. One that this map does not have is not mentioned; one whose installation is destroyed, or stands at a flag that the side has lost, says so. A mod can change the five of the game, let him choose shells and radius before he fires, and add its own: [command-assets.md](command-assets.md).
- **Installations**: their state; a click tells the bots to repair that one first, or to take back the flag that it was lost with. While he is dead or has not come in yet, the page says that and not that he is too far away.
- **Map, Cameras** are two views of the same page. The second has the picture of [the camera](cameras.md) of one man, on his helmet or on his vehicle, what is heard there, and beside it
  [what he has done in this round](records.md). An order or an asset that is armed goes to the place that one clicks in the picture.
- **The map** is that of the other pages with his side on it, everything that moves gliding from one look of the page to the next, the enemies that the game would mark now, the squads by number, the requests and the drone with its circle. A thin circle around a vehicle of his side with somebody in it, with a beam where he is told whom it finds ([radarShare](ability-radar.md)), is as far as the radar of that vehicle reaches (`ObjectTemplate.Ability.radarRadius`); whom it sees is for its crew, as in the original game.

### The right button

On the map, with nothing armed, it opens a menu beside the pointer (`ModernMenuMapMenu`, `pages/mapmenu.rml`): the name of the place, the squads, the orders and the assets, each with how long it still takes. One press
gives the order to the squads that are chosen, or uses the asset there. Orders are grey until a squad is chosen. Escape, the cross, a press elsewhere on the map or on a button of the page close it.

- **Report here** (`menu.marks`): what he has seen at that place, as `Radio.sendSpottedMessage` of the map of the game (mode 21): with an enemy within 25 metres whom his map shows it is he who is told of, else that
  place and what stands there. His whole side has the mark for 12 seconds, bots know of it, and every server and client understands it. The guard of the game against too many of them holds here too.
- **Say to the leaders** (`menu.words`): the words of the radio of the original commander (`HudElementsCommanderRadio.con`): what is ready, well done, do better, follow your orders, artillery is coming. They go to the
  squads that are chosen, or to all. What is not ready cannot be offered. A leader with a client of OpenBF2 answers an offer with one key: then he asks for it where he looks to (`radio.offerSeconds`, 20).
- **Write to the others**, below his squads, as on the screen of the original commander: the last lines that somebody has typed (`command.heard`, 3; what the game itself says of the match stands on the map and in the
  log), and a line for his own. A press on *Write* opens it, a press on what stands before it chooses between all and his side. Of his three keys to write in the match those work here that the page does not need
  (`CommandPage::takes`); as delivered that is K. Enter sends, Escape puts it away.
  His page stands on the game's own screen for a commander, and while that is up the game sends what is in the line of that screen: the page fills it (`spawning::say`).
  As in the original game nobody hears the dead but the dead, and who has not come in yet hears nobody.
- **Look for** a class or a kind of vehicle, above the list of *Show* (`MiniMap.setPaintKit` and `setPaintVehicle` of the original): those stand out on the map, a man with the picture of his class, and the rest of his
  side go pale until he presses the pill on the map or closes the page. Several at once are possible. The number beside each says how many of his side live, on foot or aboard; a vehicle stands out for the class of whoever
  sits in it, too. The enemy is never sorted. `chief.seeks` of `contents.con` says which of the two are offered, `classes` and `vehicles`.

### An arrow is an order

A pull from the mark of a squad, with the left button held, sends it to where he lets go: a flag that is not his own is attacked, his own is held, to any other place it goes. If the squad is one of those that he has
chosen, all of them are sent. Anywhere else a pull moves the map.

**One after the other.** With Shift, for the arrow and for attack, defend and go of the buttons, the order waits until the squad is done with the one before: the flag is taken, or its leader is there, and where it is to
defend, for twenty seconds. Four can wait for each squad; the map has them as further lines. An order without Shift takes the place of all of them. The server keeps them (`Game/Orders/PlanEngine`, `Chain` of
`BattlePlan.h`, tested), so they go on while he is dead, and each arrives as an order of the commander that bots, the leaders of the original game and everybody else know. A line of the mod, `openbf2.command.plans`,
turns it on; without it Shift does nothing.

### What he has in his hand is his

While he sets an asset or aims with it his page says so to the server (`here <asset>`, every five seconds, and forgotten after twelve), and the bots that fill in for him leave that one alone: neither they nor the request
of a squad take it out of his hand (`command::CommandDesk::holds`).

### One press for what flies

With a drone or a jammer in the hand a press on the map is a place, and a press on a squad goes along with it: the circle holds on to the squad below the pointer and says so before he presses. With the dial `path` on
anything but `still` the presses are the places of its way, and nothing leaves by itself; without it a pull moves the map, as always. `command.quiet` of `contents.con` lists dials, or notches as `effect/decoys`, that the page does not offer; bots and server know them all the same.

## For everybody else

The same tab says who commands, with a button to ask for the post or to vote against him, what the squads are at, the installations as far as the server tells it, and what is in the air. How the men
of other squads are is for the commander alone.

## Settings

| Setting | Values | |
|---|---|---|
| `command.page` | `modern`, `original` | What the key of the commander opens |

| `command.key.attack` to `command.key.vehicle` | a letter, a digit or a key F | What this key does on his page. Without one: the first of `command.<deed>.keys` that he neither talks nor walks with |

The tab is there with `openbf2.pages.command`, [a line of the mod](mod-functions.md); without it the key opens the screen of the mod.

### How many vehicles fall

With several of them set (`count`) as many fall as a side may still have: `gameLogic.setNumDropVehiclesForTeam`, two at once in the original game, and those that have fallen before count.
The line of the asset says how many are left, and a number that is too large for that is pale.

### His keys

The page takes the whole keyboard while it is there, so no letter is taken from the game. Options, Controls, *Commander* has them, beside the key that opens the page and those of his voice; each button shows its
own. That key closes the page as well. The two keys of the voice work while the page is open, and so are never one of these. **The keys that he walks with, and the arrows, move the map** (`player::walks`), on
every page with one: most of its width in a second, however close it is. Where one of them would be a letter below, the next one in `contents.con` takes its place: D is O then, and S is M.

| Key | | Key | | Key | |
|---|---|---|---|---|---|
| A | report who is below the pointer | S | all squads, or none | F | artillery |
| T | attack | | | | |
| D | defend | E | cameras, or the map | U | drone |
| G | go there | L | live from above, or the map | N | scan |
| X | destroy | K | write to his side | C | supplies |
| R | regroup | 1 to 9 | that squad | J | vehicle |
| H | hold the position | B | repair | | |

## What his map shows

By itself it shows what he decides by: the flags with their names, a mark with a number for each squad, the enemies who have been seen, what he has in the air, and what is asked of him. An orange mark has
nothing to do, a red one has given up what it was told. The rest comes when he wants to know more: the pointer on a flag tells what waits there; a press on it tells who of his is there (the map stays where he has
put it, so that the next press meets what he sees), who is on the way, how many enemies have been seen, and what the flag is worth; a squad that he has chosen shows its order, the way to it and its men; and from close by soldiers and vehicles appear by themselves.

*Show*, above the map, has three levels for one press, *Essential*, *Usual* and *Everything*, and below them each thing: never, close by, always. These are settings of their own, `chief.names`,
`chief.stock` (vehicles at the flags), `chief.orders`, `chief.soldiers`, `chief.rides`, `chief.enemies`, `chief.cross` (never, to aim, always) and `chief.reach`: 0 never, 2 close by, 1 always. The maps of
the other pages have the same three levels for their own ones, `card.*`. Close by is where a metre is as large as a dp of the page (`kClose` in `ModernMenuCard.cpp`).

What can be set of an asset is folded up below it: an arrow at the end of its line opens it, one at a time, and without arming it, so it can be set while it is not ready yet. Folded up, the line of the asset that he
has in his hand says it in a few words. The rest of the list stays as short as it was.

For a drone or a jammer the dial *Way* has more than one place: he clicks it place by place, or draws a part of it with the button held down, takes the last one back with the right button and sends it with the button
*Send* below the map, with Enter or with another click on the last place. Each place has its number. Green is what it has the time for, dots what it never comes to, and at the end stands how long it takes. Around
the corners the way is a curve, and that is what it flies (`route::legs`).

A cone takes two clicks: where it looks from, and which way. Its beam swings from one edge to the other on the map (`Card::drawBeam`), by the clock of the server, so whoever it finds appears when it is there; the wave
of a pulse does likewise. While it is in the air what is still ahead of it stays on the map: *Ways* in the list of the map, `chief.ways` for the commander, 1 as delivered. On the maps of the pages
*Deploy* and *Squad* everybody has the drones, the jammers and the drops of his side (`card.air`, 1), and their ways if he wants to (`card.ways`, 0).

A way, an arrow of the plan and the line to what a squad is on are drawn by one element, `<way>` in `ModernMenuArc.cpp`: they come out of nothing, widen, end in a slender head, and lie on a soft shadow.

What is written below a zone, a drone, a jammer or a drop, stays in the frame of the map and below the buttons over it, and never lies on another one: `settle` in `ModernMenuCards.cpp`, tested by
`Code/Tests/map_card.cpp`. A zone out of sight takes it along. How wide the circle is that he aims with is written below it, above it or in it, wherever there is room.

## The level itself behind the map

Close enough, the map goes over into the level: the picture of the ground gives way to the world, seen from straight above, and everything that is drawn on the map stays where it is. *Live* over the map goes there at once.

- **Never nearer than the original.** The camera that the mod gives its commander (`MultiPlayerOverheadCamera`: its height and its `fOV`) says how much of the level is seen at least. Ours looks down without
  perspective, from the same height, so models and what a server sends are those of that camera. The fog of the level is not in it, as it is not in that of the game; its [weather](weather.md) is.
- The camera of the game goes along (`setCommanderToOverheadCamMode`, `CommanderCamEvent`): a server sends what is around the place that he looks at, and his soldier stays where he is, as with the original screen.
- **The key A tells his side of the enemy below the pointer** (`command.key.spot`), with nothing else in the hand: a red ring goes about whoever is meant, on foot or in something, and what he sits in is read from the
  vehicle itself. In the live picture that goes for everybody who stands under the open sky there, on the map for those alone whom it shows. A press of the mouse tells nobody anything, and the menu of the right button
  has no list of things to report any more (`menu.marks` of `contents.con` brings it back). It is the message of the original game, and its guard against too many of them holds (`commanding::spots`). What he and others
  have reported stands in his log, and below the map of the page *Deploy* (`radio::spotted`).
- **Rounds are drawn all the way down.** A tracer is small, and the game leaves out what is small 100 metres away: from up there nobody was seen to fire (`ObjectManager::setRoundsFrom`). That goes for his gunship as well.
- **It comes over the satellite dish.** Destroyed: no live picture, the map stays. A map without one has none.
- It takes `openbf2.command.sky`, [a line of the mod](mod-functions.md); without it the map stays a map.

Further away than that it is always the picture of the level with what his side knows on it: that costs the same on any map.

## What stands at a flag that is lost

The dish, the drone trailer and the guns of a side serve it while the flag that they stand at is its own. Taken by the enemy, they are off at once, for the one who has lost them; they never go over to
whoever has taken the flag, with `teamOnVehicle` neither. Nobody's flag turns them off after 10 seconds, so that an enemy who only comes by does not, and 15 seconds after the flag is back they serve again.
What no flag owns is never touched. In the original game all of it went on serving the loser until somebody blew it up. The page says "flag lost", and during those 15 seconds "back in 0:12"; requests for it are refused by the server, whatever a client
shows, and the bots neither use nor repair it meanwhile.

That takes `openbf2.command.postsNeedFlag 1`, [a line of the mod](mod-functions.md) or of a level; without it a post serves its side as in the original game. The rule without the engine is `Game/Command/FlagWatch.h` (`Code/Tests/post_flags.cpp`),
`PostFlags` ties it to the spawners: a post belongs to the flag whose spawner has put it there.

## How far he may go

`openbf2.command.range <metres>` on the server, 0 as delivered: as far as he likes, as in the original game. With it he has to stay with what stands of his, the dish, the drone trailer or a gun, whichever is nearest:

| Where he is | What he has |
|---|---|
| Within that distance | everything |
| Up to `openbf2.command.linkRange` (0: two and a half times as far), or not on his feet | his orders, supplies and the vehicle, each with twice the wait; no scan, no drone, no guns, no live view, no cameras |
| Further away, or nothing of his stands | his orders, as any leader |

- What he loses goes after ten seconds, what he gains is there at once. The page says how far he is and draws both distances on the map.
- A side that has never had an installation on a map is not limited there. One at a flag that is lost does not count (above).
- The server asks for each request, from a client of the original game as well. A bot at the post, or nobody, is held to stand beside what is left.
- `Game/Command/Reach.h` is the rule alone (`Code/Tests/command_reach.cpp`); `CommandServer::follow` measures it, on every server, with bots or without.

## The rules of a match

The tab *Commander* of the page *Create a match* has `openbf2.command.range`, `openbf2.command.postsNeedFlag`, `openbf2.command.cameras` ([cameras](cameras.md)), `openbf2.command.plans` ([the plan](battle-plan.md)) and a switch for each thing that a commander has.
A rule for which the mod has no line is grey there ([match-rules.md](match-rules.md)).

## The enemies on it

`Bf2MenuMapNode::seen` lists those that the original map would show, by its own marks: spotted by radio, by the turning line of the drone, by the scan. The original looks at the drone and at the scan while it draws its
map, so this has to be asked with every picture while the page covers it, on the maps of a squad and of the spawn as well. It asks for vehicles in one loop and for those on foot in another, and so does this. Nothing is shown here that is not on that map. What the server measures, for his drone or for a radar, comes from `Menu/MapContacts.h`:
a mark has a number, and no name. Its sign is that of the class, not of the model: every helicopter has the same.

**An old echo looks old.** A radar tells where its beam has found somebody, and remembers that for `radarContactTime`, five seconds as delivered. A jet is half a kilometre further by then, and where a boat was a man may
swim: on the maps of the pages the mark is all there for 0.8 seconds, grows faint in the next four, and is there at 30 per cent until the beam finds him again or the radar forgets him (`contacts::Show`,
`Code/Tests/map_contacts.cpp`). A man on a ladder, a rope or a zipline, or below his parachute, counts as a man for every radar and drone (`onlyCarries`): he was a vehicle without a class before.

**Each has the arrow of the map of the game**, on that map and on those of the pages, and a vehicle turns likewise. So has a soldier whom somebody has told of with the rose or a key: he was a mere dot on the pages until 29 December
2026, and on the small map his arrow always points up in the original ([retail-fixes.md](retail-fixes.md), *The arrow of a spotted soldier*). Of one who is told of and too far away to be there for this computer the sign is that of the class
that was told (`MapSeen::type`): a tank, a helicopter, and a dot for a man. The sign is the same whoever has found him; what its point says is set radar by radar and drone by drone
with `radarDirection` (`docs/ability-radar.md`). Of a drone it is where he looks, as in the original game. Of a radar, which knows no more than places, it is where he goes, from two findings two metres apart: who turns on
the spot does not turn on the map, and who walks backwards points backwards. Who stands keeps the last one, and who has been found only once is a dot. It is the server that works this out. Of a man whom several have
found the latest finding says where he is, and the best one which way he points (`addTo` on the server, `Display::merge` on the client). Before 29 December 2026 the latest was kept whole, and as soon as any radar had
found the same man after the drone his direction was gone. A radar that has him keeps his mark lit between two turns of the beam of a drone. What a player's own vehicle finds has the picture that the mod gives it; that
turns if the mod has written a `radarDirection` for that radar, and without a picture it is the sign of the game.

A scan is told to the commander alone, and to a player who hosts the game without the network, which has no connection to him. Its line goes over the map from the west to the east (`Card::sweep`), and whom it has passed is
seen for as long as the game says (`gameLogic.satelliteScanVisibleTime`). A squad that has asked for it sees it too: one look over the whole level, on the maps of its men and of nobody else, for as long
(`scanFor` in `Flights.cpp`).

### What the drone shows

As on the map of the original game (`Bf2MenuMapNode::updateUavTarget`, BF2.exe 0x007827A0, and `updateUav`, 0x0077B280):

- The beam goes round against the clock, from the south, four radians a second. It is drawn where the server has it: `beam <zone> <tick> <milliseconds>` of the state (`CommandLink.h`) says since which tick it goes.
- Whoever it goes over has his mark in that moment: a soldier points to where he looks, a vehicle has the sign of its class. The mark goes along with him for 0.3 seconds and fades in the next 0.5; then it is gone until
  the beam comes round again. It never glides to where he is found next.
- **Also for him who has just taken the post.** The map of the original game does not show a commander his drone while his own count of its reload runs, and that count begins anew when he takes the post. A server of ours
  lets him have at once what is ready, so his map takes the word of the server (`setUAVMarker`), and a drone that is up already stays on it. Before, his first drone found people and had neither circle nor beam for him, on
  the map of the game and on the pages.
- `Menu/SweepShow.h` does this, without the engine (`Code/Tests/map_contacts.cpp`). The server measures ten times a second, so beam and marks are both shown a little late: 0.12 seconds on the computer that runs the
  match, 0.35 on another one.
- The block `RAD2` is version 4 for it: a mark has a direction, whether that is where he looks, and whether a radar has him. Whom the beam has just found is sent anew ten times a second. A client of version 2 does not answer the offer and gets the enemies
  themselves, as from the original server; so does a new client from an old server.

**A scan** leaves a dot where it has found somebody, and the dot stays there: nobody knows which way he looks. Retail keeps the number of the object and draws it where the client has it, which for whoever only
plays there is where it was sent last; on the computer that runs the match the dot walked about with him (`Bf2MenuMapNode::scanned`).

### The colours and the marks

`map.ally`, `map.own`, `map.enemy`, `map.empty`, `map.asks` of `contents.con`; as delivered those of the original map (`HudColors.cpp`): blue his side, green his own squad, red the enemy, white what nobody has.

| | Mark |
|---|---|
| Leader of a squad | a disc with its number; aboard, the vehicle with the number beside it |
| Others of his side | a small mark that points to where he looks; of his own squad with the number of the list |
| Commander | the gold star of the original game, on a dark disc (`map.commander`) |
| Vehicle with somebody in it | its picture, in the colour of whoever sits there |
| Vehicle that nobody has | its picture, pale grey, where it stands now (`fillEmpty`: 0x00778680, types 15 and 17) |
| Where his squad is sent | a green ring that breathes, with a line from its leader; what the commander wants of it is yellow |

`squads.colours side` is that; a mod that wants each squad in a colour of its own has a list of them there.

Circles: a drone is green with a beam that goes round, his own jammer violet, one of the enemy a dark hole with a red edge, or that edge alone where it only keeps his missiles from finding anything, where shells will fall orange, a place for men out of the sky blue, what his gunship reaches yellow with the ship on its way around it. Each comes and goes softly and has its word below it: what it does, how
long still and whom it goes along with. While he stands in such a hole himself all of his map is moving snow, with his own arrow in it ([assets](command-assets.md#the-jammer)).

### What falls

A mod gives the shells and the missiles of a commander the component of a bridge, so that they are on the map. The original has one sign for all those of one name, in the middle of them, and shows either side those of
both. On the maps of the pages each one of his own side has its own sign where it is, a ring goes outwards where it comes down, and of those of the enemy there is nothing. The map of the HUD does the same with
`openbf2.hud.mapShells 1`, [a line of the mod](mod-functions.md).

### His own eyes, and the flags

Whoever looks at a map while he is out there has the cone of his own view on it. A flag can be pressed even where people stand on it: the first press is for the flag, the next one for whoever is there.

## What he is asked for

The squads of players ask him, and so do the bots who lead one: shells where several enemies are known, a crate where his men are badly hurt, a vehicle where it is far to go. They ask as players do, by the request of
the original game, only for what he can send at that moment, two of them at once at the most, and the same squad for the same thing after a minute and a half. What nobody answers in forty seconds is taken back
(`askForSquads`, `followShown` in `CommanderBrain.cpp`). A leader can say how he would like to have it, how many shells and how far around ([squads](squads.md#what-he-asks-for)): it stands in the request, and his yes
sends it like that.

## When he leaves it

The HUD below goes on from mode to mode while our page is there, though none of it is drawn (`OwnSpawnPage::hides`). `BF2HudManager` leaves a change out while the HUD is not drawn (`handleHudEvent`, event 2), which is
right for `renderer.drawHud 0`. Below the page that kept half of the commander on after it was closed: his camera (`Player::setOverheadCameraEnabled`), which then got every movement of the mouse, and the sound of his room.
