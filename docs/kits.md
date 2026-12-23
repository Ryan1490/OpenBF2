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

*Spawn screen* in the options, *Interface* (`page.spawn`), puts a page of ours in place of the one that the mod draws with its HUD
(`Menu/Modern/pages/spawn.rml`, `spawn.rcss`). It is the default, and that of the mod is one choice away. It shows the classes, the kit with one
box for each place, what may go there, the map card with the places to come in, the squad, and the time that is left. What a player takes is kept
in `OpenBF2Kits.txt` of his profile, by the name of the kit, and under `<kit>#unlocks` where nothing is exchanged.

- The place where he was last is chosen when the page opens, or else the first one that is open. A place that is lost gives way to another.
- A thing has the name that the HUD of its weapon has: a key of the game's texts, or what the mod wrote there (`"scar-h"` is shown as SCAR-H).
- Its picture is `weaponHud.weaponIcon`, or `selectIcon` where the two files have different names: retail left the picture of a machine gun in the
  first one for its pistols, mines and bags. Most mods have put them on large pictures and left the single files out: the
  lists in `Menu/Atlas/*.tai` say where, and `ModernMenuAtlas` cuts them out.
- Who is in no squad sees those of his side and joins one with a click, or makes a new one. A full one is pale. A locked one is *on request*:
  its leader is asked, as on the original screen. Who has died and is not back yet can do neither: the game does not let him
  (`SquadManager::addToSquad`), and the page says so. Where nobody commands the side, he can apply for it.
- Who leads a squad can lock it and open it again, as on the original screen.
- What is said is written above the kit, since the HUD is not drawn: the last seven lines of players and of the match, without the radio and
  without who killed whom. The player's keys for it (`GISayAll`, `GISayTeam`, `GISaySquad`; J, K and L in retail) open a line to write, and so does
  a click.
- What the HUD asks him (an invitation to a squad, somebody who wants to join his, a vote) has two buttons on the page (`HudQuestionManager::reply`).
- As long as he holds the key of the scores (`GIShowScoreboard`, Tab in retail) the page is away and the HUD shows them.
- The key of the console opens that over the page, as on the original screen, unless he is writing a message.
- After a death the game brings a player in again by himself, at the same place and with the same kit, when he has to wait for more than two seconds
  (`BF2HudManager::onSpawn`, PE 0x751560). Enter opens the page before that. As in retail.
- A place whose points do not say which flag they belong to has the name of the nearest flag, within 200 m. Places with the same name are numbered.

### What is seen behind it

`Game/Kits/SpawnCamera` gives this computer another view while the page is there (`BF2Render`, before the view is set). The camera of the player stays
where the game has it, and so does what a server sends him: on somebody else's server the place is seen without the vehicles and soldiers that
are there. The computer that hosts a match has all of them, so its player sees who stands near the place where he is going to come in. A client is
told where a place is on the map to a few metres, and not how high: the ground there, or the nearest flag where that is higher, stands in for it.

- **The place**: from 7.5 m behind it and a little above, towards the nearest flag that is not his. Twelve directions are tried, and one with a
  wall behind the place or in front of the nose loses (`SpawnViews::place`). It is worked out once for a place, with some seventy lines.
- **A mate**: the mouse on a name of the squad, and one looks over his shoulder, or at his vehicle from behind. The view hangs on the head as it is drawn,
  0.66 m behind it and 0.34 m to the right, whether he stands, crouches or lies, and runs with him (`SpawnViews::shoulder`, `follow`); where he looks to is
  that of his eyes, not of the camera he uses, which for a bot is metres behind him. On somebody else's server the
  client says at whom he looks (data block `KITV`), and the server sends what is around that mate as long as the one who asks waits to come in,
  the mate lives and both are in the same squad. It asks itself each time, and `openbf2.kits.squadView 0` refuses, as does a mod
  with `pageBuilder.setFeature mateCamera 0`; the pages of the clients know it and do not offer the view. Bots can be looked at like people.
- From one to the other the view glides for 0.8 s when it is no farther than 80 m and nothing is in the way. Otherwise one picture gives way to
  the next. *No animations* leaves out both, and the slow sway.
- **Into the soldier** (`spawn.enters`): when he comes in, the view goes from there to his eyes in 0.75 s. He can move and shoot from the first
  moment. Until the last tenth of the way his body is drawn as that of anybody else (`Player::hasFirstPersonView`).

### The thing in three dimensions

A press on a place of the kit opens what may go there, and the thing itself stands before him, with the accessories on it as he puts them on: a pull with
the mouse turns it, the wheel brings it nearer (`spawn.view`, on by default). It is made on his computer alone, from the template that he would come in
with (`kits::variantOf`), and drawn as the weapon in the hands of a soldier is: after the world and in front of it, in the light of the place that is
behind the page and of two lamps of its own (`WeaponShow`, `kShownField`). It gets no updates, no collision and no number, so a server knows nothing of it. How it stands is worked out by `WeaponStand`:
it turns about its middle and always fits into the block `show` of the page, which a mod or the player can put somewhere else. `pageBuilder.setFeature
weaponView 0` does without it.


## Bots

Where a kit may be put together, bots take part (`openbf2.kits.bots`, on by default). A bot chooses among the guns that are offered at the places
where he has one anyway, his own twice as often as any other (`drawn`). A gun is a weapon that the bots of the mod know (`aiTemplate`) and whose
shots neither heal nor stick nor hurt around them when they hit (`detonation.explosionDamage` above 5; mods give bullets a blast without damage,
to keep heads down). Bags, tools, launchers and grenades stay as they are, because what a bot does with them hangs on his class.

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
| `openbf2.kits.squadView <0 or 1>` | a server lets players who wait look over the shoulder of a mate of their squad |
| `openbf2.kits.unlockAll <0 or 1>` | everybody on this server has the unlocks of the mod. They came from a service of EA that is gone: without this, a match of one's own has none |
| `openbf2.kits.bots <0 or 1>` | bots choose among the guns that are offered to them |
| `openbf2.kits.enterSeconds <0.2 to 20>` | how long the view takes from the page into the soldier; 0.75 |
| `openbf2.kits.offers` | what may go into the kit of the player's class; `*` marks what it has anyway |
| `openbf2.kits.wish "<class> <place>:<thing> ..."` | what the player of this computer would like in his next kit of that class (0 to 6), for example `openbf2.kits.wish "5 3:usrif_m4_reflex"` |

## Code

`Game/Kits/KitLists` decides and knows only names (`bf2_kit_lists_check`). `KitContents` exchanges the contents of a kit object, `KitContentsEvent`
tells the clients, and `KitEngine` ties both to the server, the players and the files. `SpawnViews` works out where to look from
(`bf2_spawn_views_check`), `SpawnCamera` uses it, and `ModernMenuSpawning` tells the page what there is (`bf2_menu_atlas_check` for its pictures).
