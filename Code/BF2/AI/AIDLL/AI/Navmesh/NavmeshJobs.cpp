// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshJobs.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <new>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dice {
namespace hfe {
namespace ai {

int navmeshThreads(int wanted)
{
    const int cores = static_cast<int>(std::thread::hardware_concurrency());
    return std::max(1, std::min(64, wanted > 0 ? wanted : cores));
}

int shareOut(int count, int threads, const std::function<void(int)>& work, const std::function<void()>& wait)
{
    std::atomic<int> next(0), failed(0);
    const int wanted = std::max(1, std::min(threads, count));
    int busy = wanted;
    std::mutex lock;
    std::condition_variable done;
    const auto run = [&](bool own)
    {
#ifdef _WIN32
        // With a thread for each core the one that draws the loading screen would wait for its turn, half a second each time.
        if (own)
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#else
        static_cast<void>(own);
#endif
        for (int i = next++; i < count; i = next++)
            try
            {
                work(i);
            }
            catch (const std::bad_alloc&)
            {
                ++failed;
            }
        const std::lock_guard<std::mutex> hold(lock);
        --busy;
        done.notify_one();
    };
    std::vector<std::thread> all;
    all.reserve(wanted);
    try
    {
        for (int i = 0; i < wanted; ++i)
            all.push_back(std::thread(run, true));
    }
    catch (const std::exception&)                    // the system gives no more of them: those there are do it
    {
        const std::lock_guard<std::mutex> hold(lock);
        busy -= wanted - static_cast<int>(all.size());
    }
    if (all.empty())
    {
        busy = 1;
        run(false);
    }
    for (bool ended = false; !ended;)
    {
        {
            std::unique_lock<std::mutex> hold(lock);
            ended = done.wait_for(hold, std::chrono::milliseconds(15), [&] { return busy == 0; });
        }
        if (wait)
            wait();
    }
    for (std::size_t i = 0; i < all.size(); ++i)
        all[i].join();
    return failed;
}

NavmeshWorker::NavmeshWorker() : m_posted(0), m_done(0), m_ends(false) {}

NavmeshWorker::~NavmeshWorker() { stop(); }

unsigned int NavmeshWorker::post(const std::function<void()>& job)
{
    const std::lock_guard<std::mutex> hold(m_lock);
    m_jobs.push_back(job);
    if (!m_thread.joinable())
        try
        {
            m_thread = std::thread([this] { run(); });
        }
        catch (const std::exception&) {}             // who waits for it does it
    m_wake.notify_one();
    return ++m_posted;
}

void NavmeshWorker::doNext(std::unique_lock<std::mutex>& hold)
{
    const std::function<void()> job = std::move(m_jobs.front());
    m_jobs.pop_front();
    hold.unlock();
    try
    {
        job();
    }
    catch (const std::bad_alloc&) {}
    hold.lock();
    ++m_done;
    m_did.notify_all();
}

void NavmeshWorker::run()
{
    std::unique_lock<std::mutex> hold(m_lock);
    for (;;)
    {
        m_wake.wait(hold, [this] { return m_ends || !m_jobs.empty(); });
        if (m_ends)
            return;
        doNext(hold);
    }
}

void NavmeshWorker::wait(unsigned int job)
{
    std::unique_lock<std::mutex> hold(m_lock);
    while (!m_thread.joinable() && m_done < job && !m_jobs.empty())
        doNext(hold);
    m_did.wait(hold, [this, job] { return m_done >= job; });
}

void NavmeshWorker::stop()
{
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_ends = true;
        m_jobs.clear();
        m_wake.notify_one();
    }
    if (m_thread.joinable())
        m_thread.join();
    m_ends = false;
    m_done = m_posted;
}

} // namespace ai
} // namespace hfe
} // namespace dice
