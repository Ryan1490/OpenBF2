// [CHOSEN, not recovered] DX11 renderer: ID3DXEffect, ID3DXEffectCompiler and ID3DXEffectPool on the D3D9 shaped
// layer. The facade is the one the macOS and Linux ports use (Platform/Gfx/Metal/Effect.cpp); only the compile
// route and the shader constants differ. Entry points: bf2d9_D3DXCreateEffect and friends (D9.h).
#include "D9Device.h"
#include "D9.h"
#include "../DirectPass.h"
#include "../Switch.h"
#include "../fx/Sm5Compiler.h"
#include "../../../Core/DepthMode.h"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace bf2gfx11 {
thread_local bool g_linkPasses = false;                     // read by loadEntry
void linkPassesToo(bool on) { g_linkPasses = on; }

// [CHOSEN, not recovered] The same shaders for the effects that the game's own thread compiles while a map loads: the ground, the roads, the grass, the smoke. Threads of
// their own make them, the loading goes on, and a draw that is there first waits for the one it asks for (compileSm5).
class LinksAhead {
public:
    void add(std::vector<std::function<void()>>&& tasks)
    {
        std::lock_guard<std::mutex> guard(lock_);
        if (stop_) return;
        for (std::function<void()>& task : tasks) tasks_.push_back(std::move(task));
        const size_t most = std::min(8u, std::max(1u, std::thread::hardware_concurrency() / 2));
        while (threads_.size() < most && threads_.size() < tasks_.size() + busy_) {
            threads_.emplace_back([this] { work(); });
            SetThreadPriority(threads_.back().native_handle(), THREAD_PRIORITY_BELOW_NORMAL);
        }
        changed_.notify_all();
    }
    // What has not begun is left to the draws.
    void close()
    {
        std::vector<std::thread> threads;
        { std::lock_guard<std::mutex> guard(lock_); stop_ = true; tasks_.clear(); threads.swap(threads_); }
        changed_.notify_all();
        for (std::thread& t : threads) t.join();
        std::lock_guard<std::mutex> guard(lock_);
        stop_ = false;
    }

private:
    void work()
    {
        std::unique_lock<std::mutex> guard(lock_);
        for (;;) {
            changed_.wait(guard, [this] { return stop_ || !tasks_.empty(); });
            if (stop_) return;
            const std::function<void()> task = std::move(tasks_.front());
            tasks_.pop_front();
            ++busy_;
            guard.unlock();
            task();
            guard.lock();
            --busy_;
        }
    }
    std::mutex lock_;
    std::condition_variable changed_;
    std::deque<std::function<void()>> tasks_;
    std::vector<std::thread> threads_;
    size_t busy_ = 0;
    bool stop_ = false;
};
// Never destroyed: at the end of the program Windows has stopped its threads, and one that was not joined would be an error. The device closes it.
LinksAhead& linksAhead() { static LinksAhead* const links = new LinksAhead; return *links; }
void closeLinksAhead() { linksAhead().close(); }
}

// The parts of the native route the facade mentions outside it.
namespace bf2hitch {
enum Point { ShaderCreate };
struct Scope { explicit Scope(Point) {} };
}

#define BF2_FX_FACADE_D3D11 1
#include "../../Gfx/Metal/Effect.cpp"

namespace bf2gfx11 {
uint64_t g_directWrites = 0;
DirectPass* directPass(ID3DXEffect* effect) { return effect && active() ? static_cast<::Effect*>(effect)->directPass() : nullptr; }
}
