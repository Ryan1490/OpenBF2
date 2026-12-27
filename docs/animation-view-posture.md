# Local camera changes while prone

[Ryan1490/OpenBF2#19](https://github.com/Ryan1490/OpenBF2/issues/19), [CHOSEN, not recovered].
Build the Windows client with `BF2_ANIM_VIEW_POSE=1` and set the environment
variable of the same name to `1`. Omit either to retain native playback.

Each camera has its own soldier and held-item animation systems. Only the
active one normally receives a pose. Changing the view while prone could
therefore submit an old standing pose to the next normal update and start
the dive again. The converse could restart the rise. The on-foot, local
player camera path now seeds the incoming pose when the outgoing soldier
has already consumed the current stance. Pending stance changes keep
their native path. A suspended non-looping player directly owned by a
native dive or rise trigger is retired on return to its rig. Custom child
triggers are not guessed. This is a handover to the current stance, not
retiming an interrupted clip between incompatible rigs.

No second update, trigger traversal, seek, message copy, weapon event,
additional game file, skeleton layout, network field or virtual slot.
The temporary third-person collision evaluation is not a camera switch.
Only scripted runs log the switch and native transition edges for comparison.

Test on a local server with the soldier camera cycle enabled. Dive in each
view, pause, cycle through rear and front, then return. Repeat when
standing, after rising and in mid-dive. Compare with the option disabled.
Check the soldier and selected item's systems separately, discarding
unrelated bots and rejecting missing camera changes and refused dives.
