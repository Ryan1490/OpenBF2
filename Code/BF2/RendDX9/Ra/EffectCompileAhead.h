// [CHOSEN, not recovered] Compiles effects on worker threads, ahead of the main thread that creates
// them. docs/loading.md.

#ifndef RENDDX9_RA_EFFECTCOMPILEAHEAD_H
#define RENDDX9_RA_EFFECTCOMPILEAHEAD_H

#include <algorithm>
#include <cfenv>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

// The shader models of one compilation, as indices into the tables of EffectManager::compileEffect.
struct EffectProfile
{
    int  vs;
    int  ps;
    bool unsure;        // of the effect: see EffectCompileAhead::Effect
};

// What the compiler made of an effect: the profiles it refused, and the one it accepted after them.
struct CompiledEffect
{
    std::vector<EffectProfile> refused;
    EffectProfile              accepted;
    std::string                bytecode;        // empty when no profile was accepted

    bool wasRefused(int vs, int ps) const
    {
        for (std::size_t i = 0; i < refused.size(); ++i)
            if (refused[i].vs == vs && refused[i].ps == ps)
                return true;
        return false;
    }

    // Returns null for a profile that was refused or not tried.
    const std::string* bytecodeFor(int vs, int ps) const
    {
        return !bytecode.empty() && accepted.vs == vs && accepted.ps == ps ? &bytecode : 0;
    }
};

// One batch of effects, compiled in the order given. The workers touch nothing but the batch and their
// compilers. All members are for the thread that made the batch.
class EffectCompileAhead
{
public:
    struct Effect
    {
        std::string name;
        std::string key;        // names what the result depends on; take() asks for the same
        std::string source;
        int         firstPs = 0;    // the first pixel profile to try, as an index
        bool        unsure = false; // for the compiler: it would accept profiles that another one refuses, and has to ask that one
    };

    enum Answer { Accepted, Refused, Unknown };

    // Compiles a source for one profile. After Unknown, or an exception, the caller of take() compiles the
    // effect from that profile on.
    typedef std::function<Answer(const std::string& source, const EffectProfile& profile,
                                 std::string& bytecode)> Compiler;

    // Makes the compiler of one worker. It is made, used and destroyed on the worker's thread. A worker
    // that gets an empty one ends.
    typedef std::function<Compiler()> CompilerMaker;

    // Starts compiling. `threads` 0 leaves one of the processor's threads to the caller and takes the
    // others, up to 15, or up to four in a 32-bit build.
    EffectCompileAhead(const std::vector<Effect>& effects, const std::vector<EffectProfile>& profiles,
                       const CompilerMaker& makeCompiler, unsigned int threads = 0)
        : m_profiles(profiles), m_makeCompiler(makeCompiler), m_next(0), m_workers(0), m_compilers(0)
        , m_stop(false), m_ready(0), m_waited(0), m_left(0), m_waitSeconds(0.0)
    {
        std::fegetenv(&m_environment);
        m_items.reserve(effects.size());
        for (std::size_t i = 0; i < effects.size(); ++i)
            if (m_index.insert(std::make_pair(effects[i].name, m_items.size())).second)
            {
                const Item item = { effects[i], Waiting, CompiledEffect() };
                m_items.push_back(item);
            }

        if (!threads)
        {
            const unsigned int processors = std::thread::hardware_concurrency();    // 0 when unknown
            threads = (std::min)((std::max)(processors, 2u) - 1u, sizeof(void*) < 8 ? 4u : 15u);
        }
        threads = static_cast<unsigned int>((std::min<std::size_t>)(threads, m_items.size()));
        m_threads.reserve(threads);
        std::lock_guard<std::mutex> lock(m_mutex);
        try
        {
            for (; m_workers < threads; ++m_workers)
                m_threads.push_back(std::thread(&EffectCompileAhead::work, this));
        }
        catch (const std::exception&)
        {
            // No thread or memory is left. The ones that started go on, or the caller compiles everything.
        }
    }

    // Waits for the effects being compiled and drops the others.
    ~EffectCompileAhead()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        for (std::size_t i = 0; i < m_threads.size(); ++i)
            m_threads[i].join();
    }

    std::size_t size() const { return m_items.size(); }

    // Whether an effect is in the batch and was not taken.
    bool has(const std::string& name)
    {
        const std::map<std::string, std::size_t>::const_iterator found = m_index.find(name);
        if (found == m_index.end())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_items[found->second].state != Gone;
    }

    // The same for an effect under this key.
    bool has(const std::string& name, const std::string& key)
    {
        return has(name) && m_items[m_index[name]].effect.key == key;
    }

    // Waits at most `milliseconds` until take() can answer. Returns whether it can.
    bool wait(const std::string& name, unsigned int milliseconds)
    {
        if (!has(name))
            return true;
        const Item& item = m_items[m_index[name]];

        std::unique_lock<std::mutex> lock(m_mutex);
        if (!isPending(item))
            return true;
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        m_done.wait_for(lock, std::chrono::milliseconds(milliseconds), [&] { return !isPending(item); });
        m_waitSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (m_lastWait != name)
            ++m_waited;
        m_lastWait = name;
        return !isPending(item);
    }

    // Returns the result of an effect and waits for it. It is empty when the caller has to compile the
    // effect: the batch does not have it under this key, or no worker is left to compile it.
    CompiledEffect take(const std::string& name, const std::string& key)
    {
        if (!has(name, key))
            return CompiledEffect();
        while (!wait(name, 1000))
        {
        }
        Item& item = m_items[m_index[name]];

        std::lock_guard<std::mutex> lock(m_mutex);
        if (item.state == Waiting)
            ++m_left;
        else if (m_lastWait != name)
            ++m_ready;
        item.state = Gone;
        CompiledEffect result;
        std::swap(result, item.result);
        return result;
    }

    // Drops the effects that no worker has begun; those that are finished can still be taken. `each` gets
    // the threads, which may have to end sooner than they were made to.
    template <class Function>
    void stop(Function each)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
        for (std::size_t i = 0; i < m_threads.size(); ++i)
            each(m_threads[i]);
    }

    // Whether take() would answer now, with the work of a worker.
    bool ready(const std::string& name)
    {
        const std::map<std::string, std::size_t>::const_iterator found = m_index.find(name);
        std::lock_guard<std::mutex> lock(m_mutex);
        return found != m_index.end() && m_items[found->second].state == Ready;
    }

    // Whether workers are still compiling.
    bool busy()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_workers != 0;
    }

    // One line on how the batch went, for a log.
    std::string report()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        char line[160];
        std::snprintf(line, sizeof(line),
                      "%u effects compiled ahead by %u compilers; %u ready, %u waited for (%.2f s), %u left",
                      static_cast<unsigned int>(m_items.size()), m_compilers, m_ready, m_waited,
                      m_waitSeconds, m_left);
        return line;
    }

private:
    enum State { Waiting, Compiling, Ready, Gone };
    struct Item
    {
        Effect         effect;
        State          state;
        CompiledEffect result;
    };

    EffectCompileAhead(const EffectCompileAhead&);
    EffectCompileAhead& operator=(const EffectCompileAhead&);

    bool isPending(const Item& item) const
    {
        return item.state == Compiling || (item.state == Waiting && m_workers != 0);
    }

    bool hasNext()
    {
        while (m_next < m_items.size() && m_items[m_next].state != Waiting)
            ++m_next;
        return m_next < m_items.size();
    }

    CompiledEffect compile(const Compiler& compiler, const Effect& effect) const
    {
        CompiledEffect result;
        try
        {
            for (std::size_t i = 0; i < m_profiles.size(); ++i)
            {
                if (m_profiles[i].ps < effect.firstPs)
                    continue;
                std::string bytecode;
                EffectProfile profile = m_profiles[i];
                profile.unsure = effect.unsure;
                const Answer answer = compiler(effect.source, profile, bytecode);
                if (answer == Refused)
                {
                    result.refused.push_back(m_profiles[i]);
                    continue;
                }
                if (answer == Accepted)
                {
                    result.accepted = m_profiles[i];
                    result.bytecode.swap(bytecode);
                }
                break;
            }
        }
        catch (const std::exception&)
        {
        }
        return result;
    }

    void work()
    {
        std::fesetenv(&m_environment);
        compileItems();
        std::lock_guard<std::mutex> lock(m_mutex);
        --m_workers;
        m_done.notify_all();
    }

    void compileItems()
    {
        Compiler compiler;
        try
        {
            compiler = m_makeCompiler();
        }
        catch (const std::exception&)
        {
        }
        if (!compiler)
            return;

        std::unique_lock<std::mutex> lock(m_mutex);
        ++m_compilers;
        while (!m_stop && hasNext())
        {
            Item& item = m_items[m_next];
            item.state = Compiling;

            lock.unlock();
            CompiledEffect result = compile(compiler, item.effect);
            lock.lock();

            std::swap(item.result, result);
            item.state = Ready;
            m_done.notify_all();
        }
    }

    const std::vector<EffectProfile>   m_profiles;
    const CompilerMaker                m_makeCompiler;
    std::fenv_t                        m_environment;   // of the owner: the compiler folds constants
    std::vector<Item>                  m_items;
    std::map<std::string, std::size_t> m_index;         // name -> m_items; the owner's alone
    std::vector<std::thread>           m_threads;

    std::mutex                         m_mutex;         // guards everything below and the states
    std::condition_variable            m_done;          // an effect is ready, or a worker ended
    std::size_t                        m_next;          // no effect before this one is Waiting
    unsigned int                       m_workers;       // that have not ended
    unsigned int                       m_compilers;
    bool                               m_stop;

    unsigned int                       m_ready, m_waited, m_left;
    double                             m_waitSeconds;
    std::string                        m_lastWait;
};

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_RA_EFFECTCOMPILEAHEAD_H
