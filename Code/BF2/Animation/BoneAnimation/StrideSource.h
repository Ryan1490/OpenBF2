#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#9 and #11.
// Called once after the native trigger walk, on the local soldier only.
#include "AnimationSystem.h"
#include "Bundle.h"
#if defined(BF2_ANIM_FOOT_SYNC) && BF2_ANIM_FOOT_SYNC
#include "FootMarkers.h"
#endif
#include "ValueHolder.h"
#include "BafSampler.h"
#include "BundlePlayer.h"
#include "Trigger.h"
#include "../../Geom/StrideMap.h"
#include "../../Geom/StrideDirection.h"
#include "../../Game/Utility/Vars.h"
#include "../../Math/Mat4.h"
#include <cstdio>
#include <cstdlib>
#include <typeinfo>

namespace dice { namespace anim {
// Read-only access, no new fields, virtual slots or asset references held
// after sampling. Match getPlayingAnimationLength(...,true)'s player.
struct StrideBinding {
    // [TEMP] #11. Correlate item movement players with the final hand
    // and mesh samples in scripted local trials. No extra player update.
    static void reportItem(IAnimationSystem& system,unsigned serial,float speed) {
        const auto* rig=dynamic_cast<const AnimationSystem*>(&system);
        if (!rig || serial>4500 || serial%6 || rig->m_players.size()>64) return;
        std::fprintf(stderr,"BF2_ITEM_GAIT serial=%u speed=%.5f item=%.5f",serial,speed,rig->m_movementSpeed);
        for (auto* p:rig->m_players) {
            if (p && p->m_bundle && p->getSlerpFactor()>.001f)
                std::fprintf(stderr," %.48s=%.4f",p->m_bundle->getName().c_str(),p->getSlerpFactor());
        }
        std::fputc('\n',stderr);
    }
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

// Use the same live cvar handle as BundlePlayer. Bind before gameplay.
static const float* const backwardOffset=hfe::Vars::getFloat("anim_offsetBackwardTime",.5f);
static const bool scripted=std::getenv("BF2_INPUT_SCRIPT")!=nullptr;

inline bool valid(BoneAnimation* clip) {
    if (!clip || !clip->m_loaded || !clip->looping || clip->m_jitterChance ||
        !(clip->length>.1f && clip->length<5.f && std::fabs(clip->length*clip->m_invLength-1)<.001f) ||
        clip->m_boneCount<10 || clip->m_boneCount>255 || clip->m_maxBoneId>=256 ||
        !clip->m_boneIds || !clip->m_boneIdToIndex || clip->m_maxBoneId<10 ||
        !clip->m_compressed.boneData || clip->m_compressed.frameCount<2 ||
        clip->m_compressed.boneCount!=clip->m_boneCount) return false;
    for (unsigned i=1;i<=10;++i)
        if (clip->m_boneIdToIndex[i]>=clip->m_boneCount ||
            clip->m_boneIds[clip->m_boneIdToIndex[i]]!=i) return false;
    return true;
}

inline bool sample(BoneAnimation& clip,float phase,PoseBuffer out) {
    // Only validated looping clips reach this adapter. Bound work to ten
    // tracks per contributor even on rigs with many accessory bones.
    const ClipSampler reader(&clip,[](void* source,float time,PoseBuffer dst) {
        auto& baf=*static_cast<BoneAnimation*>(source);
        for (int bone=1;bone<=10;++bone) {
            hfe::Quat rotation;
            hfe::Vec3 translation;
            baf.getValue(bone,time,rotation,translation,1.f);
            if (!dst.write(bone,rotation,translation)) return false;
        }
        return true;
    });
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
    const unsigned serial=unsigned(stamp>>32);
    Clock next=clock;
    const Plan selection=plan(mix,next,key,serial,dt);
    BoneAnimation* clips[4]{};
    float offsets[4]{},rate=0;
    for (unsigned j=0;j<selection.count;++j) {
        const auto& s=selection.samples[j];
        const auto& gait=roles.gait[s.gait];
        const auto* b=static_cast<const Bundle*>(gait.bundle);
        if (!b) return false;
        auto* clip=b->getAnimation(s.axis);
        if (!valid(clip)) return false;
        clips[j]=clip;
        rate+=s.weight*speed/(gait.normal*clip->length);
        if (s.axis==1) {
            const auto* side=b->getAnimation(next.x>0?2:3);
            if (!side || !side->m_loaded || !(side->length>.1f && side->length<5.f) ||
                !backwardOffset || !std::isfinite(*backwardOffset)) return false;
            offsets[j]=backPhase(0,*backwardOffset,side->length,clip->length);
            if (!std::isfinite(offsets[j])) return false;
        }
    }
    float length=-1,time=-1;
    system.getPlayingAnimationLength(length,time,true);
    if (!(length>.0001f && time>=0 && time<=length && std::isfinite(length) &&
          rate>0 && rate<=4)) return false;
    const float phase=next.advance(key,serial,time/length,rate,dt);
    const float strength=.82f*mix.strength*selection.power*smooth(next.age/.105f);
    if (strength<=.001f) { clock=next; return false; }

#if defined(BF2_ANIM_STRIDE_JOBS) && BF2_ANIM_STRIDE_JOBS
    LocalFrameCache privateFrames;
#endif
    PoseStorage<11> scratch;
    const auto pose=scratch.view();
    hfe::Quat rotations[10]{};
    // Accumulate in the hemisphere of the strongest source. The chosen
    // reference must not flip one contributor independently at a seam.
    unsigned first=0;
    for (unsigned j=1;j<selection.count;++j)
        if (selection.samples[j].weight>selection.samples[first].weight) first=j;
    hfe::Quat basis[10];
    for (unsigned k=0;k<selection.count;++k) {
        const unsigned j=k==0?first:k==first?0:k;
        float samplePhase=wrap(phase+offsets[j]);
#if defined(BF2_ANIM_FOOT_SYNC) && BF2_ANIM_FOOT_SYNC
        const auto& track=selection.samples[j];
        samplePhase=feet::table().sample(roles.gait[track.gait].bundle,track.axis,phase,offsets[j]);
#endif
        if (!sample(*clips[j],samplePhase,pose)) return false;
        for (int i=0;i<10;++i) {
            const auto* u=pose.rotation(i+1);
            if (!u) return false;
            if (!k) basis[i]=*u;
            const auto& v=basis[i];
            const float dot=u->x*v.x+u->y*v.y+u->z*v.z+u->w*v.w;
            if (!(std::fabs(dot)>.001f && std::fabs(dot)<1.1f)) return false;
            const float w=(dot<0?-1.f:1.f)*selection.samples[j].weight;
            auto& q=rotations[i];
            q.x+=w*u->x; q.y+=w*u->y; q.z+=w*u->z; q.w+=w*u->w;
        }
    }
    for (int i=0;i<10;++i) {
        const auto& q=rotations[i];
        const float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        if (!(n>.25f && n<1.1f)) return false;
        hfe::Mat4 local;
        q.toMat(local);
        for (int row=0;row<3;++row) for (int col=0;col<3;++col)
            out.axis[i][3*row+col]=local.m[4*row+col];
    }
    clock=next;
    out.phase=phase; out.blend=mix.t; out.strength=strength;
    out.pair=mix.first; out.direction=mix.axis;
    // [TEMP] #11. Bounded directional evidence for the opt-in client.
    static thread_local unsigned reports=0;
    if (scripted && reports<360 && serial%3==0) {
        ++reports;
        std::fprintf(stderr,"BF2_STRIDE_DIR serial=%u x=%.5f z=%.5f tracks=%u phase=%.6f power=%.5f back=%.5f\n",
            serial,next.x,next.z,selection.count,phase,selection.power,
            selection.samples[0].axis==1?offsets[0]:0.f);
    }
    return true;
}
}}}
