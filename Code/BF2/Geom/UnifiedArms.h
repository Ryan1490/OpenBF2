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
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Project a support
    // gesture into the lower left of the weapon view. Keep the animated
    // wrist orientation and finger offsets, even for a folded signal.
    void frameInView(const Mat4& eye,float weight) {
        if (!(weight>0 && weight<=1) || !rigid(eye)) return;
        const V pivot=pos(bones[1]),elbow=pos(bones[3]),wrist=pos(bones[5]);
        const V camera=localOf(eye,sub(wrist,pos(eye)));
        if (!(camera.z>-.18f && camera.z<1.4f)) return;
        const V upper=sub(elbow,pivot),lower=sub(wrist,elbow);
        const float a=length(upper),b=length(lower);
        if (!(a>.05f && a<.55f && b>.05f && b<.55f)) return;
        // A foreshortened arm cannot be reframed by shoulder swing alone.
        // Bound in camera space, with some travel beyond the soft edges.
        // Keep a folded hand at a comfortable depth. The wrist alone
        // does not bound the extent of an outstretched index finger.
        const float nearZ=.86f*(a+b);
        const float z=camera.z<nearZ ? nearZ+.10f*(camera.z-nearZ) : camera.z;
        const auto band=[](float v,float lo,float hi) {
            if (v>=lo && v<=hi) return v;
            const float edge=v<lo?lo:hi;
            const float d=v-edge;
            return edge+d*.025f/(.14f+std::fabs(d));
        };
        float x=band(camera.x,-.48f*z,-.32f*z);
        for (int i=10;i<=13;i+=3) {
            const V offset=localOf(eye,sub(pos(bones[i]),wrist));
            const float size2=dot(offset,offset);
            if (!(size2>.0004f && size2<.0625f)) continue;
            // Each endpoint must be left of the same view-space plane.
            // Their intervening segment then also clears the sight.
            const float edge=-.165f*(z+offset.z)-offset.x;
            if (edge<x) x=edge;
        }
        // Keep the wrist in view even if a mod uses a long finger chain.
        if (x<-.70f*z) x=-.70f*z;
        const float y=band(camera.y,-.23f*z,.045f*z);
        const V shift=add(add(mul(axisOf(eye,0),x-camera.x),mul(axisOf(eye,4),y-camera.y)),
                          mul(axisOf(eye,8),z-camera.z));
        const float correction=length(shift);
        if (!(correction>1.e-6f && correction<1.5f)) return;
        const V goal=add(sub(wrist,pivot),mul(shift,weight));
        const float d=length(goal);
        if (!(d>.01f)) return;
        const V axis=mul(goal,1/d);
        const float nearest=std::fabs(a-b)+.0001f;
        const float reach=d<nearest?nearest:(d>a+b?a+b:d);
        const V hand=add(pivot,mul(axis,reach));
        // Keep the bend on the authored side of the arm. Turn its plane
        // with the new reach direction, avoiding a flip on a fast sweep.
        const V source=sub(wrist,pivot);
        const float span=length(source);
        if (!(span>.01f)) return;
        const V oldAxis=mul(source,1/span);
        const float cosine=dot(oldAxis,axis);
        if (!(cosine>-.999f)) return;
        V pole=shoulders1p::rotate(upper,cross(oldAxis,axis),1/(1+cosine));
        pole=sub(pole,mul(axis,dot(pole,axis)));
        float side=length(pole);
        if (side<.001f) {
            const V down=mul(axisOf(eye,4),-1.f);
            pole=sub(down,mul(axis,dot(down,axis)));
            side=length(pole);
        }
        if (!(side>.0001f)) return;
        const float along=(a*a-b*b+reach*reach)/(2*reach);
        const float h2=a*a-along*along;
        const V bend=add(mul(axis,along),mul(pole,std::sqrt(h2>0?h2:0.f)/side));
        const V joint=add(pivot,bend);
        const V u=mul(upper,1/a),v=mul(lower,1/b);
        const V u1=mul(bend,1/a),v1=mul(sub(hand,joint),1/b);
        if (!(dot(u,u1)>-.999f && dot(v,v1)>-.999f)) return;
        const auto movePair=[&](int first,V from,V to,V oldRoot,V root) {
            const V sine=cross(from,to);
            const float k=1/(1+dot(from,to));
            for (int i=first;i<first+2;++i) {
                Mat4& m=bones[i];
                put(m,add(root,shoulders1p::rotate(sub(pos(m),oldRoot),sine,k)));
                for(int j=0;j<12;j+=4)
                    putRow(m,j,shoulders1p::rotate(axisOf(m,j),sine,k));
            }
        };
        movePair(1,u,u1,pivot,pivot);
        movePair(3,v,v1,elbow,joint);
        const V translation=sub(hand,wrist);
        for (int i=5;i<26;++i) put(bones[i],add(pos(bones[i]),translation));
    }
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
inline int armSlot(int bodyBone) {
    static constexpr int arm[]={2,3,4,5,6,7,7,16,17,18,12,13,14,8,9,10,
                     28,29,30,31,32,33,42,43,44,38,39,40,34,35,36};
    return arm[bodyBone-14];
}
// Fill the hidden body chains with the final hand anchors for this
// frame. Keep the 3P roll offsets, including the zero-length left wrist.
// No second set of arms is submitted and no game socket is reassigned.
inline bool join(Mat4* body,const Mat4* live,const Mat4* ref,const SupportPose* gesture) {
    if (!body || !live || !ref || body==live || body==ref) return false;
    // [CHOSEN, not recovered] A late failure (including a weapon attachment)
    // must leave the entire hybrid palette intact. This scratch is private
    // to the local player, never allocated for remote soldiers.
    Mat4 joined[31], attachments[8];
    for (int i=14;i<=44;++i) {
        const int id=armSlot(i);
        const Mat4& anchor=gesture && i<30?gesture->bones[id-2]:live[id];
        if (!rigid(body[i]) || !rigid(ref[id]) || !rigid(anchor)) return false;
        Mat4& out=joined[i-14];
        out=carry(body[i],ref[id],anchor);
        put(out,pos(anchor));
        if (!rigid(out)) return false;
    }
    for (int i=64;i<=71;++i) {
        if (!rigid(body[i])) return false;
        attachments[i-64]=carry(body[i],body[34],joined[34-14]);
        if (!rigid(attachments[i-64])) return false;
    }
    std::memcpy(body+14,joined,sizeof(joined));
    std::memcpy(body+64,attachments,sizeof(attachments));
    return true;
}
}}}
