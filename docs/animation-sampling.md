# Local pose sampling

[CHOSEN, not recovered] [Issue 9](https://github.com/Ryan1490/OpenBF2/issues/9).
This code is opt-in by inclusion. No gameplay call site is redirected.

Use an aligned `PoseStorage<N>` owned by the instance or worker and pass
its borrowed view to `ClipSampler::sample`. The view and clip must outlive
evaluation. Presence bits distinguish an absent track from identity.
False clears the output and requires the original path. No stage, event,
attachment, or collision transform is published by this API.

`bafSampler` uses native bone ordinals, native interpolation and the mutable
frame cache. Use serially or via `sampleClips` with stable clip settings. Random root jitter
is excluded, as is the native uninitialized timestamp sentinel. For a
non-looping one-frame clip, sample inside the frame so both endpoints are
frame zero. The native start-time path can otherwise request frame one.
This exception is local to the adapter and does not change the BF2 loader.

Build `Code/Tests/animation_sampler.cpp` with client objects and pass
trusted BAF paths as arguments. The test loads each clip twice through
memory streams and compares exact components and missing tracks. Its
one-frame non-looping reference uses the native looping decoder at zero.
No game data is part of the test repository.

## Client jobs

`ClipJobs.h` depends on `feat/jobs`. Prepare the array of `ClipRequest<N>`
before evaluation and keep each source alive and immutable until the call
returns. Each request owns its result. A job piece installs a stack-local
`LocalFrameCache` even in one-thread mode. No per-track synchronization or
allocation is added. Core/Jobs still owns pool startup and dispatch synchronization.

Only samplers explicitly marked `WorkerLocal` may run in this batch.
The default policy, unloaded clips, insufficient output capacity and clips
with random root jitter produce no valid result. The caller must handle
unsampled requests on the original path in gameplay order. No automatic
change to live animation playback is made here.

Build `Code/Tests/animation_jobs.cpp` with client objects and pass trusted
local BAF files. The test compares serial and batched sampling with 1, 2,
4, 8 and 16 threads. It also checks the native clip cache and caller RNG.
