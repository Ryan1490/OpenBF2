#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. One bounded publication
// per visible soldier update. Readers never wait or touch a game object.
#include "../../Geom/VisualAdditive.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include "RadioPose.h"
#if defined(BF2_ANIM_UNIFIED) && BF2_ANIM_UNIFIED && defined(BF2_ANIM_BODY1P) && BF2_ANIM_BODY1P && \
    defined(BF2_ANIM_SHOULDERS) && BF2_ANIM_SHOULDERS && defined(BF2_ANIM_GESTURES) && BF2_ANIM_GESTURES && \
    defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG && defined(_WIN32) && !DEDICATED
#define BF2_LOCAL_RADIO 1
#include "../../Geom/UnifiedArms.h"
#include "../../Geom/HybridBody.h"
#endif
#if defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG && !DEDICATED
#include "AnimationSystemVisual.h"
#endif
namespace dice { namespace anim { class IAnimationSystem; }}
namespace dice { namespace anim { namespace layers {
using namespace hfe::geom::body;
inline unsigned bucket(const void* owner) {
    const auto n=reinterpret_cast<std::uintptr_t>(owner)>>4;
    return unsigned(n^(n>>8)^(n>>16))&1023;
}
struct Mail {
    std::atomic<unsigned> generation{0};
    std::atomic<const void*> owner{nullptr};
    std::atomic<std::uint64_t> serial{0};
    static constexpr unsigned words=sizeof(Frame)/4;
    static_assert(sizeof(Frame)%4==0 && sizeof(unsigned)==4,"frame layout");
    std::atomic<unsigned> data[words]{};
    std::atomic<bool> hasAction{false};
    std::atomic<unsigned> touched{0};
    bool publish(const void* key,std::uint64_t stamp,const Frame& f,
                 const void* expected,unsigned tick) {
        unsigned seq=generation.load();
        if ((seq&1) || !generation.compare_exchange_strong(seq,seq+1)) return false;
        // A simultaneous publisher may have taken this slot since the probe.
        if (owner.load()!=expected) {
            generation.store(seq+2);
            return false;
        }
        std::atomic_thread_fence(std::memory_order_release);
        touched.store(tick,std::memory_order_relaxed);
        owner=key;
        serial=stamp;
        // Only copy the header for additive-only frames.
        const unsigned n=f.action.count?words:unsigned(offsetof(Frame,action)/4);
        for (unsigned i=0;i<n;++i) {
            unsigned word;
            std::memcpy(&word,reinterpret_cast<const char*>(&f)+4*i,4);
            data[i].store(word,std::memory_order_relaxed);
        }
        hasAction.store(f.action.count!=0);
        generation.store(seq+2);
        return true;
    }
    bool read(const void* key,std::uint64_t stamp,Frame& out) const {
        const unsigned seq=generation.load();
        if ((seq&1) || !key || owner.load()!=key || serial.load()!=stamp) return false;
        const unsigned n=hasAction.load()?words:unsigned(offsetof(Frame,action)/4);
        out.action.count=0;
        for (unsigned i=0;i<n;++i) {
            const unsigned v=data[i].load(std::memory_order_relaxed);
            std::memcpy(reinterpret_cast<char*>(&out)+4*i,&v,4);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        return generation.load()==seq;
    }
};
// Direct mapping lost a whole gesture whenever two live soldiers hashed
// to the same entry. Keep the same total capacity with four ways per set.
// Only publishers touch the age counter. Reading a miss never evicts a pose.
constexpr unsigned ways=4;
constexpr unsigned sets=1024/ways;
struct MailSet {
    Mail slots[ways]{};
    std::atomic<unsigned> clock{0};
    bool publish(const void* key,std::uint64_t stamp,const Frame& f) {
        if (!key || !stamp) return false;
        const unsigned now=clock.fetch_add(1,std::memory_order_relaxed)+1;
        const void* owners[ways]{};
        unsigned ages[ways]{};
        for (unsigned i=0;i<ways;i++) {
            owners[i]=slots[i].owner.load(std::memory_order_relaxed);
            if (owners[i]==key) return slots[i].publish(key,stamp,f,key,now);
            ages[i]=now-slots[i].touched.load(std::memory_order_relaxed);
        }
        bool vacant=false;
        unsigned oldest=0;
        for (unsigned i=0;i<ways;i++) {
            if (!owners[i]) {
                vacant=true;
                if (slots[i].publish(key,stamp,f,nullptr,now)) return true;
            }
            if (ages[i]>ages[oldest]) oldest=i;
        }
        return !vacant && slots[oldest].publish(key,stamp,f,owners[oldest],now);
    }
    bool read(const void* key,std::uint64_t stamp,Frame& out) const {
        for (const auto& slot:slots)
            if (slot.owner.load(std::memory_order_relaxed)==key)
                return slot.read(key,stamp,out);
        return false;
    }
};
inline MailSet& mail(const void* key) {
    static MailSet store[sets]{};
    return store[bucket(key)%sets];
}
struct State {
    const void* owner;
    const void* item;
    unsigned serial;
    bool hurt;
    Envelope envelope;
    radio::Gesture gesture;
    unsigned sequence;
    unsigned touched;
};
inline State& lookup(const void* owner) {
    struct States { State slots[ways]; unsigned clock; };
    static thread_local States store[sets]{};
    auto& row=store[bucket(owner)%sets];
    const unsigned now=++row.clock;
    State* victim=row.slots;
    for (auto& s:row.slots) {
        if (s.owner==owner) { s.touched=now; return s; }
        if (!s.owner) { victim=&s; break; }
        if (now-s.touched>now-victim->touched) victim=&s;
    }
    *victim={};
    victim->owner=owner;
    victim->touched=now;
    return *victim;
}
inline void hit(const void* owner) { lookup(owner).hurt=true; }
#if defined(BF2_ANIM_GESTURES) && BF2_ANIM_GESTURES && defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG
inline bool beginRadio(const void* owner,const void* item,IAnimationSystem* system,
                       const std::string& name) {
    auto& state=lookup(owner);
    unsigned id=1;
    while (id<=9 && !feet::same(name.c_str(),VisualBinding::names()[id].c_str())) ++id;
    const unsigned choice=(state.serial+state.sequence)&1;
    float triggerFade=0;
    const auto* clip=VisualBinding::gesture(system,id,choice,&triggerFade);
    if (!clip) return false;
    auto& g=state.gesture;
    g.start(id,choice,clip->length,clip->fadeInTime,clip->fadeOutTime,triggerFade);
    if (!g.code) return false;
    state.item=item;
    ++state.sequence;
    return true;
}
#endif
struct Input {
    const void* owner;
    const void* item;
    const void* key;
    std::uint64_t stamp;
    float dt, speed;
    bool firing, aiming, loading;
    IAnimationSystem* system;
    IAnimationSystem* weapon;
};
inline void update(const Input& input) {
    auto& s=lookup(input.owner);
    const unsigned serial=unsigned(input.stamp>>32);
    if (s.item!=input.item || serial!=s.serial+1) {
        if (s.item!=input.item || (s.serial && serial!=s.serial+1)) s.gesture={};
        s.envelope={};
        s.item=input.item;
    }
    s.serial=serial;
    Frame f{};
#if defined(BF2_ANIM_ADDITIVE) && BF2_ANIM_ADDITIVE
    f.response=s.envelope.advance(input.dt,input.speed<.12f && !input.loading && !input.aiming,
                                   input.firing,s.hurt);
#endif
#if defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG && !DEDICATED
    const unsigned raw=unsigned(input.stamp);
    const unsigned gait=input.speed<.12f?0:((raw>>2)&7)<=2?1:((raw>>2)&7)==4?3:2;
    actions::Context context{raw&3,gait,1,unsigned(input.aiming),0,0};
#if defined(BF2_ANIM_EQUIPMENT) && BF2_ANIM_EQUIPMENT
    const auto gear=VisualBinding::equipmentPose(input.weapon);
    context.support=unsigned(gear.supported);
    context.equipment=gear.phase;
#endif
    if (!VisualBinding::route(input.weapon,context,f.action))
        VisualBinding::route(input.system,context,f.action);
#if defined(BF2_ANIM_GESTURES) && BF2_ANIM_GESTURES && defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG
    auto& g=s.gesture;
    if (f.action.count) g={};
    const bool priority=input.loading || input.firing || input.aiming || s.hurt ||
                        context.gait==3 || context.pose==2 || context.equipment==1 ||
                        context.equipment==3;
    if (g.code && g.advance(input.dt,priority)) {
        const auto* bundle=VisualBinding::gesture(input.system,g.code,g.variant);
        if (!bundle || !VisualBinding::sample(*bundle,g.time,Support|Head,g.weight,f.action))
            g={};
    }
#endif
#endif
    s.hurt=false;
    if (f.active()) mail(input.key).publish(input.key,input.stamp,f);
}
}}}
