#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#9 and #11.
// Called once after the native trigger walk, on the local soldier only.
#include "AnimationSystem.h"
#include "Bundle.h"
#include "ValueHolder.h"
#include "BafSampler.h"
#include "../../Geom/StrideCycle.h"
#include "../../Math/Mat4.h"

namespace dice { namespace anim { namespace stride_source {
using namespace locomotion::stride;
// Construct lookup keys outside evaluation. Do not retain asset pointers
// across map reloads. get() and getBundleByName() are find-only.
static const std::string bundles[]={"stand_walk","stand_run","stand_sprint"};
static const std::string holders[]={"3p_stand_walk","3p_stand_run","3p_sprint"};

inline bool valid(BoneAnimation* clip) {
    if (!clip || !clip->m_loaded || !clip->looping || clip->m_jitterChance ||
        !(clip->length>.1f && clip->length<5.f && std::fabs(clip->length*clip->m_invLength-1)<.001f) ||
        clip->m_boneCount<10 || clip->m_boneCount>80 || clip->m_maxBoneId>=80 ||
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
    if (!valueHolderManager || !(dt>0 && dt<=.1f)) return false;
    auto* templ=system.getTemplate();
    auto* manager=templ ? templ->getBundleManager() : nullptr;
    if (!manager) return false;
    float nominal[3];
    for (unsigned i=0;i<3;++i) {
        const auto* v=valueHolderManager->get(holders[i]);
        if (!v) return false;
        nominal[i]=v->normal;
    }
    const unsigned input=unsigned(stamp);
    Mix mix{};
    if (!select({nominal[0],nominal[1],nominal[2]},speed,
                (int((input>>19)&31)-15)/15.f,(int((input>>24)&31)-15)/15.f,mix)) return false;
    BoneAnimation* clip[2]{};
    for (unsigned j=0;j<2;++j) {
        const unsigned gait=mix.first+j;
        const Bundle* b=manager->getBundleByName(bundles[gait]);
        if (!b || !b->isLooping || b->playBackward || b->useSpeedAsTime ||
            b->m_animations.size()!=(gait==2 ? 1u:4u)) return false;
        clip[j]=b->getAnimation(mix.axis);
        if (!valid(clip[j])) return false;
    }
    if (clip[0]==clip[1]) return false;
    float length=-1,time=-1;
    system.getPlayingAnimationLength(length,time,true);
    if (!(length>.0001f && time>=0 && time<=length && std::isfinite(length))) return false;
    const float rateA=speed/(nominal[mix.first]*clip[0]->length);
    const float rateB=speed/(nominal[mix.first+1]*clip[1]->length);
    const float rate=rateA+(rateB-rateA)*mix.t;
    if (!(rate>0 && rate<=4)) return false;
    const float phase=clock.advance(key,unsigned(stamp>>32),mix.axis,time/length,rate,dt);
    const float strength=.82f*mix.strength*smooth(clock.age/.105f);
    if (strength<=.001f) return false;

#if defined(BF2_ANIM_STRIDE_JOBS) && BF2_ANIM_STRIDE_JOBS
    LocalFrameCache privateFrames;
#endif
    PoseStorage<80> a,b;
    const auto first=a.view(),second=b.view();
    if (!sample(*clip[0],phase,first) || !sample(*clip[1],phase,second)) return false;
    for (int i=1;i<=10;++i) {
        const auto* u=first.rotation(i);
        const auto* v=second.rotation(i);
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
