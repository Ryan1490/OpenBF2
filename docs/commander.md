# The page of the commander

`[CHOSEN, not recovered]` as a whole. The fourth tab of the page on which a player comes in, and what the key of the commander opens in place of the screen that the mod has for him. The
game's side is `Menu/Modern/ModernMenuCommanding.cpp`, the page `Menu/Modern/ModernMenuCommand.cpp` and `pages/command.rml`.

It uses the orders, the requests, the assets and the votes of the game, by the same calls as the original screen, so it works on any server. A server with our bots tells more
([the commander of the bots](bot-commander.md)): what each squad is at and how long it still needs, why an asset takes longer, and the state of the installations to everybody.

## For the commander

- **Squads**: who stands, how each man is, the order and how it goes. Without one: in amber. A click chooses a squad, the circle with its number adds one, and so do the keys 1 to 9.
- **Orders**: attack, defend, go, destroy wait for a click on the map; regroup and hold go to where the leader of the squad is. **The right button** needs no order: on an enemy flag it is an attack, on his own a
  defence, anywhere else the way there.
- **Requests**: what the squads want, two that want the same as one, and the advice of the AI. *See* shows the place.
- **Assets**: ready, on, or how long still. A click arms one, the next click on the map uses it there. One that this map does not have is not mentioned; one whose installation is destroyed says so.
- **Installations**: their state; a click tells the bots to repair that one first.
- **The map** is that of the other pages with his side on it, the enemies that the game would mark now, the squads by number, the requests and the drone with its circle.

## For everybody else

The same tab says who commands, with a button to ask for the post or to vote against him, what the squads are at, the installations as far as the server tells it, and what is in the air. How the men
of other squads are is for the commander alone.

## Settings

| Setting | Values | |
|---|---|---|
| `command.page` | `modern`, `original` | What the key of the commander opens |

`pageBuilder.setFeature commandPage 0` takes the tab away, and the key opens the screen of the mod.

## The level itself behind the map

Close enough, the map goes over into the level: the picture of the ground gives way to the world, seen from straight above, and everything that is drawn on the map stays where it is. *Live* over the map goes there at once.

- **Never nearer than the original.** The camera that the mod gives its commander (`MultiPlayerOverheadCamera`: its height and its `fOV`) says how much of the level is seen at least. Ours looks down without
  perspective, from the same height, so mist, models and what a server sends are those of that camera.
- The camera of the game goes along (`setCommanderToOverheadCamMode`, `CommanderCamEvent`): a server sends what is around the place that he looks at, and his soldier stays where he is, as with the original screen.
- **It comes over the satellite dish.** Destroyed: no live picture, the map stays. A map without one has none.
- `pageBuilder.setFeature commandSky 0` leaves the map alone.

Further away than that it is always the picture of the level with what his side knows on it: that costs the same on any map.

## The enemies on it

`Bf2MenuMapNode::seen` lists those that the original map would show, by its own marks: spotted by radio, by the turning line of the drone, by the scan. The original looks at the drone and at the scan while it draws its
map, so this has to be asked with every picture while the page covers it. Nothing is shown here that is not on that map.
