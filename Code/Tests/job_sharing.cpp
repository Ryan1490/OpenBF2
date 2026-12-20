// [TEMP] Checks Core/Jobs: every index runs once whatever the count, the grain and the number of threads, the cases that must run
// on the caller do, and the threads end and start again. `bf2_jobs_check time` also prints what one call costs. No engine state is
// modelled.
#include "../BF2/Core/Jobs.h"

#include <atomic>
#include <cfenv>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

using namespace dice::hfe;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}

double microseconds()
{
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Cover
{
    std::vector<std::atomic<int> > hits;
    std::atomic<int> badWorker;
    std::atomic<int> badRange;
    int count, grain, threads;
    explicit Cover(int n) : hits(n), badWorker(0), badRange(0), count(n), grain(1), threads(1)
    {
        for (int i = 0; i < n; ++i) hits[i].store(0);
    }
    static void work(void* context, int begin, int end, int worker)
    {
        Cover& c = *static_cast<Cover*>(context);
        if (worker < 0 || worker >= c.threads) c.badWorker.fetch_add(1);
        if (begin < 0 || end > c.count || begin >= end || end - begin > c.grain || begin % c.grain != 0) c.badRange.fetch_add(1);
        for (int i = begin; i < end; ++i) c.hits[i].fetch_add(1);
    }
};

void cover(int count, int grain, int threads)
{
    Cover c(count);
    c.grain = grain < 1 ? 1 : grain;
    c.threads = threads;
    jobs::share(count, grain, &Cover::work, &c);
    bool once = true;
    for (int i = 0; i < count; ++i) once = once && c.hits[i].load() == 1;
    check(once, "every index runs exactly once");
    check(c.badWorker.load() == 0, "the worker number is below threads()");
    check(c.badRange.load() == 0, "a piece is a whole grain inside the count");
}

// Pieces that must come in order, on the calling thread.
struct Ordered
{
    std::thread::id caller;
    int last;
    bool good;
    static void work(void* context, int begin, int end, int worker)
    {
        Ordered& o = *static_cast<Ordered*>(context);
        o.good = o.good && worker == 0 && begin == o.last && std::this_thread::get_id() == o.caller;
        o.last = end;
    }
};

bool ordered(int count, int grain)
{
    Ordered o;
    o.caller = std::this_thread::get_id();
    o.last = 0;
    o.good = true;
    jobs::share(count, grain, &Ordered::work, &o);
    return o.good && o.last == count;
}
} // namespace

int main(int argc, char** argv)
{
    const int counts[] = { 0, 1, 2, 7, 64, 65, 1000, 4097 };
    const int grains[] = { 0, 1, 3, 64, 5000 };
    for (int threads = 1; threads <= 16; threads += threads < 4 ? 1 : 4)
    {
        jobs::setThreads(threads);
        check(jobs::threads() == threads, "setThreads sets threads()");
        for (int count : counts)
            for (int grain : grains)
                cover(count, grain, threads);
    }

    jobs::setThreads(1);
    check(ordered(1000, 7), "one thread: pieces in order on the caller");
    jobs::setThreads(8);
    check(ordered(64, 64), "a count within one grain: on the caller");
    {
        // From inside a piece, a second call runs where it is, and the outer one still covers everything.
        std::atomic<int> inner(0), innerGood(0);
        jobs::share(64, 1, [&](int begin, int end, int)
        {
            for (int i = begin; i < end; ++i)
            {
                if (ordered(50, 5)) innerGood.fetch_add(1);
                inner.fetch_add(1);
            }
        });
        check(inner.load() == 64 && innerGood.load() == 64, "a call from inside a piece runs in order where it is");
    }
    {
        // Two callers at once: each gets all of its own indices.
        std::atomic<bool> go(false);
        std::atomic<int> bad(0);
        const auto caller = [&]
        {
            while (!go.load()) std::this_thread::yield();
            for (int round = 0; round < 2000; ++round)
            {
                std::atomic<long long> sum(0);
                jobs::share(257, 4, [&](int begin, int end, int) { for (int i = begin; i < end; ++i) sum.fetch_add(i); });
                if (sum.load() != 257LL * 256 / 2) bad.fetch_add(1);
            }
        };
        std::thread a(caller), b(caller);
        go.store(true);
        a.join(); b.join();
        check(bad.load() == 0, "two callers at once both get every index");
    }
    {
        // Many short calls in a row, then the threads end and start again.
        long long total = 0;
        for (int round = 0; round < 20000; ++round)
        {
            std::atomic<int> sum(0);
            jobs::share(96, 8, [&](int begin, int end, int) { sum.fetch_add(end - begin); });
            total += sum.load();
        }
        check(total == 20000LL * 96, "twenty thousand calls in a row");
        for (int round = 0; round < 20; ++round)
        {
            jobs::shutdown();
            cover(513, 2, 8);
        }
        jobs::setThreads(3);
        cover(513, 2, 3);
        jobs::setThreads(0);
        check(jobs::threads() >= 1, "0 goes back to the default");
    }

    {
        // The pieces run under the caller's rounding, whichever thread takes them, and the next call under its own.
        jobs::setThreads(8);
        const int modes[] = { FE_UPWARD, FE_TOWARDZERO, FE_TONEAREST };
        for (int mode : modes)
        {
            std::fesetround(mode);
            std::atomic<int> other(0);
            for (int round = 0; round < 200; ++round)
                jobs::share(64, 1, [&](int, int, int) { if (std::fegetround() != mode) other.fetch_add(1); });
            std::fesetround(FE_TONEAREST);
            check(other.load() == 0, "the pieces take the caller's rounding");
        }
    }

    if (argc > 1 && std::strcmp(argv[1], "time") == 0)
    {
        // What a call costs when the work is next to nothing, then with pieces of about 20 microseconds.
        static volatile float sink;
        const auto piece = [&](int begin, int end, int)
        {
            float x = 1.0f;
            for (int i = begin; i < end; ++i)
                for (int k = 0; k < 6000; ++k) x = x * 1.0000001f + 0.000001f;
            sink = x;
        };
        for (int threads = 1; threads <= 8; threads *= 2)
        {
            jobs::setThreads(threads);
            jobs::share(64, 1, piece);
            const double start = microseconds();
            for (int round = 0; round < 2000; ++round) jobs::share(64, 1, piece);
            const double busy = (microseconds() - start) / 2000;
            // The same with a frame's pause between calls: the threads have gone to sleep.
            double spaced = 0;
            for (int round = 0; round < 200; ++round)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                const double t = microseconds();
                jobs::share(64, 1, piece);
                spaced += microseconds() - t;
            }
            std::printf("%d thread(s): 64 pieces in %.0f us back to back, %.0f us after a 5 ms pause\n", threads, busy, spaced / 200);
        }
    }
    jobs::shutdown();
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
