# Damage numbers, hit sounds and the view of the killer

`[CHOSEN, not recovered]` as a whole: retail has none of this. The code is in `Code/BF2/Game/Combat`, what is drawn in
`Code/BF2/Menu/Modern/ModernMenuFighting.cpp` and `pages/field.rml`. The rules without the engine are tested by
`Code/Tests/combat_log.cpp`.

## What a player sees and hears

| Setting (Options) | Values | What it does |
|---|---|---|
| `field.hits` | `each`, `total`, `never` | A small number over the one whom he hits: one for each hit, or one that adds up |
| `field.hitHead` | 1, 0 | The number of a hit into the head is larger and has another colour |
| `field.hurt` | `full`, `bar`, `never` | The part of his life that he has just lost stays red on the bar of the HUD, with the number beside it |
| `field.killer` | `key`, `auto`, `never` | After his death: who it was, with what, what they did to each other; his key, or by itself, takes him to the killer |
| `field.killerKey` | a key, X | There, and back |
| `hit.sound` | `each`, `head`, `never` | One sound for a hit, another one for the head, a third one when somebody falls |
| `hit.volume` | `normal`, `low`, `high` | |

- The number stands where the enemy was when he was hit. It does not follow him, so it never shows somebody through a wall. What has burst out of
  sight puts its number beside the middle of the screen, which says nothing about where the enemy is.
- Hits on one's own side give no number and no sound.
- The bar is the one that the mod binds to `PlayerHealth`, whatever its HUD looks like. This part needs nothing from the server and works everywhere.
- The numbers are hit points that the enemy really had: the last hit of 34 on somebody with 10 left says 10.

## What the server decides

| Command | Default | |
|---|---|---|
| `openbf2.combat.damageNumbers` | 1 | It tells who hits somebody how much it was. Never without `sv.hitIndicator` |
| `openbf2.combat.killerView` | 5; 0 on a dedicated server | Seconds that the dead may look at who has killed them. 0: not at all, -1: until they are back |

A dedicated server has no view of the killer until somebody turns it on: it says where an enemy is to a player who may tell his mates. A match that is
made in the menu has two lines for this (Rules), and a realistic match has neither.

The server counts by itself (`CombatLog`): what one player has done to another since that one came to life, whatever the weapon. It tells
only the one who has hit, and only the one who has died. The seconds of the view begin when he asks for it and are counted on the server too; the
position of the killer reaches his client in the way that a mate's does (`openbf2.kits.squadView`), and stops with them.

On the wire these are two text blocks, `CMBH` and `CMBD` (`CombatLink.h`), for clients that have answered our own blocks. A client of
the original game on our server gets nothing that it does not know. Our client on an original server hears nothing of all this: no
numbers, no sounds, no panel; the bar works as everywhere.

## For a mod

`Menu/Combat.con` in `Menu_server.zip` or beside it:

```
Combat.sound body sounds/hit1.wav,sounds/hit2.wav 0.8
Combat.sound head sounds/head.wav
Combat.sound kill none
Combat.loss 1 0.32 0.26
```

One of `body`, `head`, `kill`; one file, or several with commas, of which each hit takes another one; `none` for silence; the volume from 0 to 1. Without
the file our own three sounds are heard (`Code/Shaders/openbf2_hit_*.wav`, made by calculation).

`Combat.loss` is the colour of what he has just lost on the bar of his life: red, green, blue, 0 to 1. The bar itself, its place, its picture and its colour are always those of the HUD of the mod.

`pageBuilder.setFeature damageNumbers 0`, `healthLoss 0` and `killerView 0` take each of them out of the mod. The page
`field` can be replaced as any other ([the pages](pages.md)): `fieldHits` is the list of the numbers, `lost` what he has just lost, `killer...`, `got` and
`gave` the panel.

## The view

The camera stands on the side of the one who has died, 26 degrees beside the line between the two, so near that the killer is as high as half of the
picture; the picture is 42 degrees high, narrower than in the game. A wall in between turns it to another side. It follows him without
his steps, and stays where he was when he falls himself. From less than 80 metres with nothing in between it glides there, else one picture fades into the
other. (`Kits/SpawnViews.cpp`, `facing`; `Kits/SpawnCamera.cpp`, `watch`.)
