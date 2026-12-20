// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/5
// Optional client scopes. Each module reports separately at orderly shutdown.
#pragma once

#if !DEDICATED && defined(BF2_ANIM_PROFILE) && BF2_ANIM_PROFILE
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

namespace dice { namespace anim { namespace profile {

enum Stage { Controller, Triggers, Sample, Blend, Ik, Hierarchy, Palette, BatchWall, JobWait, Count };
using Time = std::uint64_t;

struct Counter
{
    std::atomic<Time> calls{0}, units{0}, inclusive{0}, exclusive{0};
};

struct alignas(64) Totals
{
    Counter values[Count];
};

// Each counter has one writer. Relaxed loads also permit a shutdown snapshot.
inline void add(std::atomic<Time>& total, Time value)
{
    total.store(total.load(std::memory_order_relaxed) + value, std::memory_order_relaxed);
}

inline void record(Totals& totals, Stage stage, Time elapsed, Time children, Time units)
{
    Counter& c = totals.values[stage];
    add(c.calls, 1);
    add(c.units, units);
    add(c.inclusive, elapsed);
    add(c.exclusive, elapsed - children);
}

struct Registry
{
    static constexpr unsigned capacity = 128;
    Totals slots[capacity];
    std::atomic<unsigned> issued{0};
    char fileName[1024] = {};
    bool fine = false;

    Registry()
    {
        const char* prefix = std::getenv("BF2_ANIM_PROFILE_OUT");
        if (!prefix || !*prefix)
            return;
#ifdef BF2_IMAGE_RENDDX9
        const char* module = "renderer";
#else
        const char* module = "client";
#endif
        const int n = std::snprintf(fileName, sizeof(fileName), "%s.%s.csv", prefix, module);
        if (n < 0 || static_cast<unsigned>(n) >= sizeof(fileName))
        {
            std::fprintf(stderr, "BF2_ANIM_PROFILE_OUT: path too long\n");
            fileName[0] = 0;
            return;
        }
        const char* detail = std::getenv("BF2_ANIM_PROFILE_FINE");
        fine = detail && detail[0] == '1' && detail[1] == 0;
    }

    ~Registry()
    {
        if (!fileName[0])
            return;
        std::FILE* out = std::fopen(fileName, "wx");
        if (!out)
        {
            std::perror(fileName);
            return;
        }
        const char* names[] = {"controller", "triggers", "sample", "blend", "ik", "hierarchy", "palette",
                               "batch_wall", "job_wait"};
        static_assert(sizeof(names) / sizeof(*names) == Count, "Missing animation stage label");
        const unsigned n = issued.load();
        std::fprintf(out, "slot;stage;calls;units;inclusive_ns;exclusive_ns;fine;overflow\n");
        for (unsigned i = 0; i < n && i < capacity; ++i)
            for (int j = 0; j < Count; ++j)
            {
                const Counter& c = slots[i].values[j];
                if (c.calls.load())
                    std::fprintf(out, "%u;%s;%llu;%llu;%llu;%llu;%d;%u\n", i, names[j],
                        static_cast<unsigned long long>(c.calls.load()),
                        static_cast<unsigned long long>(c.units.load()),
                        static_cast<unsigned long long>(c.inclusive.load()),
                        static_cast<unsigned long long>(c.exclusive.load()),
                        int(fine), n > capacity ? n - capacity : 0);
            }
        const bool error = std::ferror(out) != 0;
        if (std::fclose(out) || error)
            std::fprintf(stderr, "Incomplete animation profile: %s\n", fileName);
    }
};

inline Registry& registry()
{
    static Registry state;
    return state;
}

struct Scope;
struct Local
{
    Totals* totals = nullptr;
    Scope* current = nullptr;
    bool fine = false;
    Local()
    {
        Registry& r = registry();
        if (!r.fileName[0])
            return;
        const unsigned index = r.issued.fetch_add(1, std::memory_order_relaxed);
        if (index < Registry::capacity)
            totals = &r.slots[index];
        fine = r.fine;
    }
};

inline Local& local()
{
    static thread_local Local state;
    return state;
}

struct Scope
{
    using Clock = std::chrono::steady_clock;
    Scope* parent;
    Local& owner;
    Stage stage;
    Time units;
    Time children = 0;
    Clock::time_point start;

    Scope(Stage s, Time count) : parent(nullptr), owner(local()), stage(s), units(count)
    {
        if (!owner.totals || (stage == Sample && !owner.fine))
            return;
        parent = owner.current;
        owner.current = this;
        start = Clock::now();
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope()
    {
        if (owner.current != this)
            return;
        const Time duration = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        owner.current = parent;
        if (parent)
            parent->children += duration;
        record(*owner.totals, stage, duration, children, units);
    }
};

}}}

#define BF2_ANIM_SCOPE(stage, count) ::dice::anim::profile::Scope bf2Profile##stage(::dice::anim::profile::stage, count)
#define BF2_ANIM_SAMPLE() BF2_ANIM_SCOPE(Sample, 1)
#else
#define BF2_ANIM_SCOPE(stage, count) ((void)0)
#define BF2_ANIM_SAMPLE() ((void)0)
#endif
