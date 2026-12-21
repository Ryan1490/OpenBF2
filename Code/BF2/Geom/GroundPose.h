#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Soldier-local display copy only.
#include "../Math/Mat4.h"
#include <cmath>
#include <initializer_list>
namespace dice { namespace hfe { namespace ground {
struct Contact { float height, x, y, z; };
inline bool usable(Contact c) {
    return c.y>=.70f && c.y<=1.01f && std::fabs(c.height)<=.24f &&
           std::isfinite(c.x) && std::isfinite(c.z);
}
// Vote on actual treads. Never average two separate steps into a ramp.
inline Contact selectSupport(Contact heel,Contact mid,Contact toe) {
    if (usable(mid)) {
        if (usable(heel) && usable(toe) && std::fabs(heel.height-toe.height)<.025f &&
            std::fabs(mid.height-heel.height)>.055f) return heel;
        return mid;
    }
    if (usable(heel) && usable(toe) && std::fabs(heel.height-toe.height)<.035f)
        return heel;
    return {};
}
struct V { float x,y,z; };
inline V add(V a,V b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline V sub(V a,V b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline V mul(V a,float k) { return {a.x*k,a.y*k,a.z*k}; }
inline float dot(V a,V b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline V cross(V a,V b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float length(V a) { return std::sqrt(dot(a,a)); }
inline V pos(const Mat4& m) { return {m.m[12],m.m[13],m.m[14]}; }
inline void put(Mat4& m,V p) { m.m[12]=p.x; m.m[13]=p.y; m.m[14]=p.z; }
inline V worldPoint(const Mat4& world,V p) {
    V out=pos(world);
    for (int i=0;i<3;++i) {
        const float* a=world.m+4*i;
        out=add(out,mul({a[0],a[1],a[2]},i==0?p.x:i==1?p.y:p.z));
    }
    return out;
}
inline Contact localContact(const Mat4& world,float surface,V normal) {
    // The on-foot root is levelled each tick. The native landing probe
    // and the 3P skeleton both use an origin 1 m below the soldier.
    const auto axis=[&](int i) {
        return dot(normal,{world.m[i],world.m[i+1],world.m[i+2]});
    };
    return {surface-(world.m[13]-1.f),axis(0),axis(4),axis(8)};
}
inline float supportWeight(float footY,float otherY,bool moving) {
    if (!moving) return 1;
    const float t=(footY-otherY-.025f)/.12f;
    return t<=0 ? 1.f : t>=1 ? 0.f : 1.f-t*t*(3-2*t);
}
inline Contact weighted(Contact c,float w) {
    if (!(c.y>=.70f && c.y<=1.01f && std::fabs(c.height)<=.24f && w>0)) return {};
    return {c.height*w,c.x*w,1.f+(c.y-1.f)*w,c.z*w};
}
struct Rotation {
    V axis;
    float factor;
    bool set(V a,V b) {
        const float na=length(a), nb=length(b);
        if (!(na>.001f && nb>.001f)) return false;
        a=mul(a,1/na); b=mul(b,1/nb);
        const float c=dot(a,b);
        if (!(c>.5f && c<1.001f)) return false;
        axis=cross(a,b); factor=1/(1+c);
        return true;
    }
    V apply(V p) const {
        const V v=cross(axis,p);
        return add(add(p,v),mul(cross(axis,v),factor));
    }
    void orient(Mat4& m) const {
        for (int i=0;i<12;i+=4) {
            const V v=apply({m.m[i],m.m[i+1],m.m[i+2]});
            m.m[i]=v.x; m.m[i+1]=v.y; m.m[i+2]=v.z;
        }
    }
};
// AIX chain: upper leg, knee, lower leg, foot, ball. Preserve the bend
// plane and move the intermediate lower-leg joint rigidly with the shin.
inline bool solve(Mat4* pose,int index,Contact contact) {
    if (!(std::fabs(contact.height)<=.24f && contact.y>=.70f && contact.y<=1.01f))
        return false;
    if (std::fabs(contact.height)<.004f && std::fabs(contact.x)+std::fabs(contact.z)<.02f)
        return false;
    Mat4* leg=pose+index;
    const V hip=pos(leg[0]), knee=pos(leg[1]), foot=pos(leg[3]);
    const V upper=sub(knee,hip), lower=sub(foot,knee);
    const float a=length(upper), b=length(lower);
    if (!(a>.20f && a<.65f && b>.20f && b<.65f)) return false;
    V goal=add(foot,{0,contact.height,0});
    const V reach=sub(goal,hip);
    float d=length(reach);
    if (!(d>std::fabs(a-b)+.02f && d<1.6f)) return false;
    const V dir=mul(reach,1/d);
    if (d>a+b-.001f) { d=a+b-.001f; goal=add(hip,mul(dir,d)); }
    const V old=sub(foot,hip);
    const float oldSq=dot(old,old);
    if (!(oldSq>.01f)) return false;
    V pole=sub(upper,mul(old,dot(upper,old)/oldSq));
    pole=sub(pole,mul(dir,dot(pole,dir)));
    const float n=length(pole);
    if (!(n>.001f)) return false;
    const float along=(a*a-b*b+d*d)/(2*d);
    const float h2=a*a-along*along;
    if (!(h2>=0)) return false;
    const V bend=add(add(hip,mul(dir,along)),mul(pole,std::sqrt(h2)/n));
    Rotation thigh,shin,ankle;
    if (!thigh.set(upper,sub(bend,hip)) || !shin.set(lower,sub(goal,bend)) ||
        !ankle.set({0,1,0},{contact.x,contact.y,contact.z})) return false;
    thigh.orient(leg[0]);
    shin.orient(leg[1]); shin.orient(leg[2]);
    put(leg[1],bend); put(leg[2],add(bend,shin.apply(sub(pos(leg[2]),knee))));
    ankle.orient(leg[3]); ankle.orient(leg[4]);
    put(leg[3],goal); put(leg[4],add(goal,ankle.apply(sub(pos(leg[4]),foot))));
    return true;
}
inline float requiredDrop(const Mat4* leg,Contact c) {
    if (!usable(c) || c.height>=0) return 0;
    const V hip=pos(leg[0]), knee=pos(leg[1]), foot=pos(leg[3]);
    const V d=sub(hip,foot);
    const float reach=length(sub(hip,knee))+length(sub(knee,foot))-.002f;
    const float vertical=reach*reach-d.x*d.x-d.z*d.z;
    if (!(vertical>0)) return 0;
    const float drop=d.y-c.height-std::sqrt(vertical);
    return drop>0 ? (drop>.12f ? .12f : drop) : 0;
}
// Lower only as far as the limiting leg needs. Keep both target soles at
// their original targets, attenuate the drop towards the untouched torso.
inline unsigned place(Mat4* pose,Contact left,Contact right,float& drop) {
    drop=0;
    if (usable(left) && usable(right)) {
        const float l=requiredDrop(pose+1,left), r=requiredDrop(pose+6,right);
        drop=l>r ? l : r;
        if (left.height+drop>.24f || right.height+drop>.24f) drop=0;
    }
    if (drop>.004f) {
        Mat4 trial[13];
        for (int i=0;i<13;++i) {
            trial[i]=pose[i];
            trial[i].m[13]-=drop*(i==11?.60f:i==12?.25f:1.f);
        }
        Contact l=left,r=right;
        l.height+=drop; r.height+=drop;
        const auto placeLeg=[&](int index,Contact target) {
            if (std::fabs(target.height)<.004f && std::fabs(target.x)+std::fabs(target.z)<.02f)
                return true; // the pelvis adjustment alone reaches this tread
            return solve(trial,index,target);
        };
        if (placeLeg(1,l) && placeLeg(6,r)) {
            for (int i=0;i<13;++i) pose[i]=trial[i];
            return 3;
        }
    }
    drop=0;
    const unsigned a=solve(pose,1,left);
    const unsigned b=solve(pose,6,right);
    return a+2*b;
}
}}}
