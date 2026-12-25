# Damage numbers, hit sounds and the view of the killer

`[CHOSEN, not recovered]` as a whole: retail has none of this. The code is in `Code/BF2/Game/Combat`, what is drawn in
`Code/BF2/Menu/Modern/ModernMenuFighting.cpp` and `pages/field.rml`. The rules without the engine are tested by
`Code/Tests/combat_log.cpp`.

## What a player sees and hears

| Setting (Options) | Values | What it does |
|---|---|---|
| `field.hits` | `total`, `each`, `never` | A small number over the one whom he hits: one for each man, which grows with every hit and stays for 3 s after the last one; or one for each hit |
| `field.hitHead` | 1, 0 | The number of a hit into the head is larger and has another colour |
| `field.hurt` | `full`, `bar`, `never` | The part of his life that he has just lost stays red on the bar of the HUD, with the number beside it |
| `field.killer` | `key`, `auto`, `never` | After his death: who it was, with what, what they did to each other; his key, or by itself, takes him to the killer |
| `field.killerKey` | a key, X | There, and back |
| `hit.sound` | `each`, `head`, `never` | The sounds that the mod has for a hit: for every one, for the head and a kill alone, or none |

- The number stands where the enemy was when he was hit. It does not follow him, so it never shows somebody through a wall. What has burst out of
  sight puts its number beside the middle of the screen, which says nothing about where the enemy is.
- Hits on one's own side give no number and no sound.
- The bar is the one that the mod binds to `PlayerHealth`, whatever its HUD looks like. This part needs nothing from the server and works everywhere.
- The numbers are hit points that the enemy really had: the last hit of 34 on somebody with 10 left says 10.

## What the server decides

| Command | Default | |
|---|---|---|
| `openbf2.combat.damageNumbers` | as the mod has it | It tells who hits somebody how much it was. Never without `sv.hitIndicator` |
| `openbf2.combat.killerPanel` | as the mod has it | It tells who has been killed by whom, with what, from how far, how much life that one has left, and what the two did to each other |
| `openbf2.combat.killerView` | as the mod has it | Seconds that the dead may look at who has killed them. 0: not at all, -1: until they are back |
| `openbf2.combat.hurts` | as the mod has it | It tells who is hit what it was: a bullet, a blast, into the head, a fall, or his vehicle. For `hudBuilder.setHitEffect` ([the HUD](hud-extended.md#when-he-is-hit)) |
| `openbf2.combat.missiles` | as the mod has it | It tells who sits in a vehicle that a missile follows where that missile is and how it flies: below |

Without [a line of the mod](mod-functions.md) there is none of them, and nothing about the killer is sent. With the view alone the server tells whom to look at and no more. Whoever has a dedicated server may want the view of the killer at 0 in its settings: it says where an enemy is to a player who may tell his mates. A match that is
made in the menu has a line for each (Rules), and a realistic match has none.

The server counts by itself (`CombatLog`): what one player has done to another since that one came to life, whatever the weapon. It tells
only the one who has hit, and only the one who has died. The seconds of the view begin when he asks for it and are counted on the server too; the
position of the killer reaches his client in the way that a mate's does (`openbf2.kits.squadView`), and stops with them.

On the wire these are two text blocks, `CMBH` and `CMBD` (`CombatLink.h`), for clients that have answered our own blocks. A client of
the original game on our server gets nothing that it does not know. Our client on an original server hears nothing of all this: no
numbers, no sounds, no panel; the bar works as everywhere.

## For a mod

**The sounds are those of the mod**, declared like every other one in its `Common/Sound/GameSounds.con`:

```
Sound.addSound HitIndication
ObjectTemplate.soundFilename "common/sound/my_hit.wav"
ObjectTemplate.loopCount 1
ObjectTemplate.is3dSound 0
ObjectTemplate.volume 0.6
```

`HitIndication` for a hit, `VehicleIndication` for one on a vehicle, `HeadshotIndication` for one into the head, `KillIndication` when he falls. One that is missing is replaced by the next plainer one, down to `HitIndication`; a mod without any of them
is silent, for the engine brings none of its own. File, volume, pitch and everything else are what the mod writes there. Of several hits at once the one that says most is heard. One
that the HUD of the mod plays itself (`setButtonNodeConCmd "sound.playSound KillIndication"`) is left to the HUD, so nothing is heard twice.

`Menu/Combat.con`, in `Menu_server.zip` or beside it, has the colour of what he has just lost on the bar of his life: red, green, blue, 0 to 1. The bar itself, its place, its picture and its colour are always
those of the HUD of the mod.

```
Combat.loss 1 0.32 0.26
```

What he has just lost, on the bar of his life, is `openbf2.hud.healthLoss`, [a line of the mod](mod-functions.md) as well. The page
`field` can be replaced as any other ([the pages](pages.md)): `fieldHits` is the list of the numbers, `lost` what he has just lost, `killer...`, `got` and
`gave` the panel.

## The missile that follows him

With `openbf2.combat.missiles 1` whoever sits in a vehicle that a missile has found is told so, five times a second: where it is and how fast it flies. His client moves it on in between. The HUD of the mod has
`MissileComing`, `MissileDistance`, `MissileSeconds`, `MissileBearing`, `MissileNear` (0 to 1) and the events `MissileBegan` and `MissileGone` for it, and the thing `Missile` for `setNodeAnchorTo`. Of several it is the
nearest. Nobody else is told, and nobody learns who has fired it. A missile that has been led away by a decoy follows him no longer, and he is told that too.

## The view

The camera stands on the side of the one who has died, 26 degrees beside the line between the two, so near that the killer is as high as half of the
picture; the picture is 42 degrees high, narrower than in the game. A wall in between turns it to another side. It follows him without
his steps, and stays where he was when he falls himself. From less than 80 metres with nothing in between it glides there, else one picture fades into the
other. (`Kits/SpawnViews.cpp`, `facing`; `Kits/SpawnCamera.cpp`, `watch`.)
