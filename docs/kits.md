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
| 0 | what the mod put there (the default) |
| 1 | also what the same class of the other army has there |
| 2 | also what the other classes of the same army have there |
| 3 | also anything that a kit of the level has there |

A thing always goes to the place that it was made for. Two things in one place stop the game in retail (`Kit::init`), so the engine never puts them
there. A weapon that the mod unlocks (`addTemplate` in an unlock level) needs that unlock of the class that has it.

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
that a client sends is used without these checks, and wishes that come too quickly after each other are dropped.

A wish belongs to one army and one class, and lasts until the level ends.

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
| `openbf2.kits.offers` | what may go into the kit of the player's class; `*` marks what it has anyway |
| `openbf2.kits.wish "<class> <place>:<thing> ..."` | what the player of this computer would like in his next kit of that class (0 to 6), for example `openbf2.kits.wish "5 3:usrif_m4_reflex"` |

## Code

`Game/Kits/KitLists` decides and knows only names (`bf2_kit_lists_check`). `KitContents` exchanges the contents of a kit object, `KitContentsEvent`
tells the clients, and `KitEngine` ties both to the server, the players and the files.
