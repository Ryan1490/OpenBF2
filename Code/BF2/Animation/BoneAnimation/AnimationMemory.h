// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/6
#pragma once

#if !DEDICATED && defined(BF2_ANIM_MEMORY) && BF2_ANIM_MEMORY
#define BF2_ANIM_MEMORY_ENABLED 1
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace dice { namespace anim { namespace memory {
enum Site { Load, Create, Release, Queue, Pose, Player, PlayRequest, UsedBones, Transition, Deferred, Count };
using Value = std::uint64_t;
using Total = std::atomic<Value>;

struct Counter
{
    Total calls{0}, allocations{0}, frees{0}, bytes{0}, peak{0};
};

struct alignas(64) Thread
{
    Counter sites[Count];
    unsigned char padding[64 - (sizeof(Counter) * Count) % 64];
};

struct Registry
{
    static constexpr unsigned limit = 128;
    Thread threads[limit];
    std::atomic<unsigned> issued{0};
    char path[1024] = {};

    Registry()
    {
        const char* prefix = std::getenv("BF2_ANIM_MEMORY_OUT");
        if (!prefix || !*prefix)
            return;
        const int n = std::snprintf(path, sizeof(path), "%s.memory.csv", prefix);
        if (n < 0 || static_cast<unsigned>(n) >= sizeof(path))
        {
            std::fprintf(stderr, "BF2_ANIM_MEMORY_OUT: path too long\n");
            path[0] = 0;
        }
    }

    void write()
    {
        if (!path[0])
            return;
        std::FILE* out = std::fopen(path, "wx");
        if (!out)
        {
            std::perror(path);
            return;
        }
        const char* names[] = {"load", "create", "release", "queue", "pose", "player",
                               "play_request", "used_bones", "pose_transition", "deferred"};
        static_assert(sizeof(names) / sizeof(*names) == Count, "missing memory site");
        std::fprintf(out, "slot;site;calls;allocations;frees;bytes;peak_capacity;overflow\n");
        const unsigned n = issued.load();
        for (unsigned i = 0; i < n && i < limit; ++i)
            for (unsigned j = 0; j < Count; ++j)
            {
                const Counter& c = threads[i].sites[j];
                if (c.calls || c.allocations || c.frees || c.peak)
                    std::fprintf(out, "%u;%s;%llu;%llu;%llu;%llu;%llu;%u\n", i, names[j],
                        static_cast<unsigned long long>(c.calls.load()),
                        static_cast<unsigned long long>(c.allocations.load()),
                        static_cast<unsigned long long>(c.frees.load()),
                        static_cast<unsigned long long>(c.bytes.load()),
                        static_cast<unsigned long long>(c.peak.load()), n > limit ? n - limit : 0);
            }
        if (std::fclose(out))
            std::perror(path);
    }
};

struct Report
{
    Registry& registry;
    ~Report() { registry.write(); }
};

inline Thread* acquire()
{
    static Registry registry;
    static Report report{registry};
    if (!registry.path[0])
        return nullptr;
    const unsigned i = registry.issued.fetch_add(1, std::memory_order_relaxed);
    return i < Registry::limit ? &registry.threads[i] : nullptr;
}

inline Thread* counters()
{
    static thread_local Thread* const local = acquire();
    return local;
}

// Only the owning thread writes its slot. Shutdown may read a snapshot.
inline void add(Total& total, Value n)
{
    total.store(total.load(std::memory_order_relaxed) + n, std::memory_order_relaxed);
}

inline void record(Site site, Value calls, Value allocations, Value frees, Value bytes, Value peak)
{
    if (Thread* local = counters())
    {
        Counter& c = local->sites[site];
        add(c.calls, calls);
        add(c.allocations, allocations);
        add(c.frees, frees);
        add(c.bytes, bytes);
        if (peak > c.peak.load(std::memory_order_relaxed))
            c.peak.store(peak, std::memory_order_relaxed);
    }
}

inline unsigned& depth()
{
    static thread_local unsigned value = 0;
    return value;
}

struct TransitionScope
{
    TransitionScope()
    {
        ++depth();
        record(Transition, 1, 0, 0, 0, 0);
    }
    ~TransitionScope() { --depth(); }
};

inline void player(bool created, Value bytes)
{
    record(depth() ? Transition : Player, 0, created, !created, created ? bytes : 0, 0);
}

// A single push or swap with an empty vector can replace at most one backing store.
// Never use this for a range of operations or a call into an external geometry provider.
template<class T>
struct Watch
{
    const std::vector<T>& queue;
    const std::size_t before;
    explicit Watch(const std::vector<T>& q) : queue(q), before(q.capacity()) {}
    ~Watch()
    {
        const auto after = queue.capacity();
        const bool changed = before != after;
        record(Queue, 1, changed && after, changed && before, changed ? after * sizeof(T) : 0,
               before > after ? before : after);
    }
};
}}}

#define BF2_ANIM_RECORD(site, ...) ::dice::anim::memory::record(::dice::anim::memory::site, __VA_ARGS__)
#define BF2_ANIM_PLAYER(created, bytes) ::dice::anim::memory::player(created, bytes)
#define BF2_ANIM_TRANSITION() ::dice::anim::memory::TransitionScope transitionScope
#define BF2_ANIM_WATCH(q) ::dice::anim::memory::Watch<decltype(q)::value_type> watchQueue(q)
#else
#define BF2_ANIM_MEMORY_ENABLED 0
#define BF2_ANIM_RECORD(...) ((void)0)
#define BF2_ANIM_PLAYER(...) ((void)0)
#define BF2_ANIM_TRANSITION() ((void)0)
#define BF2_ANIM_WATCH(q) ((void)0)
#endif
