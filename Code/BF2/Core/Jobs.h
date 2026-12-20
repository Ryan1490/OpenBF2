// [CHOSEN, not recovered] docs/jobs.md. Work shared out over the processor's other cores, for one caller at a time.

#ifndef CORE_JOBS_H
#define CORE_JOBS_H

namespace dice {
namespace hfe {
namespace jobs {

// [begin, end) is one piece of [0, count); `worker` is below threads() and belongs to one thread for the whole call.
typedef void (*Work)(void* context, int begin, int end, int worker);

// Threads that take pieces, the calling one included. BF2_JOBS sets it; 1 leaves every piece to the caller.
int threads();

// Ends the running threads and takes `count` from then on; 0 goes back to BF2_JOBS, or to the processor without it.
void setThreads(int count);

// Shares [0, count) out in pieces of `grain` and returns once every piece is done. The caller works too, as worker 0.
// Pieces run in any order and on any thread, so `work` writes only what its own indices own. With one thread, with a count that
// fits one piece, from inside a piece or while another thread's call is under way, the pieces run here, in order.
void share(int count, int grain, Work work, void* context);

// The same for a callable taking (begin, end, worker).
template <typename Function>
void share(int count, int grain, const Function& function)
{
    struct Call
    {
        static void run(void* context, int begin, int end, int worker)
        {
            (*static_cast<const Function*>(context))(begin, end, worker);
        }
    };
    share(count, grain, &Call::run, const_cast<Function*>(&function));
}

// Ends the threads; the engine calls it as it closes. A later share() starts them again.
void shutdown();

} // namespace jobs
} // namespace hfe
} // namespace dice

#endif
