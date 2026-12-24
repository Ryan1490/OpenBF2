# Radio gestures

A soldier who says a radio message can play a third-person gesture that the other players see, as in
Battlefield 2142. Battlefield 2 has no such feature: nothing changes until a mod adds the commands
and the animations below.

| Command | Where | Effect | Default |
|---|---|---|---|
| `gamelogic.messages.addEmoteTrigger "<trigger>"` | `Sound/VoiceMessages_*.con`, after the `addMessage` it belongs to | The speaker's soldier plays this trigger of its third-person animation system. | none |
| `ObjectTemplate.allowEmoteAnimation <bool>` | a `GenericFireArm` template | `0`: no gesture while this weapon is in hand. | `1` |

Battlefield 2142 defaults `allowEmoteAnimation` to `0` and enables it weapon by weapon. Here the
`addEmoteTrigger` lines already opt a mod in, so a mod only lists the weapons that must not gesture.

## Data

The trigger is an ordinary one in the soldier's `AnimationSystem3p.inc`, with a bundle that does not
loop. Every command it needs exists in Battlefield 2:

```
animationSystem.createBundle point
animationBundle.isLooping 0
animationBundle.fadeOutTime 0.3
animationBundle.addAnimation Objects/Soldiers/Common/Animations/3p/my_point.baf

animationSystem.createTrigger Trigger point
animationTrigger.fadeInTime 0.3
animationTrigger.addBundle point
```

Add the trigger to `completeTree` so that it gets a priority above the body's animations. A
`RandomTrigger` child picks one bundle out of several.

## Behaviour

- Each client plays the gesture when it receives the message; nothing is added to the network
  protocol. Retail clients ignore the commands and show no gesture.
- The gesture is refused while the soldier sprints, lies prone, is a ragdoll, climbs, or holds a
  weapon that forbids it, and for a speaker seated in a vehicle. Crouching, swimming or holding
  something that is not a `GenericFireArm` allows it.
- The default first-person view keeps its grip. The optional [local arms](animation-first-person.md) path can show the speaker’s own gesture on a compatible rig.
- The gesture runs in the animation system's post layer, above the weapon's pose, like the hit
  reactions. It moves the bones its animation contains, on the collision skeleton too.
- An unknown trigger name plays nothing.

`RadioEmotes.log`, in the working directory, lists each gesture read, then each one played or the
reason it was refused. The file appears only when a mod uses `addEmoteTrigger`.

Source: `Code/BF2/Game/GameLogic/VoiceMessages.cpp`, `Code/BF2/Game/Objects/Game/Soldier.cpp`
(`playEmote`). This is not retail behaviour; an issue is to be opened before it is proposed upstream.
