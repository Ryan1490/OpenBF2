// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
#include "Hooks.h"
#include <windows.h>
#include <cwchar>
#include <cstddef>

namespace obf2diag {
namespace {
constexpr unsigned capacity = 8192;
struct Sample {
    volatile LONG64 stamp;
    LONG64 ticks;
    unsigned frame, kind;
    float value;
    unsigned flags;
};
struct Channel {
    unsigned magic, version, slots, mask;
    volatile LONG64 published, busyDrops;
    Sample records[capacity];
};
static_assert(sizeof(Sample) == 32 && offsetof(Channel, records) == 32, "monitor wire layout");

struct Writer {
    Channel* page = nullptr;
    unsigned mask = 0, number = 0;
    LONG64 sequence = 0;
    volatile LONG busy = 0;
    float previousHealth = 0;
    unsigned previousFlags = ~0u;
    int previousHit = -1;

    Writer() noexcept
    {
        wchar_t key[96] = {};
        const DWORD length = GetEnvironmentVariableW(L"OBF2_MONITOR", key, 96);
        constexpr wchar_t prefix[] = L"Local\\OpenBF2Monitor-";
        if (!length || length >= 96 || std::wcsncmp(key, prefix, _countof(prefix)-1)) return;
        HANDLE mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, key);
        if (!mapping) return;
        auto* p = static_cast<Channel*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Channel)));
        CloseHandle(mapping);
        if (!p) return;
        if (p->magic != 0x314d424f || p->version != 1 || p->slots != capacity) {
            UnmapViewOfFile(p);
            return;
        }
        page = p;
        mask = p->mask & 3u;
    }
    ~Writer() { if (page) UnmapViewOfFile(page); }
};
Writer w;
}

// Bounded, non-waiting publication. Only the producer computes ring indices.
void emit(unsigned kind, float value, unsigned flags) noexcept
{
    if (!w.mask || (kind != 1 && !(w.mask & 2))) return;
    if (InterlockedCompareExchange(&w.busy, 1, 0)) {
        InterlockedIncrement64(&w.page->busyDrops);
        return;
    }
    bool send = true;
    switch (kind) {
    case 1: ++w.number; send = (w.mask & 1) != 0; break;
    case 2:
        send = value != w.previousHealth || flags != w.previousFlags;
        w.previousHealth = value;
        w.previousFlags = flags;
        break;
    case 3: send = w.previousHit != int(flags); w.previousHit = int(flags); break;
    case 4: w.previousFlags = ~0u; w.previousHit = -1; break;
    }
    if (send) {
        const LONG64 id = ++w.sequence;
        Sample& s = w.page->records[(id - 1) % capacity];
        InterlockedExchange64(&s.stamp, -id);
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        s.ticks = now.QuadPart;
        s.frame = w.number;
        s.kind = kind;
        s.value = value;
        s.flags = flags;
        InterlockedExchange64(&s.stamp, id);
        InterlockedExchange64(&w.page->published, id);
    }
    InterlockedExchange(&w.busy, 0);
}
}
