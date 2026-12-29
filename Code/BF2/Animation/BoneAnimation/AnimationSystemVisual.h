#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Read-only adapter for
// already-loaded single-clip bundles. Never walk events or start a player.
#include "ActionCatalog.h"
#include "EquipmentState.h"
#include "AnimationSystem.h"
#include "BundlePlayer.h"
#include "BoneAnimation.h"
#if defined(BF2_ANIM_GESTURES) && BF2_ANIM_GESTURES && defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG
#include "Trigger.h"
#include "TriggerManager.h"
#include <typeinfo>
#endif
#include "../../Math/Quat.h"

namespace dice { namespace anim {
struct VisualBinding {
    using Layer=hfe::geom::body::Layer;
    static bool valid(const Bundle* bundle) {
        if (!bundle || bundle->m_animations.size()!=1 || bundle->m_animations.front().first!=0 ||
            bundle->useSpeedAsTime || bundle->playBackward || bundle->playForever) return false;
        auto* clip=bundle->getAnimation(0);
        return clip && clip->m_loaded && !clip->m_jitterChance && clip->length>.01f &&
            clip->length<120 && std::fabs(clip->length*clip->m_invLength-1)<.001f &&
            clip->m_boneCount>0 && clip->m_boneCount<=256 && clip->m_maxBoneId<256 &&
            clip->m_boneIds && clip->m_boneIdToIndex && clip->m_compressed.boneData &&
            clip->m_compressed.boneCount==clip->m_boneCount && clip->m_compressed.frameCount>1;
    }
    static bool sample(const Bundle& bundle,float time,unsigned mask,float weight,Layer& out) {
        using namespace hfe::geom::body;
        if (!valid(&bundle) || !(weight>0 && weight<=1)) return false;
        auto& clip=*bundle.getAnimation(0);
        if (!(time>=0 && time<clip.length)) return false;
#if defined(BF2_ANIM_STRIDE_JOBS) && BF2_ANIM_STRIDE_JOBS
        LocalFrameCache privateFrames;
#else
        static_assert(offsetof(BoneAnimation,m_frameB)-offsetof(BoneAnimation,m_lastTime)==12,
                      "Review serial decoder cache");
        struct Save {
            unsigned char* address;
            unsigned char bytes[16];
            ~Save() { std::memcpy(address,bytes,16); }
        } saved{reinterpret_cast<unsigned char*>(&clip)+offsetof(BoneAnimation,m_lastTime)};
        std::memcpy(saved.bytes,saved.address,16);
#endif
        Layer layer{};
        layer.weight=weight;
        layer.mask=mask;
        for (int i=14;i<=63 && i<=int(clip.m_maxBoneId);++i) if (group(i)&mask) {
            const unsigned id=clip.m_boneIdToIndex[i];
            if (id==0xffff) continue;
            if (id>=unsigned(clip.m_boneCount) || clip.m_boneIds[id]!=i) return false;
            hfe::Quat q{};
            hfe::Vec3 t{};
            clip.getValue(i,time,q,t,1.f);
            hfe::Mat4 local{};
            q.toMat(local);
            if (!layer.add(i,rotation(local))) return false;
        }
        if (!layer.count) return false;
        out=layer;
        return true;
    }
#if defined(BF2_ANIM_GESTURES) && BF2_ANIM_GESTURES && defined(BF2_ANIM_CATALOG) && BF2_ANIM_CATALOG
    // Restrict interception to the known simple radio layout. Re-resolve
    // against the live template each time; never keep a trigger or clip.
    static const std::string* names() {
        static const std::string known[]={"","affirmative","negative","thanks","sorry",
            "pointy_finger","point","comms","wave","headshake"};
        return known;
    }
    static const Bundle* gesture(IAnimationSystem* system,unsigned code,unsigned choice,
                                 float* fadeIn=nullptr) {
        const auto* rig=dynamic_cast<const AnimationSystem*>(system);
        if (!code || code>9 || !rig || rig->m_locked || rig->m_playing || !rig->m_template ||
            !rig->m_template->getTriggerManager()) return nullptr;
        auto* t=rig->m_template->getTriggerManager()->getTriggerByName(names()[code],false);
        if (!t || typeid(*t)!=typeid(Trigger)) return nullptr;
        // A mod may put the attack on the root, above its random choice.
        const float triggerFade=t->fadeInTime;
        if (!(triggerFade>=0 && triggerFade<15)) return nullptr;
        if (t->m_children.size()==1 && t->m_bundles.empty()) {
            t=t->m_children.front();
            if (!t || typeid(*t)!=typeid(RandomTrigger)) return nullptr;
        }
        if (!t->m_children.empty() || t->m_bundles.empty() || t->m_bundles.size()>2 ||
            (typeid(*t)==typeid(Trigger) && t->m_bundles.size()!=1)) return nullptr;
        const auto* b=t->m_bundles[choice%t->m_bundles.size()];
        if (!valid(b) || b->isLooping || !b->m_events.empty() ||
            std::fabs(b->length-b->getAnimation(0)->length)>.001f) return nullptr;
        const auto* clip=b->getAnimation(0);
        for (int i=0;i<clip->m_boneCount;++i) {
            const unsigned id=clip->m_boneIds[i];
            if (id>clip->m_maxBoneId || clip->m_boneIdToIndex[id]!=i ||
                !(id>=11 && id<=30 || id>=45 && id<=47 || id>=72 && id<=74)) return nullptr;
        }
        if (fadeIn) *fadeIn=triggerFade;
        return b;
    }
#endif
    static equipment::EquipmentState equipmentPose(IAnimationSystem* system) {
        equipment::EquipmentState result{};
        const auto& table=actions::catalog();
        if (!system || !table.signalCount) return result;
        const auto* rig=dynamic_cast<const AnimationSystem*>(system);
        if (!rig || rig->m_players.size()>64) return result;
        for (auto it=rig->m_players.rbegin();it!=rig->m_players.rend();++it) {
            const auto* p=*it;
            if (!p || !p->m_bundle || !p->m_isPlaying || p->m_isPostTrigger) continue;
            const auto* b=table.find(p->m_bundle);
            if (!b) continue;
            for (unsigned i=0;i<table.signalCount;i++) {
                const auto& signal=table.signals[i];
                if (!feet::same(signal.name,b->name)) continue;
                const float duration=p->m_bundle->length;
                result.observe(signal.phase,p->m_speed<0?duration-p->m_time:p->m_time,
                               duration,signal.supported);
                return result;
            }
        }
        return result;
    }
    static bool route(IAnimationSystem* system,actions::Context context,Layer& out) {
        auto& table=actions::catalog();
        if (!table.size || !system) return false;
        const auto* rig=dynamic_cast<const AnimationSystem*>(system);
        if (!rig || rig->m_players.size()>64) return false;
        for (auto it=rig->m_players.rbegin();it!=rig->m_players.rend();++it) {
            const auto* p=*it;
            if (!p || !p->m_bundle || p->m_isPostTrigger || p->m_isMovement || !p->m_isPlaying) continue;
            const auto* from=table.find(p->m_bundle);
            if (!from) continue;
            const auto* rule=table.resolve(from->name,context);
            if (!rule) continue;
            const auto* to=static_cast<const Bundle*>(table.target(*from,*rule));
            if (!valid(to) || !valid(p->m_bundle) || p->m_bundle->isLooping!=to->isLooping ||
                std::fabs(to->length-p->m_bundle->length)>.001f ||
                std::fabs(to->getAnimation(0)->length-to->length)>.001f) return false;
            return sample(*to,p->m_time,rule->mask,p->getSlerpFactor(),out);
        }
        return false;
    }
};
}}
