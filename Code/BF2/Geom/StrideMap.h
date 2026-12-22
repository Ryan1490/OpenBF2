#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#9 and #11.
// Discover movement roles by structure and authored speeds. No filename,
// language, bundle label or bit chosen by a particular mod is required.
#include "StrideCycle.h"

namespace locomotion { namespace stride {
struct Candidate {
    const void* trigger=nullptr;
    const void* bundle=nullptr;
    float normal=0, minimum=0, maximum=0;
    bool forward=false;
};
struct Roles {
    Candidate gait[3]{};
    unsigned count=0;
    bool ambiguous=false;
    void consider(Candidate c) {
        if (!c.trigger || !c.bundle || !(c.normal>.1f && c.normal<30 &&
            c.minimum>=0 && c.minimum<=c.normal && c.maximum>=c.normal)) return;
        for (auto& g:gait) {
            if (g.trigger==c.trigger) return;
            if (g.bundle==c.bundle) { ambiguous=true; return; }
        }
        if (c.forward) {
            if (gait[2].trigger) ambiguous=true;
            gait[2]=c;
        } else {
            if (count==2) { ambiguous=true; return; }
            if (count && c.normal<gait[0].normal) {
                gait[1]=gait[0]; gait[0]=c;
            } else gait[count]=c;
            ++count;
        }
    }
    bool resolve(const void* active,float speed,float x,float z,Mix& out) const {
        if (ambiguous || count!=2 || !active || !(gait[0].normal<gait[1].normal)) return false;
        const bool sprint=gait[2].trigger && gait[2].normal>gait[1].normal &&
                           gait[2].minimum>=gait[1].normal;
        if (active!=gait[0].trigger && active!=gait[1].trigger &&
            !(sprint && active==gait[2].trigger)) return false;
        if (!sprint && speed>gait[1].normal) speed=gait[1].normal;
        return select({gait[0].normal,gait[1].normal,sprint?gait[2].normal:.5f*(30.f+gait[1].normal)},
                      speed,x,z,out);
    }
};

// Bounded search, including malformed cyclic graphs. Only the standing
// child of a pose selector participates. Conditional actions stay native.
template<class Node,class Describe>
bool collect(const Node* node,Roles& roles,Describe describe,unsigned& budget,unsigned depth=0) {
    if (!node || !budget || depth>10) return false;
    --budget;
    const int kind=node->getType();
    if (kind==Node::TRIGGERTYPE_MOVEMENT) roles.consider(describe(node));
    else if (kind==Node::TRIGGERTYPE_POSE) {
        const auto& children=node->getChildren();
        return !children.empty() && collect(children[0],roles,describe,budget,depth+1);
    } else if (kind==Node::TRIGGERTYPE_BASE) {
        for (auto* child:node->getChildren())
            if (!collect(child,roles,describe,budget,depth+1)) return false;
    }
    return true;
}
}}
