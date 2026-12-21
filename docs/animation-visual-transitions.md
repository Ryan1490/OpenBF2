# Third-person transition preview

[CHOSEN, not recovered] [Issue 10](https://github.com/Ryan1490/OpenBF2/issues/10).
Compile the game renderer with `BF2_ANIM_TRANSITIONS=1`. Omit the define
to restore the original path. No new commands, shared object fields,
clip edits or server changes. Do not combine with the arm displacement test.

The renderer observes the final BF2 matrices. It does not read soldier state
or request clips. On 80-bone human skin meshes, abrupt changes in head
height relative to the feet start a 95 ms correction. Abrupt changes in
the vector between the feet start a 65 ms leg correction. These are
heuristics, not a walk/run state machine. A regular stride, a jump, terrain
or a different rig using the same ordinals can also affect the detection.

Only the pelvis, legs and lower spine are eligible. The upper body, weapon,
camera, shot origin and hit skeleton keep the original input. The first
palette allocation stores two 13-matrix snapshots and a few scalars per
mesh. The render loop allocates nothing for the transition. Translation
correction decays relative to the moving target, bounded to 8 cm per axis.
Rotation axes are re-orthogonalized. This does not lock feet or solve IK.
Elapsed time uses the render clock, not the clip clock. Gaps, teleports,
new sources and unsupported meshes discard the history.

Build `Code/Tests/animation_transitions.cpp` as a standalone C++14 console
test with the client definitions and assertions enabled. Check both log
markers (`BF2_ANIM_TRANSITIONS stance` and `BF2_ANIM_TRANSITIONS gait`)
on demo playback. In local play compare abrupt starts, changes of direction,
crouch reversals and prone transitions. Check foot sliding, knee snapping
and equipment alignment before considering wider use.
