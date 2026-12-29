// [CHOSEN, not recovered] Local sound diagnostics, Ryan1490/OpenBF2#1.
#pragma once

#if defined(_WIN64) && !DEDICATED
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace soundtrace {

// Versioned private channel. Addresses only join observations within a process.
// The collector never exports them or dereferences them.
enum Warning {
    Path = 1, MissingProjectile = 2, DifferentOwners = 4, SameRank = 8,
    RuleConflict = 16, UnknownRole = 32, Truncated = 64, LayerMismatch = 128
};
enum Stage {
    Request, MissingFile, Culled, OtherLayer, NoSample, Scheduled, Late,
    Limited, Voice, NoVoice, Empty, Stolen, Level, Expired, Cancelled,
    // [CHOSEN, not recovered] #16. Only this stage uses layer for peak and obstruction for cover.
    ShockRaise,
    // #1. Append only. Keep the event layout and the original stage numbers.
    UnavailableSlot, NotLoaded, SlotExpired
};

constexpr int MaxModels = 24576;
struct Record {
    const void* key;
    unsigned flags;
    int layers;
    float gain, range, halfDistance;
    int layer;
    int category, offset;
};
// Scratch storage for just one template. FH2 loads over 15,000 templates, but
// most of their names and paths are short. Only publish the bytes in use.
struct Entry : Record {
    char name[128], owner[256], family[16], automatic[16], role[32], origin[32];
    char rules[192], rejected[256], files[1024];
};
struct Event {
    volatile LONG64 sequence;
    LARGE_INTEGER clock;
    const void *key, *sample;
    int stage, frame, index, delay;
    float distance, layer, gain, range, bass, obstruction, reverb, priority;
    LONG generation;
    char file[108];
};
struct Channel {
    unsigned magic, version;
    volatile LONG generation, count, omitted, busy;
    volatile LONG64 head;
    volatile LONG writing;
    LONG textBytes, reserved[6];
    Record entries[MaxModels];
    char text[8192*704-MaxModels*sizeof(Record)];
    Event events[8192];
};
static_assert(sizeof(Record)==40 && sizeof(Event)==192 && sizeof(Channel)==64+8192*896,
              "Sound.cs and SoundTrace.h must agree");

// Keep both cursors private to the producer, never read them from shared memory.
inline Record* publish(Channel* c, const Entry& entry, int& count, int& used) {
    if (count >= MaxModels) return nullptr;
    int at = used;
    const char* fields[] = {entry.name, entry.owner, entry.family, entry.automatic, entry.role,
                            entry.origin, entry.rules, entry.rejected, entry.files};
    for (const char* field : fields) {
        const size_t size = std::strlen(field) + 1;
        if (size > sizeof(c->text)-at) return nullptr;
        std::memcpy(c->text + at, field, size);
        at += static_cast<int>(size);
    }
    Record& out = c->entries[count++];
    out = entry;
    out.offset = used;
    used = at;
    return &out;
}

class Connection {
public:
    Channel* view;
    Connection() : view(0) {
        char name[96];
        const DWORD n = GetEnvironmentVariableA("OBF2_SOUND_MONITOR", name, sizeof(name));
        if (!n || n >= sizeof(name) || std::strncmp(name, "Local\\OpenBF2Monitor-", 21))
            return;
        HANDLE file = OpenFileMappingA(FILE_MAP_WRITE, FALSE, name);
        if (!file)
            return;
        view = static_cast<Channel*>(MapViewOfFile(file, FILE_MAP_WRITE, 0, 0, sizeof(Channel)));
        CloseHandle(file);
        if (view && (view->magic != 0x31444E53 || view->version != 2)) {
            UnmapViewOfFile(view);
            view = 0;
        }
    }
    ~Connection() { if (view) UnmapViewOfFile(view); }
};

inline Channel* channel() {
    static Connection connection;
    return connection.view;
}

template<size_t N> inline bool copy(char (&out)[N], const char* text) {
    size_t i = 0;
    while (i+1 < N && text[i]) {
        out[i] = text[i];
        ++i;
    }
    out[i] = 0;
    return text[i] == 0;
}

// One producer at a time. Never wait for another thread or for the collector.
inline void emit(Stage stage, int frame, const void* key, const void* sample, int index,
                 const char* file, int delay = -1, float distance = -1, float layer = -1,
                 float gain = -1, float range = -1, float bass = -1, float obstruction = -1,
                 float reverb = -1, float priority = -1) {
    Channel* c = channel();
    if (!c) return;
    if (InterlockedCompareExchange(&c->writing, 1, 0)) {
        InterlockedIncrement(&c->busy);
        return;
    }
    const LONG64 next = c->head + 1;
    Event& e = c->events[(next-1) & 8191];
    InterlockedExchange64(&e.sequence, 0);
    QueryPerformanceCounter(&e.clock);
    e.generation = c->generation;
    e.key = key;
    e.sample = sample;
    e.stage = stage;
    e.frame = frame;
    e.index = index;
    e.delay = delay;
    e.distance = distance;
    e.layer = layer;
    e.gain = gain;
    e.range = range;
    e.bass = bass;
    e.obstruction = obstruction;
    e.reverb = reverb;
    e.priority = priority;
    if (!copy(e.file, file ? file : ""))
        e.file[sizeof(e.file)-2] = '~';
    InterlockedExchange64(&e.sequence, next);
    InterlockedExchange64(&c->head, next);
    InterlockedExchange(&c->writing, 0);
}
} // namespace soundtrace
#endif
