#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Local presentation only.
// Both native armatures and the item's constraint targets stay read-only.
#include "ShoulderPose.h"
#include "VisualLayers.h"
#include <cstdlib>
#include <cstring>

namespace dice { namespace hfe { namespace unified {
using namespace geom::body;
using namespace ground;

inline bool requested() {
    static const char* const flag=std::getenv("BF2_ANIM_UNIFIED");
    static const bool on=flag && !std::strcmp(flag,"1");
    return on;
}
inline int armParent(int i) {
    return i<8 ? i-1 : (i%4==0 ? 7 : i-1);
}
template<class Bone>
inline bool matches(const Bone* arms,int na,const Bone* body,int nb) {
    if (!shoulders1p::compatible(arms,na,body,nb) || !accepts(body,nb)) return false;
    for (int i=8;i<28;++i)
        if (arms[i].m_parentIndex!=armParent(i) ||
            arms[i+26].m_parentIndex!=armParent(i)+26) return false;
    return true;
}
inline bool rigid(const Mat4& m) {
    const V x=axisOf(m,0),y=axisOf(m,4),z=axisOf(m,8);
    return std::fabs(dot(x,x)-1)<.015f && std::fabs(dot(y,y)-1)<.015f &&
           std::fabs(dot(z,z)-1)<.015f && std::fabs(dot(cross(x,y),z)-1)<.015f &&
           length(pos(m))<8;
}
// In the authored 1P bind the elbow is already bent. Align the actual
// segment directions first, keeping the roll of the receiving joint.
// The two wrists do not have the same number of parent rotations.
inline bool alignDirections(Mat4& dst,V from,V to) {
    const float c=dot(from,to);
    if (!(c>-.999f)) return false;
    const V sine=cross(from,to);
    for (int j=0;j<12;j+=4)
        putRow(dst,j,shoulders1p::rotate(axisOf(dst,j),sine,1/(1+c)));
    return true;
}
inline bool alignSegment(Mat4& dst,V from,V to) {
    const float a=length(from),b=length(to);
    if (!(a>.003f && a<.55f && b>.003f && b<.55f)) return false;
    return alignDirections(dst,mul(from,1/a),mul(to,1/b));
}
// The authored thumbs sit on opposite local X axes. Build a common
// palm basis from the knuckles instead of copying a bind-pose wrist roll.
inline bool palm(const Mat4* rig,int wrist,int index,int ring,Mat4& frame) {
    V side=sub(pos(rig[index]),pos(rig[ring]));
    V ahead=sub(mul(add(pos(rig[index]),pos(rig[ring])),.5f),pos(rig[wrist]));
    const float span=length(side);
    if (!(span>.012f && span<.15f)) return false;
    side=mul(side,1/span);
    ahead=sub(ahead,mul(side,dot(ahead,side)));
    const float reach=length(ahead);
    if (!(reach>.025f && reach<.24f)) return false;
    ahead=mul(ahead,1/reach);
    frame=rig[wrist];
    putRow(frame,0,side); putRow(frame,4,ahead); putRow(frame,8,cross(side,ahead));
    return true;
}
// Only a complete support chain may detach the hand. A head-only
// gesture, an unknown layout or a non-rigid transform leaves the grip.
struct SupportPose {
    Mat4 bones[26];
    bool solve(const Mat4* live,const Mat4* ref,const Mat4* body,const Layer& action) {
        if (!live || !ref || !body || action.mask!=geom::body::Support || action.count<7 ||
            action.count>16 || !(action.weight>0 && action.weight<=1) ||
            !rigid(ref[0]) || !rigid(live[0])) return false;
        for (unsigned i=0;i<7;++i) if (action.tracks[i].id!=14+i) return false;
        Mat4 posed[80];
        for (int i=13;i<=29;++i) {
            if (!rigid(body[i])) return false;
            posed[i]=body[i];
        }
        Layer full=action;
        full.weight=1;
        if (!apply(posed,full)) return false;
        Mat4 hand{},base{},target{};
        if (!palm(ref,7,12,16,hand) || !palm(body,20,24,21,base) ||
            !palm(posed,20,24,21,target)) return false;
        const float w=action.weight;
        for (int i=2;i<=27;++i) {
            if (!rigid(live[i]) || !rigid(ref[i])) return false;
            const int p=armParent(i);
            Mat4& out=bones[i-2];
            out=i==2?live[i]:carry(live[i],live[p],bones[p-2]);
            if (i<=7) {
                const int src=i==7?20:i+12;
                Mat4 bind=ref[i];
                if (i<7 && !alignSegment(bind,sub(pos(ref[i+1]),pos(ref[i])),
                                              sub(pos(body[src+1]),pos(body[src])))) return false;
                const Mat4 world=i==7?carry(ref[i],hand,target):carry(bind,body[src],posed[src]);
                const Mat4 view=carry(world,ref[0],live[0]);
                axes(out,blend(rotation(live[i]),rotation(view),w));
            } else if (i%4!=3 && full.count==16) {
                // Three low-detail fingers drive five, keeping all 1P
                // offsets and end sites. Retain the twist of the receiver.
                const int src=(i<12?27:i<16?24:21)+i%4;
                Mat4 finger=carry(ref[i],hand,base);
                if (!alignDirections(finger,axisOf(finger,4),axisOf(body[src],4))) return false;
                const Mat4 world=carry(finger,body[src],posed[src]);
                const Mat4 view=carry(world,ref[0],live[0]);
                axes(out,blend(rotation(live[i]),rotation(view),w));
            }
            if (!rigid(out)) return false;
        }
        return true;
    }
};
// Fill the hidden body chains with the final hand anchors for this
// frame. Keep the 3P roll offsets, including the zero-length left wrist.
// No second set of arms is submitted and no game socket is reassigned.
inline bool join(Mat4* body,const Mat4* live,const Mat4* ref,const SupportPose* gesture) {
    if (!body || !live || !ref || body==live || body==ref) return false;
    const int arm[]={2,3,4,5,6,7,7,16,17,18,12,13,14,8,9,10,
                     28,29,30,31,32,33,42,43,44,38,39,40,34,35,36};
    for (int id:arm)
        if (!rigid(live[id]) || !rigid(ref[id])) return false;
    const Mat4 mount=body[34];
    for (int i=14;i<=44;++i) {
        const int id=arm[i-14];
        const Mat4& anchor=gesture && i<30?gesture->bones[id-2]:live[id];
        body[i]=carry(body[i],ref[id],anchor);
        put(body[i],pos(anchor));
    }
    for (int i=64;i<=71;++i) body[i]=carry(body[i],mount,body[34]);
    return true;
}
}}}
