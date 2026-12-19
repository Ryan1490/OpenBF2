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

// Runs work(0) to work(count - 1) on `threads` threads and returns once all are done. `wait` runs on this one meanwhile, every
// 50 ms.
void shareOut(int count, int threads, const std::function<void(int)>& work, const std::function<void()>& wait);

// One thread that takes what it is given, in order, while the game goes on.
class NavmeshWorker
{
public:
    NavmeshWorker();
    ~NavmeshWorker();

    void post(const std::function<void()>& job);
    // Drops what has not begun and waits for what has.
    void stop();

private:
    NavmeshWorker(const NavmeshWorker&);
    NavmeshWorker& operator=(const NavmeshWorker&);
    void run();

    std::thread* m_thread;
    std::mutex m_lock;
    std::condition_variable m_wake;
    std::deque<std::function<void()> > m_jobs;
    bool m_ends;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
