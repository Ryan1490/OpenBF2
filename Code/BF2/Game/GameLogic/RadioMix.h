// [CHOSEN, not recovered] Ryan1490/OpenBF2#15. Classification and local playback only.
#ifndef BF2_GAMELOGIC_RADIOMIX_H
#define BF2_GAMELOGIC_RADIOMIX_H

namespace dice { namespace hfe { namespace radio_mix {

// A received voice message identifies its source, not the spotted object.
struct Source {
    int team, channel, sender, listener;
    Source(int t=0, int c=0, int s=-1, int l=-1) : team(t), channel(c), sender(s), listener(l) {}
};

} } }

#if !DEDICATED
#include <chrono>
#include <map>
#include <string>

namespace dice { namespace hfe { namespace radio_mix {

inline long long now()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct Level {
    int percent = 100;
    float from = 1.0f;
    long long since = -50;

    float value(long long t) const {
        const float target = percent / 100.0f;
        if (!percent || t >= since + 40) return target;
        if (t <= since) return from;
        return from + (target-from) * (float(t-since) / 40.0f);
    }

    void set(int p, long long t) {
        p = p < 0 ? 0 : p > 100 ? 100 : p;
        if (p == percent) return;
        from = value(t);
        since = t;
        percent = p;
    }
};

struct Mix {
    Level spotted, repeat;
    float factor(bool duplicate, long long t) const {
        return spotted.value(t) * (duplicate ? repeat.value(t) : 1.0f);
    }
};
inline Mix& levels() { static Mix m; return m; }
inline void setVolume(int v) { levels().spotted.set(v,now()); }
inline void setRepeat(int v) { levels().repeat.set(v,now()); }

inline std::string lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
    return s;
}

// Multiple radio templates can refer to the same custom message in a mod.
struct Definitions {
    std::map<std::string,unsigned> references;
    unsigned revision = 1;
};
inline Definitions& definitions() { static Definitions d; return d; }
inline void replaceAlias(const std::string& before, const std::string& after) {
    if (before == after) return;
    Definitions& d = definitions();
    if (!before.empty()) {
        auto it = d.references.find(lower(before));
        if (it != d.references.end() && --it->second == 0) d.references.erase(it);
    }
    if (!after.empty()) ++d.references[lower(after)];
    ++d.revision;
}

inline bool spotKey(const std::string& name) {
    const std::string key = lower(name);
    return key == "spotted" || (key.size()>8 && key.compare(key.size()-8,8,"_spotted")==0)
        || definitions().references.count(key) != 0;
}

// A fixed window from the first report. A steady stream must not suppress a target forever.
class History {
    struct Entry {
        Source src;
        int message = -1;
        long long start = 0;
    };
    Entry entries[64];
    unsigned next = 0;
    int side = 0;
public:
    void syncTeam(int listener) {
        if (listener >= 0 && side != listener) {
            for (auto& e : entries) e.message = -1;
            next = 0;
            side = listener;
        }
    }
    bool duplicate(Source src, int message, long long time, bool record=true) {
        syncTeam(src.listener);
        if (src.sender < 0 || message < 0) return false;
        for (const auto& e : entries)
            if (e.message == message && e.src.sender == src.sender && e.src.channel == src.channel
                && e.src.team == src.team && time >= e.start && time-e.start < 3000)
                return true;
        if (!record) return false;
        Entry& e = entries[next];
        next = (next+1)%64;
        e.src = src;
        e.message = message;
        e.start = time;
        return false;
    }
};

} } }
#endif
#endif
