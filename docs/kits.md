# Kits that players put together

**Status: [CHOSEN, not recovered].** None of this is in Battlefield 2 1.50.

A player chooses a class as before. In each place of its kit (the number keys 1 to 9, `ObjectTemplate.itemIndex`) he may ask for another thing: a
rifle of another class, a medic bag, other grenades. The kit that he gets is still the kit of the mod, with its template and its number, so
scripts, points, the commander and the bots see the class that they know. Only its contents are exchanged.

Without a setting and without a file of the mod nothing changes: every kit is the one that the mod made.

## What may be exchanged

`openbf2.kits.mixing`, or "Kits to put together" on the page Create a match ([match rules](match-rules.md)):

| Value | A place of the kit may hold |
|---|---|
| 0 | what the mod put there (the default), or what it unlocks for that class |
| 1 | also what the same class of the other army has there |
| 2 | also what the other classes of the same army have there |
| 3 | also anything that a kit of the level has there |

A thing always goes to the place that it was made for. Two things in one place stop the game in retail (`Kit::init`), so the engine never puts them
there. A weapon that the mod unlocks (`addTemplate` in an unlock level) needs that unlock of the class that has it.

With 0 the unlocks are asked for as the mod's own screen does it (`selectKitAndUnlockLevel`): one level for the whole kit, and the highest unlock up
to it stands in each place. Every server knows that, so it is also the way on a retail server, and everybody sees the weapon. The page asks for
the level that he had the last time by itself, which retail forgets with every level.

### A file of the mod

`Menu/KitBuilder/<name of the kit>.con`, for example `Menu/KitBuilder/US_Medic.con`. Where there is one, it alone says what may go into that kit,
whatever the setting is. Retail never reads this folder. The lines are not console commands: a mod can ship the file and still run on retail.

```
rem what a place is for: the name of a text of the page, slot.<name>
kitBuilder.slot 3 primary
kitBuilder.slot 5 gadget

rem what may go there, also when it was made for another place
kitBuilder.allow 3 usrif_m4_reflex
kitBuilder.allow 3 ussht_usas12
kitBuilder.allow 5 nsrif_crossbow

rem at most so many on one side at the same time
kitBuilder.limitPerTeam nsrif_crossbow 2

rem weights, and the most that the kit may weigh
kitBuilder.weight ussht_usas12 4.5
kitBuilder.maxWeight 16

rem kept for the progress of players; not used yet
kitBuilder.unlock ussht_usas12 40
```

A line that cannot be understood and a thing that the mod does not have are written to the error output (`Kits: ...`) and left out. The rest counts.

## Who decides

The server. A player sends what he would like; when his kit is made, the server takes the wish thing by thing and leaves out what is not allowed:
unknown, not offered for that place, locked, too heavy, or already carried by enough of his side. The other places keep what the mod put there. Nothing
that a client sends is used without these checks. He may ask for all the classes of both sides at once, which the page does when he comes in, and
five times a second after that; what comes on top of it is dropped (`Pace`).

A wish belongs to one army and one class, and lasts until the level ends.

## The page of the spawn

With `openbf2.pages.spawn` in the mod, a page of ours stands in place of the one that the mod draws with its HUD (`Menu/Modern/pages/spawn.rml`,
`spawn.rcss`), whether the mod has our main menu or one of its own. *Spawn screen* in the options, *Interface* (`page.spawn`), brings that of the mod back. It shows the classes, the kit with one
box for each place, what may go there, the map card with the places to come in, the squad, and the time that is left. Icons of a mod that are black shapes, for a light HUD, get the colour of the words. What a player takes is kept
in `OpenBF2Kits.txt` of his profile, by the name of the kit, and under `<kit>#unlocks` where nothing is exchanged.

- The list below the map has an entry for each flag and for each kind of vehicle, however many places there are: *RIB × 4*. A press takes the first of them, the next press the next one (*South Docks 2/4*), and the map
  shows it close by each time. So nothing has to be scrolled. A flag and a vehicle that he chooses shine on the map; only a flag has the ground around it marked where he comes in.
- The place where he was last is chosen when the page opens, or else the first one that is open. A place that is lost gives way to another.
- A thing has the name that the HUD of its weapon has: a key of the game's texts, or what the mod wrote there (`"scar-h"` is shown as SCAR-H).
- Its picture is `weaponHud.weaponIcon`, or `selectIcon` where the two files have different names: retail left the picture of a machine gun in the
  first one for its pistols, mines and bags. Most mods have put them on large pictures and left the single files out: the
  lists in `Menu/Atlas/*.tai` say where, and `ModernMenuAtlas` cuts them out.
- Squads and the post of commander are on the tabs that they have for themselves ([squad](squads.md), [commander](commander.md)), and no longer here. What follows is on this page only where a
  mod has taken those tabs away (`squadPage`, `commandPage`).
- Who is in no squad sees those of his side and joins one with a click, or makes a new one. A full one is pale. A locked one is *on request*:
  its leader is asked, as on the original screen. Who has died and is not back yet can do neither: the game does not let him
  (`SquadManager::addToSquad`), and the page says so. Where nobody commands the side, he can apply for it.
- Who leads a squad can lock it and open it again, as on the original screen. The second tab of the page is about the [squad](squads.md) alone.
- What is said is written above the kit, since the HUD is not drawn: the last seven lines of players and of the match, without the radio and
  without who killed whom. The player's keys for it (`GISayAll`, `GISayTeam`, `GISaySquad`; J, K and L in retail) open a line to write, and so does
  a click.
- What the HUD asks him (an invitation to a squad, somebody who wants to join his, a vote) has two buttons on the page (`HudQuestionManager::reply`).
- As long as he holds the key of the scores (`GIShowScoreboard`, Tab in retail) the page is away and the HUD shows them.
- The key of the console opens that over the page, as on the original screen, unless he is writing a message.
- A place that moves is called after the vehicle that it is in. That one is looked for among the vehicles of the match, a list that is kept up to date 2000 objects at a time
  (`Code/BF2/Core/SlicedList.h`, `Code/Tests/sliced_list.cpp`): a level can have tens of thousands of objects, and the page looks several times a second.
- After a death the game brings a player in again by himself, at the same place and with the same kit, when he has to wait for more than two seconds
  (`BF2HudManager::onSpawn`, PE 0x751560). Enter opens the page before that. As in retail.
  In the match Enter closes it as well, and the game does not see that press.
- A place whose points do not say which flag they belong to has the name of the nearest flag, within 200 m. Places with the same name are numbered.
- A group with a number above 191 goes with somebody or something (`SpawnManager::createDynamicSpawnGroup`): the leader of the squad, or a vehicle, which
  has its own name, that of the nearest flag and its icon on the map. It belongs to no flag, also when it stands beside one, and its mark goes above that of
  the flag then. A full one is left out. A server tells a client neither which vehicle it is nor how high, so the nearest one that brings soldiers in stands for
  it; one that is too far away to be sent at all is *Vehicle*.

### Quiet while he chooses

He is dead, and his camera is left where he fell: the battle there goes on. While the page asks where he comes in it is heard from afar, dulled and at 15 % (`sound.wait` of the
options, `openbf2.audio.waitVolume 0` to `100`; 0 is silence), and comes back in half a second as he is in. The radio, the menus and the music stay as loud as they were, and whoever looks
through a mate hears what is there.

A map can have something else to listen to then, in its `Init.con`: [music.md](music.md), *While he waits*.

### The keys of the HUD while it is hidden

Below a page the HUD is not drawn, and while it is not drawn it takes no key. It stayed so in two moments without a page: while he looks at who has killed him, and while the view goes into his soldier. The key that opens *Deploy* did nothing there
(`BF2HudManager::filterGameInput`). `OwnSpawnPage::lets` gives it its keys back whenever the HUD is hidden on our account and none of our pages has the screen. A line that he writes then brings the HUD back, for that is where it stands.

### Never in without a click

Retail asks for the next place as soon as a player has come in: the HUD tells the server the place again with every spawn, and the server puts him back
there by itself once the wait is over (`BF2HudManager::setDone`, `onSpawn`). Our page asks him each time instead: as soon as he is in, the server is
told to forget the place (`selectSpawnGroup` 0), so that it has none when he dies, also with the page open and where nobody has to wait,
and once he has seen himself die the page opens and waits for his click. "Respawn by itself" on the page, `spawn.auto` in his settings, brings
back the way of retail. The page can be opened during a life as well, with the key of the spawn screen; what he chooses then
counts for the next one.

- **Suicide.** Who lives can end this life on the page, where the original spawn screen has that button too. Who lies there and could be helped up holds the key to jump for 0.8 seconds, or deploys on the
  page. The game counted his death when he fell, so this is no suicide: `ServerGameLogic::suicide` and the request of a client end his wait without
  another death or a penalty. Our server alone knows this; on a retail server it is a suicide.
- **Free camera.** Who has died can look around, where the server allows it (`sv.allowFreeCam`), until he opens the page again; not before he has been in the
  round. Retail's camera follows the body until he presses the key to jump, and only the server changes that: our button presses it for him
  (`InputComfort.cpp`, `lift`), so it works on any server. The words about his death go after five seconds; retail leaves them there until the next life.
  How fast it flies: [Keys and mouse](controls.md).
- **The cross in the corner** closes the page and does nothing else (`spawning::dismiss`): who lives goes on, who lies there or is dead sees that, without
  giving up or coming in, and Enter brings the page back; who waits for his spawn comes in all the same. Before his first life there is no cross.
- **The map** has his side on it, on foot and in vehicles, looked at five times a second, and tells about each of them that is pressed. A press on a flag
  chooses it, on the whole screen too: there the place he comes in at and the way in stand below the vehicles, so he need not go back to the page.
- **A flag is a flag**, its foot where the place is, in the colours of whoever holds it; the round sign and the blue circle are left to what one comes in at. It is small, and there are three sizes: a base, a flag that costs the other side
  more tickets than those of this map do on average, and one with several tanks or aircraft are larger; one that counts less, or has none of them where others do, is smaller (`weigh`, `Code/Tests/map_card.cpp`). Where all are alike they are
  all as large as each other. `map.flagSize`, `map.flagSmall`, `map.flagLarge` and `map.flagChosen` of `contents.con`. The cloth is `images/flags/<army>.png` of the pages, 128 x 128 with the foot of the staff in the middle, and
  `images/flags/neutral.png`; a mod puts those of its armies into `Menu/Pages/images/flags`. An army without one has the flag that the mod has on its scoreboard, on a staff. A lock on it: it cannot be taken.
- **The time that the match has left** is in the row of the tabs, at the same place on all four pages, where the match has a limit; in its last minutes it is red (`clock.hurries`). The arsenal, which has no button to come in, says there when he can.
- **Where he comes in** has a ring on the map: the ground of the place that he has chosen, as far as its points lie from its middle and 6 m more
  (`SpawnPlace::wide`), and never drawn smaller than 24 dp to each side. It lies over the flag, which is seldom in the middle of it, and goes along with a leader.
  A vehicle has a mark of its own, which shines instead. A place that is chosen in the list brings the map close to it, so that 600 m of the ground are seen
  (`spawn.zoomMetres` of `contents.con`, 0: not at all), and along with a vehicle until the map is pulled; the same one pressed again shows all of the map. A press on the
  map itself moves nothing, for the next one is meant for what lies there. `page_picture` complains about a chosen place without its ring.
- **One weapon, two sights.** Many mods have a weapon once more with another sight, as something to unlock. When its name is that of the first and of an
  accessory that the mod has (`chsht_hawk`, `chsht_hawk_coyote`), the page shows one weapon and a choice of sights.

### What is seen behind it

Walls, rocks and houses of the game stop a line from one side only. `SpawnViews` therefore asks in both directions, keeps away from corners that the
picture would cut, and leaves a place whose middle lies within a wall for a free one near it. A line passes between the leaves of a tree and under the wing of
a parked aircraft: the boxes of what stands within thirty metres tell of these, also of what stops nobody (`getNoCollisionObjectsFromGrid`: bushes,
nets), and a view out of or into one is worth less, most of all just before the eyes.

The middle of a group of points may lie in a hill, and from there the ground is open: its faces stop nothing that comes from below. Where the server runs
on this computer the view therefore starts at the point that is nearest to the middle (`standingAt`); a client is told the middle alone.

`Game/Kits/SpawnCamera` gives this computer another view while the page is there (`BF2Render`, before the view is set). The camera of the player stays
where the game has it, and so does what a server sends him: on somebody else's server the place is seen without the vehicles and soldiers that
are there. The computer that hosts a match has all of them, so its player sees who stands near the place where he is going to come in. A client is
told where a place is on the map to a few metres, and not how high: the ground there, or the nearest flag where that is higher, stands in for it.

- **The place**: from 7.5 m behind it and a little above, towards the nearest flag that is not his. Twelve directions are tried, and one with a
  wall behind the place or in front of the nose loses (`SpawnViews::place`). It is worked out once for a place, with some seventy lines.
- **A mate**: one chosen on the page of the squad, and one looks through [the camera on his helmet](cameras.md), or at his vehicle from behind. The view
  hangs on the head as it is drawn, whether he stands, crouches or lies, and runs with him (`SpawnViews::eyes`, `follow`); where he looks to is
  that of his eyes, not of the camera he uses, which for a bot is metres behind him. On somebody else's server the
  client says at whom he looks (data block `KITV`), and the server sends what is around that mate as long as the one who asks waits to come in,
  the mate lives and both are in the same squad. It asks itself each time, and `openbf2.kits.squadView 0` refuses, as does a mod
  without `openbf2.squads.cameras`; the pages of the clients know it and do not offer the view. Bots can be looked at like people.
- From one to the other the view glides for 0.8 s when it is no farther than 80 m and nothing is in the way. Otherwise one picture gives way to
  the next. *No animations* leaves out both, and the slow sway.
- **Into the soldier** (`spawn.enters`): when he comes in, the view goes from there to his eyes in 0.75 s. He can move and shoot from the first
  moment. Until the last tenth of the way his body is drawn as that of anybody else (`Player::hasFirstPersonView`).

### The thing in three dimensions

A press on a place of the kit opens what may go there, and the thing itself stands before him, with the accessories on it as he puts them on: a pull with
the mouse turns it, the wheel brings it nearer (`spawn.view`, on by default). It is made on his computer alone, from the template that he would come in
with (`kits::variantOf`), and drawn as the weapon in the hands of a soldier is: after the world and in front of it, in the light of the place that is
behind the page and of two lamps of its own (`WeaponShow`, `kShownField`). It gets no updates, no collision and no number, so a server knows nothing of it. How it stands is worked out by `WeaponStand`:
it turns about its middle, is as large as it is beside other things, and always fits into the block `show` of the page, which a mod or the player can put somewhere else. It takes
`openbf2.spawn.weaponView`, [a line of the mod](mod-functions.md).

It belongs to the arsenal. The page *Deploy* shows the pictures of the slots alone, for somebody who is in a hurry there; `pageBuilder.setValue spawn.weaponView 1` ([pages.md](pages.md)) has the thing stand there as well.


## Bots

Where a kit may be put together, bots take part (`openbf2.kits.bots`, [a line of the mod](mod-functions.md)). A bot chooses among the guns that are offered at the places
where he has one anyway, his own twice as often as any other (`drawn`). A gun is a weapon that the bots of the mod know (`aiTemplate`) and whose
shots neither heal nor stick nor hurt around them when they hit (`detonation.explosionDamage` above 5; mods give bullets a blast without damage,
to keep heads down). Bags, tools, launchers and grenades stay as they are, because what a bot does with them hangs on his class.

## On who has fallen

The original puts the kit of a man on the ground as soon as his body lies still, although a medic can still help him: his pack, his helmet and most of his clothes are gone at once, and a bag lies beside him. With
`openbf2.kits.staysOn 1` the kit lies there as before, for whoever takes it (*G*) and for himself when he stands up again, but what he wore is drawn on the body, along its bones:

- until somebody has taken the kit: the body is without it from then on;
- until the body is away: a kit that still lies there is a bag from then on, as in the original;
- a kit that nobody has taken is away after 30 seconds, as in the original. The body stays as it is.

A picture of the computer that draws it (`Game/Objects/Game/KitOnBody.*`, an object of its own that nothing runs into): nothing goes over the network, no server has to know it, and whoever plays with the original game
sees what he always did.

## Between server and clients

| What | How | Who gets it |
|---|---|---|
| the rule of the server | data block `KITR` | everybody, when he joins and when the rule changes. A client that does not know the block drops it |
| a wish | data block `KITW` | the server, from a client that has got `KITR` |
| what is in a kit | event 100, `KitContentsEvent`, between the event that makes the kit and the one that hands it out | only clients that have answered `KITR` |

A retail client therefore gets nothing that it does not know. It sees the others with the kits of the mod, and a kit with other contents that it picks
up from the ground becomes the kit of the mod again.

## Console

| Command | Meaning |
|---|---|
| `openbf2.kits.mixing <0 to 3>` | the setting above; the server's counts |
| `openbf2.kits.squadView <0 or 1>` | a server lets players who wait look through the camera of a mate of their squad |
| `openbf2.kits.unlocks <0 to 2>` | who has the unlocks of the mod: [the career](career.md). They came from a service of EA that is gone: with 0, a match of one's own has none |
| `openbf2.kits.unlockAll <0 or 1>` | the same in short: everybody has all of them, or 0 |
| `openbf2.kits.waitAfterDown <0 or 1>` | the wait for the next life begins with the death (1), or when he fell (0, retail: the time that he lay there is taken off) |
| `openbf2.kits.staysOn <0 or 1>` | who has fallen is still seen with his kit on (1), or his kit is a bag beside him from the moment that he lies still (0, retail) |
| `openbf2.kits.bots <0 or 1>` | bots choose among the guns that are offered to them |
| `openbf2.kits.enterSeconds <0.2 to 20>` | how long the view takes from the page into the soldier; 0.75 |
| `openbf2.kits.offers` | what may go into the kit of the player's class; `*` marks what it has anyway |
| `openbf2.kits.wish "<class> <place>:<thing> ..."` | what the player of this computer would like in his next kit of that class (0 to 6), for example `openbf2.kits.wish "5 3:usrif_m4_reflex"` |

## Code

`Game/Kits/KitLists` decides and knows only names (`bf2_kit_lists_check`). `KitContents` exchanges the contents of a kit object, `KitContentsEvent`
tells the clients, and `KitEngine` ties both to the server, the players and the files. `SpawnViews` works out where to look from
(`bf2_spawn_views_check`), `SpawnCamera` uses it, and `ModernMenuSpawning` tells the page what there is (`bf2_menu_atlas_check` for its pictures).

A thing that is put into a kit gets the number that the kit has in the game's cache of objects (`ObjectCache`), as everything has that the game itself makes with a kit, and gives it back
before it is destroyed. An effect without that number is thrown away once it has lasted as long as it lasts when it plays: a weapon that somebody had taken in place of that of his class had
no fire at its muzzle after two seconds, was not heard from far away, and he lay down and got up without a sound.
