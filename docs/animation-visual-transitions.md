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

## Compiled transition policy

[CHOSEN, not recovered] [Issue 11](https://github.com/Ryan1490/OpenBF2/issues/11).
For the Windows client preview, enable `BF2_ANIM_GRAPH=1` in the client
and renderer and `BF2_ANIM_TRANSITIONS=1` in the renderer. Adding
`BF2_ANIM_PROGRAM=1` to the renderer selects the compiled policy.
Omit just this last define to keep the previous state machine.

`LocomotionProgram.h` compiles the built-in node table at compile time.
One LegacyPose supplies the existing 80 matrices. Blend nodes read this
source and nominate a duration. Priority takes the first active candidate
in input order, by default posture, gait, then heading. Output selects
the result. This subset has no second clip reader or external file loader.
The renderer applies the winning transition once using its existing history.

For other tables call `locomotion::compile` before activation. Node indices
are zero-based, with forward references allowed. Limit the graph to 32
reachable nodes, one source and one output. Pose dependencies must be
acyclic. Gait and posture tables can contain reverse transitions, with
zero diagonals and durations from 0 to 10000 milliseconds. Zero disables
a candidate. Stop speed must be lower than start speed in cm/s.
An invalid program or a direct LegacyPose output cancels fade history
and borrows the native source unchanged. The pointer expires with the
input palette. The graph never calls BundlePlayer or emits events.

Run `Code/Tests/animation_program.cpp` as a standalone C++14 test with
assertions enabled. To compare against the pre-compiler implementation,
export `git show 6bc394e87:Code/BF2/Geom/LocomotionGraph.h` as
`original11.h` in a temporary include directory and define
`BF2_ORIGINAL_GRAPH_TEST=1` for that test only.

## Optional load transfer (#11 and #12)

[CHOSEN, not recovered] Define `BF2_ANIM_WEIGHT=1` in the renderer with
`BF2_ANIM_TRANSITIONS`, `BF2_ANIM_GRAPH`, `BF2_ANIM_PROGRAM` and
`BF2_GROUND_IK` enabled. The native pose and event clock remain the single
source. After planting the feet, the local third-person display layer
interpolates a speed profile and filters horizontal velocity in world
axes. Acceleration, reversals and braking offset the hips and lower spine.
Both legs must reach the previous ankles before the trial is published.
No boot, upper spine, head or weapon matrix is replaced by this layer.
The offset stays outside transition history. Unsupported rigs, prone and
mobile supports bypass it. Lost contacts decay during plant release.
No simulation state is written. This is a procedural preview of the
pace and direction response, not a multi-clip blend space.

## Phase-aligned leg clips (#9 and #11)

[CHOSEN, not recovered] Enable `BF2_ANIM_STRIDE` in the local client
and renderer on top of the options above. For the parallel pose branch
also enable `BF2_ANIM_STRIDE_JOBS` to use its private frame cache.
The optional private preview export `BF2_DisplayStrideV1` requires the
same owner and graph publication as the display pass. Missing export,
invalid packet or unmatched skeleton keeps the previous display path.

Read the current standing movement tree, with a 64-node budget and a
depth limit of ten. Two four-way movement triggers are ordered by their
configured nominal speeds. A faster single forward loop can supply sprint.
Neither filenames nor trigger and value-holder labels determine the roles.
Reject ambiguous trees, unrelated actions, jitter and absent tracks.
Use the signed squared direction cosines as target weights. A 40 ms
exponential response gives the same time constant at different display
rates. Crossing a cardinal boundary keeps the cycle. Opposing directions
cancel their visual influence through zero, leaving the original turn
fade underneath. A missing publication or change of owner resets the
cycle. Read up to four clips (two axes and two gaits) at one normalized
phase, ten leg tracks each. A forward-only sprint borrows running for
the lateral component. Use the live `anim_offsetBackwardTime` scaled
by the authored side/back duration ratio for the backward track.

On the 80-bone contact path, measure medial ankle travel in soldier
space before applying ground contacts. Fade the correction out on
uneven ground or when the projected hip axis becomes ambiguous.
Reject both corrections if either leg cannot bend. Scripted trials
report the item movement players and native hand/weapon positions
separately from this display layer.
The adjustment can reduce crossing and does not guarantee sole clearance.
The native player
remains the only source of gameplay time and events. Keep root motion,
joint offsets and upper body native. Only the original 80-bone rig
receives the prior ground layer. Other supported counts (13–256) need
the same pelvis and leg chains in slots 0–10. Other layouts keep native
playback. No file format, public interface layout or mod script changes.

Run `animation_stride.cpp`, `animation_stride_mod.cpp` and
`animation_stride_direction.cpp` with C++14 assertions. Check the
four diagonals, opposite directions, interruptions, unsupported
postures and a renamed, retuned mod with the isolated client.

Run `Code/Tests/animation_weight.cpp` with C++14 assertions enabled for
four display rates, large coordinates, discontinuities and matrix checks.
