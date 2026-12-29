# Suppression

`[CHOSEN, not recovered]`. The original has none. Rounds that pass close, strike close by or burst fill a hidden meter; as it fills, the player sees sharply only in the middle of the screen,
and hears the rest a little less. Bots keep their heads down by the same numbers. No bar, no mark, and never a word to whoever fired.

The components, their first lines, the meter on the server, the message and its number come from AndreasLauvhjell/OpenBF2CE 186af5b69 (GPL-3.0): what a mod writes for one goes for the other.
Written anew here: how close a round comes is measured along its way at every step, not only where the collision of a soldier is asked, which ends at two metres; a round that strikes close by,
also behind a cover; a level that a small round never passes; the shader; and the bots.

A mod turns it on with `openbf2.feel.suppression 1` ([functions of a mod](mod-functions.md)).

## A round

```
rem 12.7 mm, 550 rounds a minute: all of it in about a second
ObjectTemplate.createComponent ProjectileSuppressionComp
ObjectTemplate.suppression.nearMiss 12
ObjectTemplate.suppression.nearMissRadius 4
ObjectTemplate.suppression.impact 8

rem 5.56 mm: more than half of it in two seconds, and never more
ObjectTemplate.createComponent ProjectileSuppressionComp
ObjectTemplate.suppression.nearMiss 2
ObjectTemplate.suppression.maxLevel 60
```

| Line | Default | Meaning |
|---|---|---|
| `suppression.active` | 1 | 0: as if the component were not there |
| `suppression.nearMiss` | 0 | Of the meter, for a round that passes |
| `suppression.explosion` | 0 | In the middle of its blast, less and less up to its radius |
| `suppression.explosionHold` | 3 | Seconds before that goes down again |
| `suppression.nearMissRadius` | 2 | Metres; all of it up to the half |
| `suppression.impact` | 0 | A round that strikes something within that radius, at least three metres, also behind his cover |
| `suppression.maxLevel` | 100 | Per cent of the meter that this round never goes beyond |

Think of a second of fire, not of a round: `nearMiss` times the rounds in a second. One round gives one player its largest amount alone, and the pellets of one shot count as four.

## Who it presses

On the kit, or on the soldier for those whose kit has none; without either the defaults hold:

| Line | Default | Meaning |
|---|---|---|
| `ObjectTemplate.createComponent SuppressionMeterComp` | | |
| `suppressionMeter.size` | 100 | All of it. A larger one takes more fire |
| `suppressionMeter.lockTime` | 1 | Seconds it is held |
| `suppressionMeter.reductionPerSecond` | 20 | What goes away after that |
| `suppressionMeter.sound` | none | A sound under fire, as [`explosionStun.sound`](stun.md#sounds); on the soldier alone. The engine has none of its own |

- Enemies alone; of blasts his own as well.
- On foot, lying there, or in a seat without a roof. In a closed vehicle the meter goes down unseen.
- His aim is as good as ever. He sees less of what is around him, nothing else.
- Death or a new body empties it.

## Bots

A bot has had a fear of his own for long ([the brain](bot-brain.md)). It stays; a component of the round only takes the place of the weight that its gun would have: `nearMiss`, or `impact` if that
is more, by 2, three at the most. A rifle with `nearMiss 2` frightens as before, a heavy machine gun with 12 three times as much, a round with 0 nobody. `maxLevel` holds for them, too.
`Suppress.weight` in `ai/Brain` multiplies all of it.

## The player and the server

`openbf2.view.blur` is his share, unless the server has `openbf2.feel.wholeBlur 1` ([stunned and hit](stun.md#the-player)).

`MSG_SUPPRESSION` (8, `CAP_SUPPRESSION` bit 8), 20 bytes, to him alone: level, size, seconds it is held, what goes away in a second. When it rises, ten times a second at the most; his own game goes
on from there. A client of the original never gets it.

## Cost

Nothing without a component on the round. A round with one is measured against the players who can be pressed, at every step; bots are asked where the original asks them, once for each round.
Not on a server without players, and with one alone in a match against bots.

`BotBrain.log` says once a minute how many rounds went past bots, what they weighed and how much they pressed: with that the numbers of a mod can be compared. `BF2_SHAKE_LOG=<file>` lists each
round that pressed a player, how far off it went by and what the meter was then.
