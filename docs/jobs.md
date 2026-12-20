# Jobs

`[CHOSEN, not recovered]` The retail client does everything a frame needs on one thread. `Core/Jobs.h`
shares out work whose pieces touch nothing in common over the processor's other cores, and gives the
same result as one thread would.

## Sharing out work

`jobs::share(count, grain, work)` cuts `[0, count)` into pieces of `grain` indices and returns once
every piece is done. The calling thread takes pieces too.

- A piece writes only what its own indices own. It reads nothing that another piece writes.
- Pieces run in any order. A result that depends on their order is not a job.
- The other threads run each call under the caller's floating-point control (rounding, denormals,
  exception masks), so the same arithmetic gives the same bits on every thread.
- A call from inside a piece, a call made while another thread's call is under way, and a count that
  fits one piece run on the caller, in order.
- The threads are started by the first call that needs them, sleep between calls, and are ended by
  `jobs::shutdown()` when the engine closes.

Engine state that is read while it is written (cached absolute transforms, the cullers' query
members, a soldier's collision skeleton) is not for pieces. Either the piece is given its own copy,
or the work stays on the caller.

## Threads

| `BF2_JOBS` | Threads that take pieces, the caller included |
|---|---|
| unset or `0` | half the logical processors, less one, at most 8: 7 on eight cores with two threads each |
| `1` | the caller alone: every piece runs in order, as before jobs existed |
| `2` to `16` | that many |

## Soldier poses

The visual update of a third-person soldier ends with the transform of its skeleton
(`Skeleton::transformUsedBones`), then copies the item and weapon bones out of it. The transform
reads and writes that skeleton only, and is most of the cost of the update.

`Game/Objects/Game/SoldierPoseBatch.h` keeps the transforms of the soldiers that follow one another
in `ObjectDrawer`'s visual update, shares them out, then does what follows each one in the order of
the set. Each soldier ends up with the same bones as one by one:

- An object that is not a soldier ends the run before it is read, so nothing sees a pose that still
  waits. So do a soldier in first person or in rag doll, a soldier met a second time, and any other
  transform of a skeleton that waits.
- A pose whose animations shake the root bone (`animationManager.noiceFreq`) draws random numbers:
  it is computed in place, and the sequence of draws is unchanged.
- In a piece, `BoneAnimation::getValue` works out its two frames into a `LocalFrameCache` and leaves
  the animation's shared frame cache alone. The staging table of `Skeleton` is one per thread.
- Fewer than four poses are computed on the caller.

`ObjectDrawer` reaches the batch through the simple singleton `VisualUpdateBatch`
(`Scene/Object/VisualUpdateBatch.h`). A host that registers none (the editor, a retail executable)
runs the visual update as shipped. With `BF2_JOBS=1` no pose waits.

A pose waits only when the soldier's own visual update asks for it. A pose asked for from anywhere
else (a collision skeleton, a rag doll) is computed where it is asked, after the poses that wait.

`BF2_POSE_LOG=<file>` appends a `run` line when the game starts, then one line for each visual update
that posed soldiers: poses, poses that waited, runs shared out, the sum of a hash of each skeleton's
bones, and the milliseconds spent in the soldiers' visual updates.

`BF2_POSE_CHECK=1` computes every run that is shared out a second time, one pose after another as
without jobs, and compares the two bit for bit: local and absolute bone transforms, IK handles, the
number of stages left. The log lines then end with the poses compared and those that differed since
the start. Two launches cannot be compared instead: a demo under `demo.timedemo 1` does not replay
to the same bits twice, with one thread either. `BF2_POSE_CHECK=2` flips one bit of each run's first
pose before comparing, to show that a difference is reported.

## Checks

`bf2_jobs_check` needs no game file. It shares out counts and grains from 0 to 4,097 indices over 1
to 16 threads and checks that every index ran once, the cases that must run on the caller, two
callers at once, twenty thousand calls in a row, the floating-point control, and that the threads
end and start again. `bf2_jobs_check time` prints what a call costs.
