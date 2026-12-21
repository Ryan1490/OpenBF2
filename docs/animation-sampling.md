# Local pose sampling

[CHOSEN, not recovered] [Issue 9](https://github.com/Ryan1490/OpenBF2/issues/9).
This code is opt-in by inclusion. No gameplay call site is redirected.

Use an aligned `PoseStorage<N>` owned by the instance or worker and pass
its borrowed view to `ClipSampler::sample`. The view and clip must outlive
evaluation. Presence bits distinguish an absent track from identity.
False clears the output and requires the original path. No stage, event,
attachment, or collision transform is published by this API.

`bafSampler` uses native bone ordinals, native interpolation and the mutable
frame cache. Use serially with stable clip settings. Random root jitter
is excluded, as is the native uninitialized timestamp sentinel. For a
non-looping one-frame clip, sample inside the frame so both endpoints are
frame zero. The native start-time path can otherwise request frame one.
This exception is local to the adapter and does not change the BF2 loader.

Build `Code/Tests/animation_sampler.cpp` with client objects and pass
trusted BAF paths as arguments. The test loads each clip twice through
memory streams and compares exact components and missing tracks. Its
one-frame non-looping reference uses the native looping decoder at zero.
No game data is part of the test repository.
