# Orders: the wheel, the radio and the line

`[CHOSEN, not recovered]` as a whole. How a squad leader and a commander give orders during a match, and how they answer. All of it ends in the orders, the requests and the answers of the
game itself, so every server and every client understands it; only what goes to one bot alone needs a server with our bots
([the commander of the bots](bot-commander.md)).

| | Code | Tested without the engine by |
|---|---|---|
| Which slice, who is meant, what is sent | `Game/Orders/OrderWheel` | `Code/Tests/order_wheel.cpp` |
| Which message a key answers, and what is shown | `Game/Orders/RadioList` | `Code/Tests/order_radio.cpp` |
| The game's side | `Menu/Modern/ModernMenuOrdering.cpp`, `ModernMenuRadio.cpp`, `Menu/OwnWheel.h` | |
| What is drawn | `Menu/Modern/ModernMenuField.cpp`, `pages/field.rml` | |

## The wheel

A leader or a commander holds the key of the rose (`GITacticalComm`, T). What he looks at when it opens is what the order is about: a flag, also one far away on which his view rests, a vehicle, an
installation, or the ground.

- **The mouse** chooses one of eight orders; a click gives it, the other button or letting go of the key gives none.
- **2 to 6** choose soldiers of his squad, else all are meant. An order to some alone reaches bots; a player gets the orders of the squad. For a commander 1 to 9 are squads; without a choice
  it is the one that is nearest to the place.
- **The wheel of the mouse** goes to the requests on the right: artillery, drone, supplies, a vehicle. For a commander they are his own means, with the seconds that they still need.
  Where a map gives several vehicles it goes on through them, in a list below the last one: which one falls, or which one a leader asks for (`docs/command-assets.md`, *Vehicles*).
- What makes no sense there is dim.
- A member of a squad, and a mod without `openbf2.hud.orderWheel`, keep the rose of the mod. So does who sets `field.wheel` to `original`.

He keeps walking and looking where he looked: only the mouse and the two triggers are for the wheel while it is open.

## The radio

What waits for an answer is a list on the right: the questions of the game (somebody wants to join, an invitation, an order of the commander, the post, a vote, a team kill), for a commander what the
squads want, and the advice of the AI. Two squads that want one thing at one place are one message. What he is told — an order done, given up or refused, and why — stands
there for eight seconds.

| Key | Setting | |
|---|---|---|
| Y | `radio.yes` | Yes. Page up of the game works as well |
| U | `radio.no` | No. Page down as well |
| I | `radio.next` | The next message |
| O | `radio.line` | The line |

- The oldest message gets the answer. For a third of a second after it has changed a key does nothing, so that one that was meant for the message before does not answer the next one.
- *Yes* to a request uses the asset at the place of the request. When it is not ready, the request stays and he hears why.
- `field.radio`: one message at a time, all of them, or never; without a choice it follows `field.level`. With *never* the lines and the keys of the game are as they were. The lines of the chat for these
  questions are only left out while the list is on the screen.

**The answer to the commander.** A leader who says yes or no is heard by radio in the original game, and nowhere to be read. The page of the commander has it in its log
and among the lines over the map, and the line of that squad says *no answer yet*, then *accepted* (`command.asked`, `command.agreed`). A squad of bots answers nobody: once it
is at what he has told it, the same line says so. What the radio list tells anybody is also told over the maps of the pages, for they cover that list.

**What a squad has asked for** stays on the map of its own page until the commander has answered: a yellow circle with the asset and for how long they have waited.
A leader asks a bot at the post for what the mod adds as well, a jammer or a paradrop: those have buttons beside the four of the game, each with the time until it is ready (the line
`ask` of [the bot commander](bot-commander.md)). A player at the post is asked for the four of the game alone, for that is what the game can tell him.

**What the commander answers** stands over the map of every page, in the list of kills and radio, and in the corner of the game: *Refused*, with the asset and the reason (`radio.why.*` of the texts), or *Granted* when it is
his as soon as it is ready.

## The line

O opens a line in which two or three letters of a squad and of a place are an order: `b pow` is *Bravo: attack Power Plant*. The arrows choose among what it may mean, Enter sends it. A leader writes the name of
one of his bots in place of a squad. While it is open the keyboard is for the line alone, as with the chat.

## For a mod

`openbf2.hud.orderWheel`, `hud.radioList` and `hud.orderLine` are [a line of the mod](mod-functions.md) each. Which slices the wheel has: `wheel.orders` and `wheel.asks` of [contents.con](pages.md). The pictures are `images/order_*.png`, the words `order.*`, `radio.*` and `line.*` in the texts of the
pages; both can be replaced ([the pages](pages.md)).
