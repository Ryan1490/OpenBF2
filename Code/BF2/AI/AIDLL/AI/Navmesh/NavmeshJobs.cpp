// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshJobs.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

int navmeshThreads(int wanted)
{
    const int cores = static_cast<int>(std::thread::hardware_concurrency());
    return std::max(1, std::min(64, wanted > 0 ? wanted : cores));
}

void shareOut(int count, int threads, const std::function<void(int)>& work, const std::function<void()>& wait)
{
    std::atomic<int> next(0);
    int busy = std::max(1, std::min(threads, count));
    std::mutex lock;
    std::condition_variable done;
    const auto run = [&]
    {
        for (int i = next++; i < count; i = next++)
            work(i);
        const std::lock_guard<std::mutex> hold(lock);
        --busy;
        done.notify_one();
    };
    std::vector<std::thread> all;
    for (int i = busy; i > 0; --i)
        all.push_back(std::thread(run));
    for (bool ended = false; !ended;)
    {
        {
            std::unique_lock<std::mutex> hold(lock);
            ended = done.wait_for(hold, std::chrono::milliseconds(50), [&] { return busy == 0; });
        }
        if (wait)
            wait();
    }
    for (std::size_t i = 0; i < all.size(); ++i)
        all[i].join();
}

NavmeshWorker::NavmeshWorker() : m_thread(0), m_ends(false) {}

NavmeshWorker::~NavmeshWorker() { stop(); }

void NavmeshWorker::post(const std::function<void()>& job)
{
    const std::lock_guard<std::mutex> hold(m_lock);
    m_jobs.push_back(job);
    if (!m_thread)
        m_thread = new std::thread([this] { run(); });
    m_wake.notify_one();
}

void NavmeshWorker::run()
{
    std::unique_lock<std::mutex> hold(m_lock);
    for (;;)
    {
        m_wake.wait(hold, [this] { return m_ends || !m_jobs.empty(); });
        if (m_ends)
            return;
        const std::function<void()> job = m_jobs.front();
        m_jobs.pop_front();
        hold.unlock();
        job();
        hold.lock();
    }
}

void NavmeshWorker::stop()
{
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        if (!m_thread)
            return;
        m_ends = true;
        m_jobs.clear();
        m_wake.notify_one();
    }
    m_thread->join();
    delete m_thread;
    m_thread = 0;
    m_ends = false;
}

} // namespace ai
} // namespace hfe
} // namespace dice
