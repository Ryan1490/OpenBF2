# Camera of the dead

`[CHOSEN, not recovered]` as a whole. The code is in `Code/BF2/Game/Feel`; the rules without the engine are tested by `Code/Tests/death_rules.cpp`.

In Battlefield 2 the view of a soldier who falls always slides into the same pose, whatever has hit him. When he dies it leaves his body, turns until it has his killer before it, and passes
through walls and roofs on the way, for it asks for nothing but the ground.

Here he sees it through his own eyes as long as somebody can still help him, and his view leaves his body once nobody can. So the view itself tells him whether it is over.

`openbf2.feel.death 1` in `openbf2.con` turns it on ([mod-functions.md](mod-functions.md)). Without that line, and for a soldier without the component, the game is as it was.

## What is seen

| | |
|---|---|
| The hit | His head goes away from where it came from, the further the more life it took |
| The fall | The view goes with the head of his body and turns with the body, hips to head: `fall` of it, or `blast` of it when an explosion throws him. It never leans further than 60 degrees and never turns over. Where he strikes the ground it swings a little |
| On the ground | Never in it and in no wall. He breathes, and the mouse turns his head by `look`; others do not see that. The edge of the picture gets dark and its colours go with the time in which a medic can still help him |
| Helped up | The way back into his standing eyes, `revive` seconds, and it is light at once |
| Dead | Black for a tenth of a second. Then from behind his head in a curve up to `distance` above him, `rise` seconds. Below a roof it goes back from him instead, to the side where there is most room. The key to fire ends the wait for [the page of the spawn](kits.md) |

| What has killed him | |
|---|---|
| A shot into the head | Black at once, for `head` seconds |
| An explosion | He stays in his body, which is thrown |
| Water | No shock; his view sinks with him, and it gets dark sooner |
| In a vehicle | There is no lying down there. He is thrown about in his seat for 0.3 seconds, then sees the vehicle from outside, from low down and then from further back |

The view never turns towards his killer by itself. For that there is a key of his own ([the view of the killer](combat.md)), as the server allows it.

## DeathCameraComp

On a soldier. A vehicle may have one of its own for those who die in it; without one the numbers of the soldier count there, but for `distance`.

| `ObjectTemplate.deathCamera.` | Standard | |
|---|---|---|
| `active` | 1 | 0, 1 |
| `kick` | 12 | Degrees that the strongest hit throws his head |
| `fall` | 0.8 | 0 to 1: how much of the turning of his body is seen |
| `blast` | 0.5 | The same when an explosion throws him |
| `look` | 80 | Degrees to each side that he can look, and seven tenths of that up and down, 120 at the most. 0: not at all. The mouse is read thirty times a second and spread evenly over the pictures |
| `fade` | 70 | Per cent of the light that is gone at the end of his time |
| `head` | 0.4 | Seconds of black after a shot into the head. 0: as any other |
| `revive` | 0.6 | Seconds to get up |
| `rise` | 1.8 | Seconds of the way out of his body |
| `distance` | 0 | Where that ends. A soldier: metres above him, 0 is 7. A vehicle: so many times its size, 0 is 2 |

```
ObjectTemplate.activeSafe Soldier us_heavy_soldier
ObjectTemplate.createComponent DeathCameraComp
ObjectTemplate.deathCamera.kick 12
ObjectTemplate.deathCamera.rise 1.8
```

What he hears while he lies there is `DownStateComp` ([stun.md](stun.md)).

## The player

Options, Game: `openbf2.view.death`. 2 is all of it. 1 leaves out the shock, half of the turning and nearly all of the leaning. 0 is a view that nothing moves but his fall, and that is over
him at once when he dies; so is the page setting that stops all movement.

## What it never touches

- **The camera of the game.** The picture alone is another one (`BF2Render::render`), as with [the shaking](camera-shake.md): what a server sends him, what bots see and what he hears stay as they are.
- **What is marked.** Names and flags are placed with the view that is seen.
- **Another view.** The page of the spawn, the killer, a mate and the free camera go before it; it does not come back over the free camera.

## Net

Nothing is sent. The place that a hit came from and the bone it struck are what the original game tells his client.

| | |
|---|---|
| Our client, our server | As the mod says |
| Our client, a server of EA | The original camera |
| A client of EA, our server | The original camera. It does not know the component and leaves its lines out |

## For trials

`BF2_DEATH_LOG=<file>` in the environment: each picture of ours, with its place, its turning, how dark it is, what is taken for the cause, the microseconds that it took and how the body itself is turned.
