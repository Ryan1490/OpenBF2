#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Local display only.
#include "StrideMap.h"
#include "StrideDirection.h"

namespace locomotion { namespace bodystride {
namespace stride = locomotion::stride;

// PoseTrigger selects its children by posture. Do not follow conditional
// subtrees (jump, turn, swim, item, messages) or keep pointers across frames.
template<class Node>
const Node* stance(const Node* root,unsigned pose) {
    if (!root || pose>2 || root->getType()!=Node::TRIGGERTYPE_BASE ||
        root->getChildren().size()!=1) return nullptr;
    auto* choice=root->getChildren()[0];
    if (!choice || choice->getType()!=Node::TRIGGERTYPE_POSE ||
        choice->getChildren().size()<=pose) return nullptr;
    auto* group=choice->getChildren()[pose];
    return group && group->getType()==Node::TRIGGERTYPE_BASE &&
        !group->getChildren().empty() && group->getChildren().size()<=12 ? group : nullptr;
}

template<class Node,class Describe>
bool movements(const Node& group,unsigned pose,Describe describe,stride::Roles& roles) {
    for (auto* child:group.getChildren()) {
        if (!child) return false;
        if (child->getType()==Node::TRIGGERTYPE_MOVEMENT)
            roles.consider(describe(child));
    }
    return !roles.ambiguous && (pose ? roles.count==1 && !roles.gait[2].trigger :
        roles.count==2 && roles.gait[0].normal<roles.gait[1].normal);
}

// The 3P player may be asleep. Reuse its signed directional filter and
// gait thresholds without querying its clock, replaying events or ticking it.
struct Cycle {
    stride::Clock direction{};
    float speed=0;
    bool select(const stride::Roles& roles,unsigned pose,const void* owner,
                float velocity,float x,float z,float dt,stride::Plan& out) {
        const float norm=x*x+z*z;
        if (!owner || !(velocity>0 && velocity<30 && dt>=0 && dt<=.1f &&
            norm>.80f && norm<1.20f)) return false;
        const unsigned serial=direction.serial+1;
        const bool same=direction.continuous(owner,serial,dt);
        speed=same ? velocity+(speed-velocity)*std::exp(-dt/.045f) : velocity;
        stride::Mix blend{};
        if (!pose) {
            // The graph already owns start/stop hysteresis down to 12 cm/s.
            if (!roles.resolve(roles.gait[0].trigger,speed>.25f?speed:.251f,x,z,blend))
                return false;
        } else {
            blend.x=x*std::fabs(x)/norm;
            blend.z=z*std::fabs(z)/norm;
        }
        out=stride::plan(blend,direction,owner,serial,dt);
        direction.owner=owner;
        direction.serial=serial;
        return out.count>0 && out.count<=4;
    }
    bool advance(float& phase,float cyclesPerMetre,float dt) const {
        const float rate=speed*cyclesPerMetre;
        if (!(rate>0 && rate<=4 && dt>=0 && dt<=.1f)) return false;
        phase=stride::wrap(phase+rate*dt);
        return true;
    }
};
}}
