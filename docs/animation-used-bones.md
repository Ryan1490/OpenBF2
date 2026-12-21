# Soldier bone list storage

[CHOSEN, not recovered] [Issue 8](https://github.com/Ryan1490/OpenBF2/issues/8).
Define `BF2_ANIM_REUSE_BONES=1` across the Windows client to opt in.
Omit it or set it to zero to restore the per-call vector. Dedicated builds
always use the per-call vector.

The calling thread keeps one empty vector between calls, up to the largest
returned capacity until thread exit. Nested calls cannot see a borrowed
vector. A deferred pose owns its list after the swap. Only the list returned
by the slot is available for reuse. The original reserve, gathering order,
duplicate indices and parent traversal stay unchanged. First use, growth,
new slots and nested calls can allocate.

Build `Code/Tests/animation_bones.cpp` as a separate executable with client
objects and the same define in all units. Run both modes. After two cycles
with eight waiting slots, 512 reserve calls should grow 512 times by default
and zero times when enabled. The executable also checks outstanding lists,
reentrancy, a second thread and matrices from Skeleton::transformUsedBones.
