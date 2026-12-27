#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Client presentation only.
#include "../../../Geom/HybridBody.h"
#include "../../../Geom/ProneDisplay.h"
#include "../../../Geom/IGeometryTemplate.h"
#include "../../../Animation/BoneAnimation/Bundle.h"
#include "../../../Animation/BoneAnimation/BoneAnimation.h"
#include "../../../Math/Quat.h"
#if defined(BF2_ANIM_BODY_STRIDE) && BF2_ANIM_BODY_STRIDE
#include "../../Functions/FunctionEngine.h"
#include "../../../Animation/BoneAnimation/TriggerManager.h"
#include "../../../Animation/BoneAnimation/StrideSource.h"
#include "../../../Geom/BodyStride.h"
#endif

namespace dice { namespace hfe { namespace world { namespace localbody {
using namespace hybrid;

// Instance lifetime follows the local soldier. Adapted from OpenBF2CE
// e6e148403 SoldierShadowProxy.cpp (GPL-3.0). Never tick a second animation
// player: events, RNG, collision pose and item triggers must stay native.
struct Instance {
    void* source;
    void* mesh;
    void release() {
        if (mesh) static_cast<IBase*>(mesh)->release();
        source=mesh=nullptr;
    }
    void bind(void* geometry) {
        void* next=geometry ? geometry_part::getTemplate(geometry) : nullptr;
        if (source==next) return;
        release();
        source=next;
        if (next) mesh=static_cast<geom::IGeometryTemplate*>(next)->createInstance();
    }
};

inline bool sample(anim::BoneAnimation* clip,float phase,Mat4* out) {
    if (!clip || !clip->m_loaded || clip->m_jitterChance || !clip->m_boneIdToIndex ||
        !clip->m_boneIds || clip->m_maxBoneId<10 || clip->m_maxBoneId>=256 ||
        clip->m_boneCount<11 || clip->m_boneCount>255 || !clip->m_compressed.boneData ||
        clip->m_compressed.boneCount!=clip->m_boneCount || clip->m_compressed.frameCount<1 ||
        !(clip->length>0 && clip->length<120 && std::fabs(clip->length*clip->m_invLength-1)<.001f))
        return false;
#if defined(BF2_ANIM_STRIDE_JOBS) && BF2_ANIM_STRIDE_JOBS
    anim::LocalFrameCache privateFrames;
#else
    struct Restore {
        unsigned char* addr;
        unsigned char bytes[16];
        ~Restore() { std::memcpy(addr,bytes,sizeof(bytes)); }
    } saved{reinterpret_cast<unsigned char*>(&clip->m_lastTime)};
    static_assert(offsetof(anim::BoneAnimation,m_frameB)-offsetof(anim::BoneAnimation,m_lastTime)==12,
                  "Review decoder cache layout");
    std::memcpy(saved.bytes,saved.addr,sizeof(saved.bytes));
#endif
    for (int i=0;i<=10;++i) {
        unsigned track=clip->m_boneIdToIndex[i];
        if (track>=unsigned(clip->m_boneCount) || clip->m_boneIds[track]!=i) return false;
        Quat q; Vec3 t;
        clip->getValue(i,phase*clip->length,q,t,1.f);
        if (!(std::fabs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1)<.02f &&
              std::fabs(t.x)+std::fabs(t.y)+std::fabs(t.z)<6)) return false;
        q.toMat(out[i]);
        out[i].m[12]=t.x; out[i].m[13]=t.y; out[i].m[14]=t.z;
    }
    return true;
}
inline void mix(Mat4* dest,const Mat4* other,float w) {
    using namespace geom::body;
    for (int i=0;i<=10;++i) {
        axes(dest[i],blend(rotation(dest[i]),rotation(other[i]),w));
        for (int k=12;k<=14;++k) dest[i].m[k]+=w*(other[i].m[k]-dest[i].m[k]);
    }
}

struct View {
    const void* owner;
    const void* geometry;
    const void* arms;
    Instance body,kit;
    int kitGeom;
    bool ready;
    unsigned pose,gait;
    locomotion::State graph;
    float phase,elapsed,duration,side;
    Mat4 previous[11],local[11],absolute[80];
#if defined(BF2_ANIM_BODY_STRIDE) && BF2_ANIM_BODY_STRIDE
    locomotion::bodystride::Cycle cycle{};
    bool following=false;
    // [TEMP] Only scripted trials report changes of posture or sampled axes.
    unsigned reported=0,reports=0;
    void report(unsigned posture,unsigned tracks,unsigned mask,float offset,float speed) {
        if (!anim::stride_source::scripted || reports>=96) return;
        const unsigned key=1+posture+(mask<<2);
        if (key==reported) return;
        reported=key; ++reports;
        std::fprintf(stderr,"BF2_BODY_STRIDE pose=%u tracks=%u mask=%x phase=%.5f back=%.4f speed=%.3f rate=%.3f\n",
                     posture,tracks,mask,phase,offset,speed,cycle.speed);
    }

    // Only the visual pose is committed. A missing contributor rejects the
    // complete mix and lets the old adapter choose a safe single gait.
    bool stridePose(anim::IAnimationSystem& system,Motion motion,unsigned posture,
                    bool moving,float dt,Mat4* target) {
        namespace bs=locomotion::bodystride;
        namespace st=locomotion::stride;
        auto* manager=system.getTemplate()->getTriggerManager();
        if (!manager) return false;
        static const std::string root("root");
        auto* group=bs::stance(manager->getTriggerByName(root,false),posture);
        if (!group) return false;
        if (!moving) {
            const auto* idle=group->getChildren()[0];
            if (!idle || idle->m_bundles.size()!=1 ||
                (posture ? typeid(*idle)!=typeid(anim::Trigger) :
                 typeid(*idle)!=typeid(anim::MovementTrigger))) return false;
            const auto* b=idle->m_bundles[0];
            if (!b || b->m_animations.size()!=1 || b->useSpeedAsTime ||
                b->playBackward || !sample(b->getAnimation(0),0,target)) return false;
            phase=0; cycle={};
            report(posture,1,0,0,motion.speed);
            return true;
        }
        st::Roles roles{};
        if (!bs::movements(*group,posture,anim::StrideBinding::describe,roles)) return false;
        auto next=cycle;
        st::Plan plan{};
        if (!next.select(roles,posture,owner,motion.speed,motion.x,motion.z,dt,plan)) return false;
        Mat4 scratch[11];
        float weight=0,cyclesPerMetre=0,back=0;
        unsigned mask=0;
        for (unsigned j=0;j<plan.count;++j) {
            const auto& part=plan.samples[j];
            const auto& role=roles.gait[part.gait];
            auto* b=static_cast<const anim::Bundle*>(role.bundle);
            if (!b) return false;
            auto* clip=b->getAnimation(part.axis);
            if (!anim::stride_source::valid(clip)) return false;
            float offset=0;
            if (part.axis==1) {
                const auto* sideClip=b->getAnimation(next.direction.x>0?2:3);
                const auto* seconds=anim::stride_source::backwardOffset;
                if (!seconds || !sideClip || !sideClip->m_loaded ||
                    !(sideClip->length>.1f && sideClip->length<5.f)) return false;
                offset=st::backPhase(0,*seconds,sideClip->length,clip->length);
                if (!std::isfinite(offset)) return false;
                back=offset;
            }
#if defined(BF2_ANIM_FOOT_SYNC) && BF2_ANIM_FOOT_SYNC
            const float time=anim::feet::table().sample(b,part.axis,phase,offset);
#else
            const float time=st::wrap(phase+offset);
#endif
            if (!(time>=0 && time<1) || !sample(clip,time,j?scratch:target)) return false;
            weight+=part.weight;
            if (j) mix(target,scratch,part.weight/weight);
            cyclesPerMetre+=part.weight/(role.normal*clip->length);
            mask|=1u<<(4*part.gait+part.axis);
        }
        if (!next.advance(phase,cyclesPerMetre,dt)) return false;
        cycle=next;
        report(posture,plan.count,mask,back,motion.speed);
        return true;
    }
#endif

    void release() {
        body.release(); kit.release();
        owner=geometry=arms=nullptr; ready=false;
    }
    bool evaluate(anim::Skeleton* rig,anim::IAnimationSystem* system,Motion motion,
                  unsigned posture,unsigned speedIndex,float dt) {
        if (!rig || !rig->m_bones || !geom::body::accepts(rig->m_boneTemplates,rig->m_boneCount) ||
            !system || !system->getTemplate() || posture>2 ||
            !(dt>=0 && dt<=.25f && motion.speed>=0 && motion.speed<100 &&
              std::fabs(motion.x)<=1.01f && std::fabs(motion.z)<=1.01f)) return false;
        auto* manager=system->getTemplate()->getBundleManager();
        if (!manager) return false;
        static const std::string roles[]={"stand_rightFootBack","stand_walk","stand_run",
            "stand_sprint","crouch_still","crouch_move","prone_still","prone_move","stand_leftFootBack"};
        if (!ready) graph={};
        const unsigned input=locomotion::pack(posture,speedIndex,motion.speed);
        if (!input) return false;
        const auto edge=graph.advance(input|locomotion::direction(motion.x,motion.z));
        Selection s=hybrid::select(posture,graph.gait,motion);
        const bool moving=graph.gait!=locomotion::Idle;
        unsigned ms=edge.ms;
        if (!ready) { phase=0; duration=0; side=s.side; }
        Mat4 target[11];
#if defined(BF2_ANIM_BODY_STRIDE) && BF2_ANIM_BODY_STRIDE
        if (!ready || pose!=posture) { cycle={}; reported=0; }
        const bool active=functions::has(functions::AnimationBodyStride) &&
                          functions::on(functions::AnimationBodyStride);
        const bool resolved=active && stridePose(*system,motion,posture,moving,dt,target);
        if (ready && resolved!=following && !ms) ms=100;
        following=resolved;
        if (!resolved) {
            cycle={};
            if (active) report(posture,0,0x1000,0,motion.speed);
#else
        {
#endif
            const auto* group=manager->getBundleByName(roles[s.gait]);
            if (!group && s.gait==0) group=manager->getBundleByName(roles[8]);
            if (!group) return false;
            auto* primary=group->getAnimation(s.primary);
            if (!primary) primary=group->getAnimation(0);
            if (!moving) phase=0;
            Mat4 lateral[11];
            if (!sample(primary,phase,target)) return false;
            side+=(s.side-side)*(1-std::exp(-dt*20));
            if (side>.001f && sample(group->getAnimation(s.secondary),phase,lateral))
                mix(target,lateral,side);
            if (moving) {
                phase+=dt/primary->length;
                phase-=std::floor(phase);
            }
        }
        if (ready && ms) {
            for (int i=0;i<11;++i) previous[i]=local[i];
            duration=.001f*ms;
            elapsed=0;
        }
        pose=posture; gait=s.gait;
        if (duration>0) {
            elapsed+=dt;
            mix(target,previous,1-hybrid::fade(elapsed,duration));
            if (elapsed>=duration) duration=0;
        }
        Mat4 root=Mat4::getIdentity();
        root.m[13]=-1;
        for (int i=0;i<80;++i) {
            if (i<=10) local[i]=target[i];
            const Mat4& bone=i<=10 ? local[i] : rig->m_bones[i].m_transform;
            absolute[i].mult(bone,i ? absolute[geom::body::parent(i)] : root);
        }
        return true;
    }
};
}}}}
