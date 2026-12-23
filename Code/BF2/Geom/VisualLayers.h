#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Player-independent,
// sparse, parent-relative rotations on the validated display rig.
#include "ProneDisplay.h"
namespace dice { namespace hfe { namespace geom { namespace body {
enum Mask : unsigned { Legs=1, Chest=2, Head=4, Support=8, Firing=16, Weapon=32 };
inline unsigned group(int i) {
    return i<1 || i>=80?0:i<11?Legs:i<14?Chest:i<30?Support:i<45?Firing:
        i<64?Head:i<72?Weapon:0;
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
struct Layer {
    struct Track { Q local; unsigned id; };
    Track tracks[32];
    unsigned count, mask;
    float weight;
    bool add(int id,Q q) {
        if (count>=32 || !(mask&group(id)) || (count && tracks[count-1].id>=unsigned(id)) ||
            !(std::fabs(scalar(q,q)-1)<.01f)) return false;
        tracks[count++]={q,unsigned(id)};
        return true;
    }
};
// Preserve the current local joint offset and every absent channel. A
// child without a track still follows its corrected parent exactly once.
inline bool apply(Mat4* pose,const Layer& l) {
    if (!pose || !(l.weight>0 && l.weight<=1) || !l.count || l.count>32) return false;
    Mat4 adjusted[80];
    bool dirty[80]{};
    unsigned cursor=0;
    for (int i=1;i<80;i++) {
        const int p=parent(i);
        const bool track=cursor<l.count && l.tracks[cursor].id==unsigned(i);
        if (!track && !dirty[p]) continue;
        Mat4& dst=adjusted[i];
        const Mat4& base=dirty[p]?adjusted[p]:pose[p];
        dst=dirty[p]?carry(pose[i],pose[p],base):pose[i];
        if (track) {
            const Q target=l.tracks[cursor++].local;
            if (!(group(i)&l.mask) || !(std::fabs(scalar(target,target)-1)<.01f)) return false;
            Mat4 local{};
            for (int j=0;j<12;j+=4) putRow(local,j,localOf(pose[p],axisOf(pose[i],j)));
            const Q original=rotation(local);
            if (!(std::fabs(scalar(original,original)-1)<.01f)) return false;
            axes(local,blend(original,target,l.weight));
            for (int j=0;j<12;j+=4) putRow(dst,j,toParent(base,axisOf(local,j)));
        }
        dirty[i]=true;
    }
    if (cursor!=l.count) return false;
    for (int i=1;i<80;++i) if (dirty[i]) pose[i]=adjusted[i];
    return true;
}
}}}}
