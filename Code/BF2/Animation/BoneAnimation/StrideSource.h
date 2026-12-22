#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#9 and #11.
// Called once after the native trigger walk, on the local soldier only.
#include "AnimationSystem.h"
#include "Bundle.h"
#include "ValueHolder.h"
#include "BafSampler.h"
#include "BundlePlayer.h"
#include "Trigger.h"
#include "../../Geom/StrideMap.h"
#include "../../Math/Mat4.h"
#include <typeinfo>

namespace dice { namespace anim {
// Read-only access, no new fields, virtual slots or asset references held
// after sampling. Match getPlayingAnimationLength(...,true)'s player.
struct StrideBinding {
    using Candidate=locomotion::stride::Candidate;
    static Candidate describe(const Trigger* t) {
        if (t->m_bundles.size()!=1) return {};
        const bool forward=typeid(*t)==typeid(ForwardTrigger);
        if (!forward && typeid(*t)!=typeid(MovementTrigger)) return {};
        const auto* movement=static_cast<const MovementTrigger*>(t);
        const auto* h=movement->m_valueHolder;
        const Bundle* b=t->m_bundles[0];
        if (!h || movement->m_triggerOnAcceleration || !b || !b->isLooping ||
            b->playBackward || b->useSpeedAsTime ||
            b->m_animations.size()!=(forward?1u:4u)) return {};
        return {t,b,h->normal,h->min,h->max,forward};
    }
    static bool identify(IAnimationSystem& system,locomotion::stride::Roles& roles,
                         locomotion::stride::Mix& mix,unsigned input,float speed) {
        const auto* rig=dynamic_cast<const AnimationSystem*>(&system);
        if (!rig || rig->m_triggerPose || !rig->m_activeTrigger || rig->m_players.size()>64)
            return false;
        const Trigger* active=nullptr;
        for (auto it=rig->m_players.rbegin();it!=rig->m_players.rend();++it) {
            const auto* player=*it;
            if (player && player->m_isMovement) {
                if (player->m_isPostTrigger || !(player->m_speed>0)) return false;
                active=player->m_trigger;
                break;
            }
        }
        unsigned budget=64;
        return active && collect(rig->m_activeTrigger,roles,describe,budget) &&
               roles.resolve(active,speed,(int((input>>19)&31)-15)/15.f,
                             (int((input>>24)&31)-15)/15.f,mix);
    }
};
namespace stride_source {
using namespace locomotion::stride;

inline bool valid(BoneAnimation* clip) {
    if (!clip || !clip->m_loaded || !clip->looping || clip->m_jitterChance ||
        !(clip->length>.1f && clip->length<5.f && std::fabs(clip->length*clip->m_invLength-1)<.001f) ||
        clip->m_boneCount<10 || clip->m_boneCount>255 || clip->m_maxBoneId>=256 ||
        !clip->m_boneIds || !clip->m_boneIdToIndex || clip->m_maxBoneId<10 ||
        !clip->m_compressed.boneData || clip->m_compressed.frameCount<2 ||
        clip->m_compressed.boneCount!=clip->m_boneCount) return false;
    for (unsigned i=1;i<=10;++i)
        if (clip->m_boneIdToIndex[i]>=clip->m_boneCount) return false;
    return true;
}

inline bool sample(BoneAnimation& clip,float phase,PoseBuffer out) {
    const auto reader=bafSampler(clip);
#if defined(BF2_ANIM_STRIDE_JOBS) && BF2_ANIM_STRIDE_JOBS
    // The jobs branch supplies LocalFrameCache in the caller.
    return reader.sample(phase*clip.length,out);
#else
    // On the serial base the decoder has only a shared last-frame cache.
    // Preserve its exact bytes, even before the first frame was decoded.
    static_assert(offsetof(BoneAnimation,m_frameB)-offsetof(BoneAnimation,m_lastTime)==12,
                  "Review serial decoder cache layout");
    unsigned char saved[16];
    auto* cache=reinterpret_cast<unsigned char*>(&clip)+offsetof(BoneAnimation,m_lastTime);
    std::memcpy(saved,cache,sizeof(saved));
    const bool ok=reader.sample(phase*clip.length,out);
    std::memcpy(cache,saved,sizeof(saved));
    return ok;
#endif
}

inline bool evaluate(IAnimationSystem& system,const void* key,std::uint64_t stamp,
                     float speed,float dt,Clock& clock,Packet& out) {
    if (!(dt>0 && dt<=.1f && speed>.25f)) return false;
    Roles roles{};
    Mix mix{};
    if (!StrideBinding::identify(system,roles,mix,unsigned(stamp),speed)) return false;
    BoneAnimation* clip[2]{};
    for (unsigned j=0;j<2;++j) {
        const auto* b=static_cast<const Bundle*>(roles.gait[mix.first+j].bundle);
        if (!b) return false;
        clip[j]=b->getAnimation(mix.axis);
        if (!valid(clip[j])) return false;
    }
    if (clip[0]==clip[1]) return false;
    float length=-1,time=-1;
    system.getPlayingAnimationLength(length,time,true);
    if (!(length>.0001f && time>=0 && time<=length && std::isfinite(length))) return false;
    const float rateA=speed/(roles.gait[mix.first].normal*clip[0]->length);
    const float rateB=speed/(roles.gait[mix.first+1].normal*clip[1]->length);
    const float rate=rateA+(rateB-rateA)*mix.t;
    if (!(rate>0 && rate<=4)) return false;
    const float phase=clock.advance(key,unsigned(stamp>>32),mix.axis,time/length,rate,dt);
    const float strength=.82f*mix.strength*smooth(clock.age/.105f);
    if (strength<=.001f) return false;

#if defined(BF2_ANIM_STRIDE_JOBS) && BF2_ANIM_STRIDE_JOBS
    LocalFrameCache privateFrames;
#endif
    PoseStorage<256> a,b;
    const auto first=a.view(),second=b.view();
    if (mix.t<1 && !sample(*clip[0],phase,first)) return false;
    if (mix.t>0 && !sample(*clip[1],phase,second)) return false;
    for (int i=1;i<=10;++i) {
        const auto* u=(mix.t<1?first:second).rotation(i);
        const auto* v=(mix.t>0?second:first).rotation(i);
        if (!u || !v) return false;
        // Shortest-arc normalized lerp. Quat::toMat divides by norm squared.
        const float dot=u->x*v->x+u->y*v->y+u->z*v->z+u->w*v->w;
        const float l=1-mix.t,r=dot<0?-mix.t:mix.t;
        const hfe::Quat q{l*u->x+r*v->x,l*u->y+r*v->y,l*u->z+r*v->z,l*u->w+r*v->w};
        const float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        if (!(n>.25f && n<1.1f)) return false;
        hfe::Mat4 local;
        q.toMat(local);
        for (int row=0;row<3;++row) for (int col=0;col<3;++col)
            out.axis[i-1][3*row+col]=local.m[4*row+col];
    }
    out.phase=phase; out.blend=mix.t; out.strength=strength;
    out.pair=mix.first; out.direction=mix.axis;
    return true;
}
}}}
