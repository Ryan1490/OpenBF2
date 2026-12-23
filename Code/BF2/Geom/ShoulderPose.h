#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Render copy in soldier space.
#include "GroundPose.h"
namespace dice { namespace hfe { namespace shoulders1p {
using namespace ground;

// Do not pair the wrists by ordinal. The left 3P chain has an extra
// joint, and each 1P hand has two more fingers than the 3P hand.
template<class Bone>
inline bool compatible(const Bone* arms,int na,const Bone* body,int nb) {
    if (!arms || !body || na!=70 || nb!=80) return false;
    if (arms[0].m_parentIndex!=-1 || arms[1].m_parentIndex!=-1 ||
        arms[2].m_parentIndex!=1 || arms[28].m_parentIndex!=1 ||
        body[14].m_parentIndex!=13 || body[30].m_parentIndex!=13) return false;
    for (int i=3;i<=7;++i)
        if (arms[i].m_parentIndex!=i-1 || arms[i+26].m_parentIndex!=i+25) return false;
    for (int i=15;i<=20;++i)
        if (body[i].m_parentIndex!=i-1) return false;
    for (int i=31;i<=35;++i)
        if (body[i].m_parentIndex!=i-1) return false;
    const int left=arms[7].m_nameId,right=arms[33].m_nameId;
    return left>=0 && right>=0 && left!=right &&
           left==body[20].m_nameId && right==body[35].m_nameId;
}
inline bool span(const Mat4* pose,V& axis) {
    if (!pose) return false;
    axis=sub(pos(pose[29]),pos(pose[3]));
    const float d=length(axis);
    if (!(d>.08f && d<1.2f)) return false;
    axis=mul(axis,1/d);
    return true;
}
inline V rotate(V v,V sine,float k) {
    const V first=cross(sine,v);
    return add(add(v,first),mul(cross(sine,first),k));
}
struct Follow {
    V swing{};
    const void* owner=nullptr;
    const void* rig=nullptr;
    const void* camera=nullptr;

    // The 1P solve already includes the arm constraints, camera and
    // weapon animation. Transfer only the change in shoulder direction
    // from the authored reference. Retain the 3P torso's own proportions.
    bool apply(Mat4* body,const Mat4* rest,const Mat4* live,const void* soldier,
               const void* eye,float weight,float dt,bool continuous) {
        V from{},to{};
        if (!body || body==live || body==rest || !soldier || !eye ||
            !(dt>0 && dt<=.125f && weight>0 && weight<=1) ||
            !span(rest,from) || !span(live,to) || !(dot(from,to)>-.5f)) {
            *this={}; return false;
        }
        if (!continuous || owner!=soldier || rig!=rest || camera!=eye) swing={};
        owner=soldier; rig=rest; camera=eye;
        const V axis=cross(from,to);
        const float n=length(axis);
        // Cap before filtering. The correction never exceeds 12 degrees,
        // even at a hard change of weapon or the limit of free look.
        const V goal=mul(axis,weight*(n>.20791169f ? .20791169f/n : 1.f));
        swing=add(swing,mul(sub(goal,swing),1-std::exp(-18.f*dt)));
        const float s2=dot(swing,swing);
        if (s2<1.e-12f) return true;
        const float k=1/(1+std::sqrt(1-s2));
        // 0, 12 and 13 are the hybrid clearance probes. Moving even
        // one of them can translate both feet during an idle turn.
        // Pivot at the chest itself. 73/74 belong to spine3, not torso.
        const V pivot=pos(body[13]);
        for (int i=13;i<=72;++i) {
            auto& m=body[i];
            for (int j=0;j<12;j+=4) {
                const V v=rotate({m.m[j],m.m[j+1],m.m[j+2]},swing,k);
                m.m[j]=v.x; m.m[j+1]=v.y; m.m[j+2]=v.z;
            }
            if (i!=13) put(m,add(pivot,rotate(sub(pos(m),pivot),swing,k)));
        }
        return true;
    }
};
}}}
