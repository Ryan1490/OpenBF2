# Reusing player storage

[CHOSEN, not recovered] [Issue 8](https://github.com/Ryan1490/OpenBF2/issues/8).
Set `BF2_ANIM_REUSE_PLAYERS=1` on the Windows client. Omit the define or
set it to zero for the original allocation path. Dedicated builds always
use the original path.

The first AnimationSystem constructed on a thread prepares 32 list nodes
and 32 blocks of storage. The limit bounds retained storage per thread,
not playback. A full active set can spill into ordinary allocations.
Systems played on a thread without a prepared cache also take this path.
An active list always owns its nodes, even after its original thread exits.
Concurrent access to the same AnimationSystem is still unsupported.

Insertion uses the original priority search. Splicing changes only the
ownership of the node. Every new playback constructs a BundlePlayer, and
every retirement ends its lifetime before the storage becomes available.
No live iterators into a trigger or bundle are cached. The ordinary creation
and destruction helpers remain a matched pair for direct callers.

Build `Code/Tests/animation_players.cpp` separately against client objects,
with `BF2_PLAYER_CHECK` defined for AnimationSystem.cpp and the test. Exercise
both settings. The counter measures calls to the dynamic creation path,
not global heap activity or rendering speed. The initial reserve, ordinary
overflow allocations and list sentinel are separate costs.
