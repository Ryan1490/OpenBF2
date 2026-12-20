// [CHOSEN, not recovered] docs/jobs.md.

#include "Jobs.h"

#include <algorithm>
#include <atomic>
#include <cfenv>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_MSC_VER)
#include <float.h>
#endif

#if defined(_MSC_VER)
#include <intrin.h>
#define BF2_JOBS_PAUSE() _mm_pause()
#elif defined(__i386__) || defined(__x86_64__)
#include <immintrin.h>
#define BF2_JOBS_PAUSE() _mm_pause()
#else
#define BF2_JOBS_PAUSE() std::this_thread::yield()
#endif

namespace dice {
namespace hfe {
namespace jobs {
namespace {

const int kMaxThreads = 16;
// A thread looks this many times for the next call before it sleeps, and the caller as many for the last piece: calls of one
// frame follow one another closely, and waking a thread costs more than most of them.
const int kSpins = 4000;

// The calling thread's rounding, denormal handling and exception masks. The other threads take them for the call, so that the same
// arithmetic gives the same bits whichever thread runs a piece.
#if defined(_MSC_VER)
typedef unsigned int FloatControl;
#if defined(_M_IX86)
const unsigned int kFloatControlMask = _MCW_DN | _MCW_EM | _MCW_RC | _MCW_PC;
#else
const unsigned int kFloatControlMask = _MCW_DN | _MCW_EM | _MCW_RC;
#endif
FloatControl floatControl()
{
    unsigned int now = 0;
    _controlfp_s(&now, 0, 0);
    return now;
}
void setFloatControl(const FloatControl& control)
{
    unsigned int now = 0;
    _controlfp_s(&now, control, kFloatControlMask);
}
#else
typedef std::fenv_t FloatControl;
FloatControl floatControl()
{
    std::fenv_t now;
    std::fegetenv(&now);
    return now;
}
void setFloatControl(const FloatControl& control)
{
    std::fesetenv(&control);
}
#endif

struct Batch
{
    Work             work;
    void*            context;
    int              count;
    int              grain;
    FloatControl     control;
    std::atomic<int> next;      // first index nobody has taken
    std::atomic<int> users;     // threads inside the batch, the caller excluded
};

// Never destroyed: a thread still asleep when the process ends must find its lock.
struct Pool
{
    std::mutex               lock;
    std::condition_variable  wake;
    std::condition_variable  idle;
    std::vector<std::thread> threads;
    Batch*                   batch;
    std::atomic<unsigned>    generation;
    bool                     ends;
    std::mutex               callers;
    int                      wanted;     // 0: not read yet

    Pool() : batch(0), generation(0), ends(false), wanted(0) {}
};

Pool& pool()
{
    static Pool* const instance = new Pool;
    return *instance;
}

thread_local bool t_inPiece = false;

int configured()
{
    const char* const text = std::getenv("BF2_JOBS");
    const int asked = text ? std::atoi(text) : 0;
    if (asked > 0)
        return std::min(asked, kMaxThreads);
    // Half the logical processors, less one: the driver's and the sound's threads keep theirs.
    const int processors = static_cast<int>(std::thread::hardware_concurrency());
    return std::max(1, std::min(8, processors / 2 - 1));
}

void run(Batch& batch, int worker)
{
    const bool outer = t_inPiece;
    t_inPiece = true;
    for (;;)
    {
        const int begin = batch.next.fetch_add(batch.grain);
        if (begin >= batch.count)
            break;
        batch.work(batch.context, begin, std::min(batch.count, begin + batch.grain), worker);
    }
    t_inPiece = outer;
}

void serve(int worker)
{
    Pool& p = pool();
    unsigned seen = 0;
    for (;;)
    {
        for (int i = 0; i < kSpins && p.generation.load(std::memory_order_acquire) == seen; ++i)
            BF2_JOBS_PAUSE();
        Batch* batch;
        {
            std::unique_lock<std::mutex> hold(p.lock);
            p.wake.wait(hold, [&] { return p.ends || p.generation.load(std::memory_order_relaxed) != seen; });
            if (p.ends)
                return;
            seen = p.generation.load(std::memory_order_relaxed);
            batch = p.batch;
            if (batch)
                batch->users.fetch_add(1);
        }
        if (!batch)
            continue;
        setFloatControl(batch->control);
        run(*batch, worker);
        if (batch->users.fetch_sub(1) == 1)
        {
            // Under the lock, or the caller could miss it between its test and its sleep.
            const std::lock_guard<std::mutex> hold(p.lock);
            p.idle.notify_one();
        }
    }
}

// The caller holds p.callers.
void start(Pool& p, int count)
{
    for (int worker = 1; worker < count; ++worker)
        p.threads.push_back(std::thread(serve, worker));
}

void stop(Pool& p)
{
    if (p.threads.empty())
        return;
    {
        const std::lock_guard<std::mutex> hold(p.lock);
        p.ends = true;
    }
    p.wake.notify_all();
    for (std::size_t i = 0; i < p.threads.size(); ++i)
        p.threads[i].join();
    p.threads.clear();
    p.ends = false;
}

void inOrder(int count, int grain, Work work, void* context)
{
    const bool outer = t_inPiece;
    t_inPiece = true;
    for (int begin = 0; begin < count; begin += grain)
        work(context, begin, std::min(count, begin + grain), 0);
    t_inPiece = outer;
}

} // namespace

int threads()
{
    Pool& p = pool();
    const std::lock_guard<std::mutex> hold(p.lock);
    if (p.wanted == 0)
        p.wanted = configured();
    return p.wanted;
}

void setThreads(int count)
{
    Pool& p = pool();
    const std::lock_guard<std::mutex> one(p.callers);
    stop(p);
    const std::lock_guard<std::mutex> hold(p.lock);
    p.wanted = count > 0 ? std::min(count, kMaxThreads) : configured();
}

void share(int count, int grain, Work work, void* context)
{
    if (count <= 0)
        return;
    if (grain < 1)
        grain = 1;
    Pool& p = pool();
    const int wanted = threads();
    if (wanted < 2 || count <= grain || t_inPiece)
    {
        inOrder(count, grain, work, context);
        return;
    }
    std::unique_lock<std::mutex> one(p.callers, std::try_to_lock);
    if (!one.owns_lock())
    {
        inOrder(count, grain, work, context);
        return;
    }
    if (p.threads.empty())
        start(p, wanted);

    Batch batch;
    batch.work = work;
    batch.context = context;
    batch.count = count;
    batch.grain = grain;
    batch.control = floatControl();
    batch.next.store(0);
    batch.users.store(0);
    {
        const std::lock_guard<std::mutex> hold(p.lock);
        p.batch = &batch;
        p.generation.fetch_add(1, std::memory_order_release);
    }
    p.wake.notify_all();
    run(batch, 0);
    // No piece is left to take. A thread that wakes from here on finds no batch; those inside finish their piece.
    {
        const std::lock_guard<std::mutex> hold(p.lock);
        p.batch = 0;
    }
    for (int i = 0; i < kSpins && batch.users.load() != 0; ++i)
        BF2_JOBS_PAUSE();
    if (batch.users.load() != 0)
    {
        std::unique_lock<std::mutex> hold(p.lock);
        p.idle.wait(hold, [&] { return batch.users.load() == 0; });
    }
}

void shutdown()
{
    Pool& p = pool();
    const std::lock_guard<std::mutex> one(p.callers);
    stop(p);
}

} // namespace jobs
} // namespace hfe
} // namespace dice
