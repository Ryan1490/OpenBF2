# The arsenal

`[CHOSEN, not recovered]` as a whole: retail has none of this. The third tab of the page on which a player comes in: his kit, what could be in place of each
thing, the weapon in three dimensions with its accessories, and what it does in numbers, beside another one. The numbers come from
`Code/BF2/Game/Arsenal` (`WeaponFacts`: without the engine, tested by `Code/Tests/weapon_facts.cpp`; `WeaponReader`: out of the templates of the mod), the page
is `Menu/Modern/ModernMenuArsenal.cpp` and `pages/arsenal.rml`.

## What it says about a weapon

| Row | From |
|---|---|
| Damage, close | `ObjectTemplate.damage` of the projectile times `damageMod` of its material against that of a chest |
| Shots to kill | the same, against the hit points of the soldier of the other side |
| Rate of fire | `fire.roundsPerMinute`, or what the bolt and the bursts leave of it |
| Fire modes | `fire.addFireRate` 0, 1 and 2: single, bursts of `fire.burstSize`, automatic |
| Rounds in a magazine, magazines | `ammo.magSize`, `ammo.nrOfMags`, the one in the weapon counted; a rocket or a grenade has its number alone |
| Spread at 100 m, standing and aiming | `deviation`: a part of the velocity, so metres at a distance; shown in centimetres |
| Recoil | the middle of the two bounds of `recoil.recoilForceUp` |
| Muzzle velocity | its own line, called that of the rocket or of the throw where it is one; a mine and a blade have none |
| Time to aim, reload | their own lines |
| Bots hear it at | `soundSphereRadius` of its AI template; a silencer has its own |

The bars are drawn against the weakest and the strongest weapon of the same slot in this mod, so they say something in any mod. For a bar that fills up, more is always better:
the spread, the recoil and the times run the other way. The curve is the damage over the distance (`distToStartLoseDamage`, `distToMinDamage`, `minDamage`).

What a mod does not say is not shown. Battlefield 2 knows no weight, so there is none here.

The weapon stands there while he lives as well: before his own eyes, and what he has in his hands is not drawn for so long (`spawncamera::handsAway`). Things stand there as large as they are beside each other: what is a
metre long fills the place, a pistol is smaller and a grenade smaller still, though not quite as small as it would be (`WeaponStand`). A pull with the mouse takes the side that one sees along with it.

The classes stand above the list, as on the first tab: another one can be equipped without going back there. A slot has the picture of the weapon as it is chosen, with the names of its sight and of its colours
below it and their pictures beside it. What is put on the weapon that he has already is on it at once; another weapon waits for *Equip*.

## What it does not do

It gives nothing. A weapon that is still locked, or that the class may not carry, can be looked at and compared, and says why it cannot be taken; what a player comes in with
goes the same way as on the first tab, and the server checks it ([the kits](kits.md)).

## For a mod

The tab is there with `openbf2.pages.arsenal 1`, [a line of the mod](mod-functions.md). The page can be replaced or styled as any other ([the pages](pages.md)). Nothing has to be written for a new weapon: it is
read out of its own templates.

A weapon that the mod has with a sight or a silencer from the start (`WeaponTemplate.variant`) is shown with both of them on it, and keeps them when he gives it other colours.

**To look at all of them:** start the game with `OPENBF2_ARSENAL_TOUR=3` in its environment and open the tab. The page goes by itself through every weapon of that place of the kit, bare and
in each of its colours, for three seconds each, and the error stream says which one it is.

| Setting | Values | |
|---|---|---|
| `arsenal.back` | `soft`, `clear`, `dark` | What lies behind the weapon: the game out of focus, as it is, or a dark ground |
| `arrange.arsenal` | | Where the player has put the parts of the page |

The game behind the weapon is softened between the world and what is in the hands (`RendDX9/SoftBackground`, one pass over a picture of a quarter of the size), so the weapon itself stays
sharp. Both renderers have it.
