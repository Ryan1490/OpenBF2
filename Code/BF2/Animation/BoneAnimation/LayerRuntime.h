#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. One bounded publication
// per visible soldier update. Readers never wait or touch a game object.
#include "../../Geom/VisualAdditive.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include "RadioPose.h"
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
    bool publish(const void* key,std::uint64_t stamp,const Frame& f) {
        unsigned seq=generation.load();
        if ((seq&1) || !generation.compare_exchange_strong(seq,seq+1)) return false;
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
        return generation.load()==seq;
    }
};
inline Mail& mail(const void* key) {
    static Mail store[1024]{};
    return store[bucket(key)];
}
struct State {
    const void* owner;
    const void* item;
    unsigned serial;
    bool hurt;
    Envelope envelope;
    radio::Gesture gesture;
    unsigned sequence;
};
inline State& lookup(const void* owner) {
    static thread_local State slots[1024]{};
    auto& s=slots[bucket(owner)];
    if (s.owner!=owner) { s={}; s.owner=owner; }
    return s;
}
inline void hit(const void* owner) { lookup(owner).hurt=true; }
#if defined(BF2_ANIM_GESTURES) && BF2_ANIM_GESTURES && defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG
inline bool beginRadio(const void* owner,const void* item,IAnimationSystem* system,
                       const std::string& name) {
    auto& state=lookup(owner);
    unsigned id=1;
    while (id<=9 && !feet::same(name.c_str(),VisualBinding::names()[id].c_str())) ++id;
    const unsigned choice=(state.serial+state.sequence)&1;
    const auto* clip=VisualBinding::gesture(system,id,choice);
    if (!clip) return false;
    auto& g=state.gesture;
    g.start(id,choice,clip->length,clip->fadeInTime,clip->fadeOutTime);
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
