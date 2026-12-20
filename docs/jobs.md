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

## Checks

`bf2_jobs_check` needs no game file. It shares out counts and grains from 0 to 4,097 indices over 1
to 16 threads and checks that every index ran once, the cases that must run on the caller, two
callers at once, twenty thousand calls in a row, the floating-point control, and that the threads
end and start again. `bf2_jobs_check time` prints what a call costs.
