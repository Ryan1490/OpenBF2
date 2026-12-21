// [CHOSEN, not recovered] docs/navmesh.md. Work for the other cores. Every thread ends before the call that began it does, or
// in stop(): none may outlive the library.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHJOBS_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHJOBS_H

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace dice {
namespace hfe {
namespace ai {

// As many threads as `wanted`, or as the processor runs for 0.
int navmeshThreads(int wanted);

// Runs work(0) to work(count - 1) on `threads` threads and returns once all are done: how many of them found no memory left.
// `wait` runs on this one meanwhile, every 50 ms.
int shareOut(int count, int threads, const std::function<void(int)>& work, const std::function<void()>& wait);

// One thread that takes what it is given, in order, while the game goes on.
class NavmeshWorker
{
public:
    NavmeshWorker();
    ~NavmeshWorker();

    // The number of the job, which goes up by one each time.
    unsigned int post(const std::function<void()>& job);
    // Until that one and all those before it are done. At once when they were dropped.
    void wait(unsigned int job);
    // Drops what has not begun and waits for what has.
    void stop();
    // False when there was no thread to be had: then only wait() gets it done.
    bool isRunning() const { return m_thread.joinable(); }

private:
    NavmeshWorker(const NavmeshWorker&);
    NavmeshWorker& operator=(const NavmeshWorker&);
    void run();
    void doNext(std::unique_lock<std::mutex>& hold);

    std::thread m_thread;
    std::mutex m_lock;
    std::condition_variable m_wake, m_did;
    std::deque<std::function<void()> > m_jobs;
    unsigned int m_posted, m_done;
    bool m_ends;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
