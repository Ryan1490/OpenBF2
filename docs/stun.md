# Stunned and hit

`[CHOSEN, not recovered]`. A bomb close by stuns: the picture blurs and trails behind, sounds are muffled and slow, his ears ring, he cannot run. A hit throws the view and the weapon.
Who lies there hears his heart. The original has a blur and one ringing for all of it, the same after every blast.

A mod turns it on with `openbf2.feel.stun 1` and `openbf2.feel.hits 1` in its `openbf2.con` ([functions of a mod](mod-functions.md)), and then says it object by object. Without a
component nothing changes. What has `ExplosionStunComp` uses neither the shaking nor the blur nor the ringing of the original any more, exactly as with
[`CameraShakeComp`](camera-shake.md).

## A bomb

On a round, or on a vehicle for its own explosion:

```
ObjectTemplate.createComponent ExplosionStunComp
ObjectTemplate.explosionStun.radius 8 30
ObjectTemplate.explosionStun.time 4.5
```

| Line | Default | Meaning |
|---|---|---|
| `explosionStun.active` | 1 | 0: as if the component were not there |
| `explosionStun.radius` | 0 30 | Metres: all of it, and nothing any more |
| `explosionStun.time` | 4 | Seconds in the middle of it, 8 at the most |
| `explosionStun.trail` | 0.4 | Seconds that what moves leaves behind it |
| `explosionStun.blur` | 60 | Per cent, less in the middle of the screen |
| `explosionStun.sway` | 2 | Degrees that the view drifts, nearly all of them over to the side |
| `explosionStun.sprint` | 0 | 1: he can run meanwhile |
| `explosionStun.sound` | the engine's | A `Sound` template, or a file as `Common/Soldier/states/Man_Down1.wav`, which goes round and round; up to three lines, one over the other; `none`: silence |
| `explosionStun.muffle` | 80 | Per cent of the other sounds that is lost |
| `explosionStun.soundSpeed` | 55 | Per cent: how fast, and so how deep, the other sounds are |

- **How long**: `time` by the square of what is left of it at his distance. Half of the way to the outer radius he is stunned for a quarter of the time, though a bomb still shakes him by half.
- **A wall** between him and the blast takes half of it. A vehicle that bursts is none for its own blast.
- **A vehicle** stuns once: when it bursts, and not again when its wreck does.
- **Who**: on foot, lying there, or in a seat without a roof (`ObjectTemplate.isOpenVehicle`). A closed vehicle keeps it out.
- **Friends**: their bombs stun only where they hurt (`sv.soldierSplashFriendlyFire`). His own always do.
- **Several bombs**: one goes on into the next, for eight seconds in a row at the most. For five seconds after that the next one counts half.
- **Flash**: three in a second at the most.
- **In time**: white and nearly silent for 0.15 seconds; the ringing is there at 0.5; from 60 % of the time on it goes away, the hearing first (80 %), then the ringing (93 %), then the eyes.
  All of it runs in seconds, the same at 30 pictures a second as at 144.
- **Running** needs the key anew once it is over, as after the blur of the original and with an empty breath.
- **Death, another body, the end of a level** end it at once, with its sounds.

### Sounds

A loop (`loopCount 0`) follows the state: up, held, down. A `volumeEnvelope` of the template gets how stunned he is, from 0 to 1. A recording that ends by itself (`loopCount 1`) is played
once, as it is. A name that is not there is told in `OpenBF2.log`, and the engine's own sound is played: `openbf2_ringing.wav` and `openbf2_heartbeat.wav` of
`openbf2_shaders.zip`, made by [`tools/feel/sounds.py`](../tools/feel/sounds.py). The radio is muffled and slow like the rest; the menus and music are not.

## Who lies there

On the soldier:

```
ObjectTemplate.createComponent DownStateComp
ObjectTemplate.downState.sound S_Man_Down
ObjectTemplate.downState.muffle 100
ObjectTemplate.downState.far 15 100
```

| Line | Default | Meaning |
|---|---|---|
| `downState.active` | 1 | |
| `downState.sound` | the engine's heart | As for a bomb; `none`: no heart. It gets louder as his time runs out |
| `downState.muffle` | 100 | Per cent: how much of the highs of the other sounds is gone |
| `downState.far` | 15 100 | Per cent: how weak they are, 100 is 24 dB. When he falls, and when his time is over; one number for both |

It comes over him within a second. Helped up he hears as before after 0.4 seconds. Dead he does not for three seconds more, until the page of the spawn has its own quiet, and it goes away behind that. The echo of the place
gets weak and dull with the rest: more of it would put him into a building. Without EAX there is no filter, and they are only weaker. The heart, the menus and the music stay as they are.

In place of the second file of `sound.tinnitusSetup`, and at the same time as a bomb. The blur of the original stays. It belongs to `openbf2.feel.stun`.

## A hit

On the soldier:

| Line | Default | Meaning |
|---|---|---|
| `ObjectTemplate.createComponent HitReactionComp` | | |
| `hitReaction.active` | 1 | |
| `hitReaction.view` | 5 | Degrees for one hit at the most; a burst adds up to 1.6 times that |
| `hitReaction.weapon` | 11 | Per cent of the screen that the weapon jumps |
| `hitReaction.time` | 0.08 0.3 | Seconds until it is there, and until it is over |
| `hitReaction.fullDamage` | 30 | Per cent of his life from which on it is whole |

The head goes over to the side, away from the shot, and hardly turns: his own shots go where they always go, so the sight has to stay true. The game tells a player where a hit came from
only above some damage, so that a scratch may do nothing. A fall, fire and water throw nobody.

## Bots

The server asks for a bot what it asks for a player: distance, wall, seat, friends. A stunned bot sees nothing, keeps down and does not fire, as after a flash
([bot soldiers](bot-soldiers.md)); a hit spoils his aim for a moment. `botSystem Legacy` bots are as in 2005, which is an advantage for them.

| `ai/Brain/*.ai` | Default | Meaning |
|---|---|---|
| `Stun.longest` | 8 | Seconds a bomb stuns a bot at the most; 0: not at all |
| `Hit.unsteady` | 0.3 | Seconds in which he aims badly after a hit |
| `Hit.loses` | 0.6 | How much of his skill is gone meanwhile |

## The player

| Setting | Line | |
|---|---|---|
| Shaking of the view | `openbf2.view.shake` | Also the sway and the throw of a hit |
| Blur of the screen | `openbf2.view.blur` | Blur, trail, flash, and the blur of [suppression](suppression.md) |
| Ringing in the ears | `openbf2.view.ringing` | Those three sounds; the others stay muffled |

`openbf2.feel.wholeBlur 1` on the server, or in the mod for a match on a computer: the blur counts whole for everybody.

To set the numbers: `openbf2.feel.workshop 1` ([shaking of the view](camera-shake.md#to-set-the-numbers)), and on the console `openbf2.feel.tryStun <metres>`, `openbf2.feel.tryHit <per cent
of his life> <-1 to 1: from which side>`, `openbf2.feel.tryPressed <per cent>`.

## How it works

| Part | Place |
|---|---|
| Lines, course in time | `Game/Feel/FeelRules.*`, test `Code/Tests/feel_rules.cpp` |
| Components | `Game/Feel/ShakeComponents.*` |
| Server: who is stunned, who can run, bots | `Game/Feel/FeelServer.cpp`, from `GameLogicExplosion::serverHandleExplosion` and `Soldier::handleUpdate` |
| The player | `Game/Feel/FeelEngine.cpp`, once a picture from `feel::shake` |
| Sounds | `Game/Feel/FeelSound.*`; the others through the sound properties `hearing-dull`, `hearing-speed`, `hearing-gone` (`OpenALSample::update`) |
| Picture, weapon | `RendMisc/FeelLook.h`, `RendDX9/Feel.cpp`, `Code/Shaders/openbf2_feel.fx` |

**Nothing is sent.** The server and the game of the player come to it by the same rule, from the same explosion. The server's word counts for running and for bots. It announces `CAP_STUN`,
`CAP_HITS`, `CAP_FRIENDLY_BLASTS` and `CAP_WHOLE_BLUR` ([OpenBF2Channel.h](../Code/BF2/Game/Common/OpenBF2Channel.h)). On a server of the original game nothing of this counts, and a client of
it gets what it always got: he runs on, for his game would not know why he cannot, and the server would draw him back at every step.

**The clock of the server** ticks with the rules of a step (`GameServer::simulateRules`): a local game runs a step in parts and does not come by `GameServer::update` ([split step](split-step.md)).

**Cost**, only while something is on the picture: 0.25 ms of the graphics card at 3440x1440 (0.2 for suppression alone, which leaves nothing behind), 0.02 of the processor; 1.1 to 1.3 ms on
an integrated card at 1920x1080 with the settings Low. Measured with `BF2_MEASURE` and `present 8` ([measurements](render-measure.md)): at a limited frame rate a card slows down, and its times say nothing.

**The original game** passes over the components and their lines: a mod that has them can be played with it, on our servers as well.

A player who changes his game can leave the blur out, and nothing can keep him from it. That he cannot run is the server's.
