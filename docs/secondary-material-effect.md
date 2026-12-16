# Secondary material effect

[CHOSEN, not recovered] Optional client-side presentation for projectile detonations. No network
change, no gameplay change. Only clients with this extension recognize these console names.

A detonation with `useMMOnEndEffect 1` plays one material impact: the explosion material against the
surface the projectile touched. A grenade that lands on the ground next to a tank therefore sounds
like dirt only. With a radius, the detonation also plays the explosion material against the nearest
other surface: the tank's hull in that case, or the ground for a charge stuck to a wheel.

## Settings

Use after creating the detonation component (`DefaultDetonationComp`).

```text
ObjectTemplate.detonation.useMMOnEndEffect 1
ObjectTemplate.detonation.secondaryMaterialRadius 3
ObjectTemplate.detonation.secondaryMaterialPlay 1
```

| Name | Default | Meaning |
| --- | --- | --- |
| secondaryMaterialRadius | 0 | Metres around the detonation searched for the second surface; 0 or less = off |
| secondaryMaterialPlay | 1 | 1 = sound, 2 = effect, 3 = sound and effect; other bits are ignored |

Both are written by `makeScript` only when they differ from the default.

## Which surface

- Candidates are every root object in the radius, dynamic or static, except soldiers, the projectile
  and the touched object (for a stuck charge, its host). One ray goes from the detonation to the
  origin of each collision part, against collision LOD 0 (the projectile mesh); the hit face gives the
  material, the point and the normal.
- The terrain under the detonation is a candidate only when the touched object is a vehicle (a
  player control object other than a soldier), and not when it lies under water.
- A candidate counts only when its material differs from the touched one and the exact cell
  `explosionMaterial x material` holds what `secondaryMaterialPlay` asks for. There is no fall-back
  to the explosion's `(material, 0)` default cell, so a pair without its own cell, or with an empty
  one, plays nothing and the next candidate is tried.
- The nearest counting surface wins. At most one extra impact is played.

## What is played

The sound and the effect of that cell, at the hit point, behind the same camera-distance cut as
`GameLogicCollision::doImpact`. No decal is put on the second surface; the touched surface keeps its
own impact, decal included, unchanged.

The extra impact needs `useMMOnEndEffect` and a projectile not deep under water (0.5 m), like the
impact arm. It does not need that arm's recent collision: the search is live, so a grenade at rest
when its fuse ends still plays it, even when the touched surface's own impact is skipped. Dedicated
servers build none of it.

## Limits

- An object without collision LOD 0 cannot be found.
- A ray aims at each part's origin: a surface the ray to that origin does not cross is not seen.
- Material ids are those of the collision mesh faces, not `armor.defaultMaterial`.

## Cost

With the radius at 0 the detonation tests one float. Otherwise, on clients only, each detonation of
that projectile makes one object query in the radius, one ray per collision part found and one
terrain read.
