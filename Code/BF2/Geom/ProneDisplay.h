#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. The native get-up can
// expose an upright pose while its reversed prone clip fades in. Retain
// the last visible support and chest only, never restart a player.
#include "StrideBlend.h"
namespace dice { namespace hfe { namespace geom { namespace body {
constexpr unsigned compatible = 1u<<30;
// Topology, not a mod, weapon, team or mesh name. Extra chains are not
// guessed. Keep the unmodified palette when any attachment is ambiguous.
inline int parent(int i) {
    if (!i) return -1;
    if (i==6 || i==11 || i>=75) return 0;
    if (i==30 || i==45 || i==72) return 13;
    if (i==24 || i==27) return 20;
    if (i==39 || i==42) return 35;
    if (i>=49 && i<=51) return 48;
    if (i>=52 && i<=63) return 47;
    if (i>=64 && i<=71) return 34;
    if (i==73 || i==74) return 12;
    return i-1;
}
template<class Bone> inline bool accepts(const Bone* bones,int count) {
    if (!bones || count!=80) return false;
    for (int i=0;i<80;++i) if (bones[i].m_parentIndex!=parent(i)) return false;
    return true;
}
using ground::V;
using locomotion::stride::detail::axisOf;
using locomotion::stride::detail::toParent;
using locomotion::stride::detail::localOf;
inline void putRow(Mat4& dst,int row,V v) {
    dst.m[row]=v.x; dst.m[row+1]=v.y; dst.m[row+2]=v.z;
}
// Move an entire subtree with its parent. In particular the hands remain
// live relative to the weapon while the soldier is reloading.
inline Mat4 carry(const Mat4& bone,const Mat4& oldBase,const Mat4& newBase) {
    Mat4 dst=bone;
    for (int j=0;j<12;j+=4)
        putRow(dst,j,toParent(newBase,localOf(oldBase,axisOf(bone,j))));
    ground::put(dst,ground::add(ground::pos(newBase),toParent(newBase,
        localOf(oldBase,ground::sub(ground::pos(bone),ground::pos(oldBase))))));
    return dst;
}
struct Q { float x,y,z,w; };
inline float scalar(Q a,Q b) { return a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w; }
inline Q blend(Q a,Q b,float t) {
    const float s=scalar(a,b)<0?-t:t;
    const float u=1-t;
    const Q q={a.x*u+b.x*s,a.y*u+b.y*s,a.z*u+b.z*s,a.w*u+b.w*s};
    const float k=1.f/std::sqrt(scalar(q,q));
    return {q.x*k,q.y*k,q.z*k,q.w*k};
}
inline Q rotation(const Mat4& m) {
    const auto& a=m.m;
    const float trace=a[0]+a[5]+a[10];
    if (trace>0) {
        const float k=2*std::sqrt(1+trace);
        return {(a[9]-a[6])/k,(a[2]-a[8])/k,(a[4]-a[1])/k,k*.25f};
    }
    int i=a[5]>a[0]?1:0;
    if (a[10]>a[i*5]) i=2;
    const int j=(i+1)%3,k=(i+2)%3;
    const float s=2*std::sqrt(1+a[5*i]-a[5*j]-a[5*k]);
    float v[3];
    v[i]=s*.25f;
    v[j]=(a[4*i+j]+a[4*j+i])/s;
    v[k]=(a[4*i+k]+a[4*k+i])/s;
    return {v[0],v[1],v[2],(a[4*k+j]-a[4*j+k])/s};
}
inline void axes(Mat4& dst,Q q) {
    const float x=q.x,y=q.y,z=q.z,w=q.w;
    putRow(dst,0,{1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)});
    putRow(dst,4,{2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)});
    putRow(dst,8,{2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)});
}
struct Rise {
    Mat4 prone[14];
    double time, start;
    unsigned last, pose;
    bool valid, rising;
    bool step(const Mat4* src,const Mat4* lower,unsigned flags,unsigned frame,double now,
              Mat4* out) {
        const unsigned p=flags&3;
        if (!(flags&compatible) || p>2 || !src || !out) { valid=rising=false; return false; }
        if (!valid || frame-last>1 || !(now>=time && now-time<.125)) rising=false;
        else if (p!=2 && pose==2) { rising=true; start=now; }
        time=now; last=frame; pose=p; valid=true;
        if (p==2) {
            rising=false;
            for (int i=0;i<14;++i) prone[i]=i<13 && lower?lower[i]:src[i];
            return false;
        }
        // Only bridge the onset. The actual BF2 clip length, fade,
        // playback direction, events and any interruption remain intact.
        const float u=float((now-start)/.155);
        if (!rising || !(u>=0 && u<1)) { rising=false; return false; }
        const float w=1-u*u*(3-2*u);
        for (int i=0;i<14;++i) {
            Mat4& m=out[i];
            m=i<13 && lower?lower[i]:src[i];
            if (w==1) m=prone[i];
            else {
                const Q a=rotation(m),b=rotation(prone[i]);
                if (!(std::fabs(scalar(a,a)-1)<.01f && std::fabs(scalar(b,b)-1)<.01f)) {
                    rising=false;
                    return false;
                }
                axes(m,blend(a,b,w));
                const V d=ground::sub(ground::pos(prone[i]),ground::pos(m));
                ground::put(m,ground::add(ground::pos(m),ground::mul(d,w)));
            }
        }
        for (int i=14;i<80;++i) {
            const int root=i<73?13:i<75?12:0;
            out[i]=carry(src[i],src[root],out[root]);
        }
        return true;
    }
};
}}}}
