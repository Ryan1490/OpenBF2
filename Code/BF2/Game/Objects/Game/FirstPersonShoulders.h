#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. No SoldierTemplate layout change.
#include <vector>
#include <cstdlib>
#include <cstring>

namespace dice { namespace hfe { namespace world { namespace shoulders {
// Template authoring, destruction and local presentation share the game
// thread. Allocate only when a mod writes a non-default property.
struct Profiles {
    struct Entry { const void* key; int percent; };
    std::vector<Entry> entries;
    int get(const void* key) const {
        for (const auto& e:entries) if (e.key==key) return e.percent;
        return -1;
    }
    void set(const void* key,int value) {
        if (!key) return;
        if (value<-1 || value>100) value=0;
        for (auto& e:entries) if (e.key==key) {
            if (value==-1) { e=entries.back(); entries.pop_back(); }
            else e.percent=value;
            return;
        }
        if (value!=-1) entries.push_back({key,value});
    }
};
inline Profiles& profiles() {
    static Profiles p;
    return p;
}
inline bool requested() {
    static const char* const flag=std::getenv("BF2_ANIM_SHOULDERS");
    static const bool enabled=flag && std::strcmp(flag,"1")==0;
    return enabled;
}
inline float amount(int setting,bool optedIn,bool authority) {
    // Until a negotiated remote capability exists, only a local host
    // can opt into this experiment. Never infer support from mod names.
    if (!authority || !optedIn || setting < -1 || setting>100) return 0;
    return setting<0 ? .50f : .01f*setting;
}
}}}}
