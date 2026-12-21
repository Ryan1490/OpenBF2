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
// Fit heel and toe only on a continuous surface. A riser must never
// become an artificial slope connecting two horizontal treads.
inline Contact sole(Contact heel,Contact mid,Contact toe,V axis) {
    auto c=selectSupport(heel,mid,toe);
    if (!usable(c) || !usable(heel) || !usable(mid) || !usable(toe)) return c;
    const float grade=(toe.height-heel.height)/.205f;
    const auto agrees=[&](Contact p) {
        return std::fabs(p.x*axis.x+p.z*axis.z+grade*p.y)<.085f;
    };
    if (!agrees(heel) || !agrees(toe) || !agrees(mid) ||
        std::fabs(heel.height+.100f*grade-mid.height)>.014f) return c;
    V n={mid.x,mid.y,mid.z};
    n=sub(n,mul(axis,dot(n,axis)+grade*mid.y));
    const float len=length(n);
    if (!(len>.5f)) return c;
    n=mul(n,1.f/len);
    return {heel.height+.065f*grade,n.x,n.y,n.z};
}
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
inline bool solve(Mat4* pose,int index,Contact contact,V offset={},float twist=0,float lowered=0) {
    // The limit describes the original surface, not the additional knee
    // flexion needed after lowering the pelvis.
    if (!(std::fabs(contact.height-lowered)<=.24001f && contact.height<=.32f &&
          contact.y>=.70f && contact.y<=1.01f))
        return false;
    if (std::fabs(contact.height)<.0005f && std::fabs(contact.x)+std::fabs(contact.z)<.02f &&
        dot(offset,offset)<1.e-9f && std::fabs(twist)<.0001f)
        return false;
    Mat4* leg=pose+index;
    const V hip=pos(leg[0]), knee=pos(leg[1]), foot=pos(leg[3]);
    const V upper=sub(knee,hip), lower=sub(foot,knee);
    const float a=length(upper), b=length(lower);
    if (!(a>.20f && a<.65f && b>.20f && b<.65f)) return false;
    V goal=add(foot,{offset.x,contact.height,offset.z});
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
    Rotation yaw;
    if (!yaw.set({0,0,1},{std::sin(twist),0,std::cos(twist)})) return false;
    yaw.orient(leg[3]); yaw.orient(leg[4]);
    ankle.orient(leg[3]); ankle.orient(leg[4]);
    put(leg[3],goal); put(leg[4],add(goal,ankle.apply(yaw.apply(sub(pos(leg[4]),foot)))));
    return true;
}
inline float requiredDrop(const Mat4* leg,Contact c,V offset={}) {
    if (!usable(c)) return 0;
    const V hip=pos(leg[0]), knee=pos(leg[1]), foot=pos(leg[3]);
    const V d=sub(sub(hip,foot),offset);
    const float reach=length(sub(hip,knee))+length(sub(knee,foot))-.002f;
    const float vertical=reach*reach-d.x*d.x-d.z*d.z;
    if (!(vertical>0)) return 0;
    const float drop=d.y-c.height-std::sqrt(vertical);
    return drop>0 ? (drop>.16f ? .16f : drop) : 0;
}
// Lower only as far as the limiting leg needs. Keep both target soles at
// their original targets, attenuate the drop towards the untouched torso.
inline unsigned place(Mat4* pose,Contact left,Contact right,float& drop,
                      V aOffset={},V bOffset={},float aYaw=0,float bYaw=0,
                      float previous=0,float blend=1) {
    drop=0;
    if (usable(left) && usable(right)) {
        const float l=requiredDrop(pose+1,left,aOffset), r=requiredDrop(pose+6,right,bOffset);
        drop=l>r ? l : r;
        // Never delay the minimum drop required to keep the stance leg
        // in reach. Damp the return as the knee bends again.
        if (previous>drop) drop=previous+(drop-previous)*blend;
        const float maxFlex=.32f-(left.height>right.height?left.height:right.height);
        if (drop>maxFlex) drop=maxFlex;
    }
    if (drop>.0005f) {
        Mat4 trial[13];
        for (int i=0;i<13;++i) {
            trial[i]=pose[i];
            trial[i].m[13]-=drop*(i==11?.60f:i==12?.25f:1.f);
        }
        Contact l=left,r=right;
        l.height+=drop; r.height+=drop;
        const auto placeLeg=[&](int index,Contact target) {
            const auto o=index==1?aOffset:bOffset;
            const float twist=index==1?aYaw:bYaw;
            if (dot(o,o)<1.e-9f && std::fabs(twist)<.0001f &&
                std::fabs(target.height)<.0005f && std::fabs(target.x)+std::fabs(target.z)<.02f)
                return true; // the pelvis adjustment alone reaches this tread
            return solve(trial,index,target,o,twist,drop);
        };
        if (placeLeg(1,l) && placeLeg(6,r)) {
            for (int i=0;i<13;++i) pose[i]=trial[i];
            return 3;
        }
    }
    drop=0;
    const unsigned a=solve(pose,1,left,aOffset,aYaw);
    const unsigned b=solve(pose,6,right,bOffset,bYaw);
    return a+2*b;
}

// [CHOSEN, not recovered] #12. One state per visible palette, never in the
// simulation skeleton. An anchor is a world-space ankle and sole direction.
struct PlantState {
    V anchor[2]{}, normal[2]{}, origin{};
    float heading[2]{}, pelvis=0, phase=0, height[2]{}, settled=0, missing[2]{};
    bool locked[2]{},valid[2]{};
    int swing=-1;
    double time=0;
    unsigned apply(Mat4* pose,const Mat4& root,const Contact* feet,bool moving,
                   double now,float& drop) {
        const V p=pos(root);
        const float dt=float(now-time);
        const bool reset=!(dt>0 && dt<=.10f && dot(sub(p,origin),sub(p,origin))<.09f);
        if (reset) *this=PlantState{};
        origin=p; time=now;
        // A camera/stance switch initially supplies the outgoing pose.
        // Do not pin that pose to the first tread for the whole transition.
        settled=moving || reset?0.f:(settled<.15f?settled+dt:settled);
        const bool pin=!moving && settled>=.14f;
        const float smooth=reset?1.f:1.f-std::exp(-dt*24.f);
        const auto local=[&](V v) {
            return V{root.m[0]*v.x+root.m[2]*v.z,v.y,root.m[8]*v.x+root.m[10]*v.z};
        };
        const auto rotate=[&](V v) {
            return V{root.m[0]*v.x+root.m[8]*v.z,v.y,root.m[2]*v.x+root.m[10]*v.z};
        };
        V base[2]{},goal[2]{},delta[2]{};
        Contact targets[2]{};
        float yaw[2]{},twist[2]{},score[2]{};
        for (int i=0;i<2;++i) {
            const int k=4+5*i;
            base[i]=worldPoint(root,pos(pose[k]));
            const V axis=rotate(sub(pos(pose[k+1]),pos(pose[k])));
            yaw[i]=std::atan2(axis.x,axis.z);
            auto c=feet[i];
            // Bridge a short seam between treads only for the existing
            // stance foot. Never bridge flight, two misses or a new step.
            if (usable(c)) missing[i]=0;
            else if (pin && locked[i] && usable(feet[1-i]) &&
                     (missing[i]+=dt)<=.065f) {
                const V n=local(normal[i]);
                c={anchor[i].y-base[i].y,n.x,n.y,n.z};
            }
            if (!usable(c)) {
                valid[i]=locked[i]=false;
                if (swing==i) swing=-1;
                continue;
            }
            height[i]=valid[i]?height[i]+smooth*(c.height-height[i]):c.height;
            valid[i]=true;
            targets[i]=c;
            goal[i]=add(base[i],{0,c.height,0});
            if (!pin) {
                locked[i]=false; swing=-1;
                targets[i].height=height[i];
                continue;
            }
            if (!locked[i] && swing!=i) {
                anchor[i]=goal[i]; heading[i]=yaw[i]; locked[i]=true;
                normal[i]=rotate({c.x,c.y,c.z});
            }
            const V d=sub(anchor[i],base[i]);
            twist[i]=std::remainder(heading[i]-yaw[i],6.283185307f);
            score[i]=(d.x*d.x+d.z*d.z)/.0144f+twist[i]*twist[i]/.25f;
        }
        if (pin && swing<0 && locked[0] && locked[1]) {
            const int step=score[1]>score[0]?1:0;
            if (score[step]>1) { swing=step; locked[step]=false; phase=0; }
        }
        if (swing>=0) {
            phase+=dt*8.f;
            if (phase>=1) {
                anchor[swing]=goal[swing]; heading[swing]=yaw[swing];
                const auto c=feet[swing];
                normal[swing]=rotate({c.x,c.y,c.z});
                locked[swing]=true; twist[swing]=0; swing=-1;
            }
        }
        for (int i=0;i<2 && pin;++i) {
            if (!valid[i]) continue;
            auto& c=targets[i];
            const float t=swing==i?phase*phase*(3-2*phase):0;
            const V from=local(sub(anchor[i],base[i]));
            delta[i]=mul({from.x,0,from.z},1-t);
            twist[i]*=1-t;
            const float h=from.y+(c.height-from.y)*t+.12f*t*(1-t);
            // Release before a discontinuity can twist or stretch a leg.
            if (dot(delta[i],delta[i])>.0625f || std::fabs(twist[i])>.94f ||
                !(std::fabs(h)<=.24f)) {
                locked[i]=false; if (swing==i) swing=-1;
                delta[i]={}; twist[i]=0; continue;
            }
            const auto n=add(mul(local(normal[i]),1-t),mul({c.x,c.y,c.z},t));
            const float len=length(n);
            if (len>.5f) c={h,n.x/len,n.y/len,n.z/len};
        }
        // A missing second surface must not cancel the pelvis correction
        // required by the stance leg. Preserve the free ankle's authored
        // height without planting it or fabricating a world-space anchor.
        if (pin) for (int i=0;i<2;++i)
            if (locked[i] && !valid[1-i]) targets[1-i]={0,0,1,0};
        const unsigned mask=place(pose,targets[0],targets[1],drop,delta[0],delta[1],
                                  twist[0],twist[1],pelvis,smooth);
        pelvis=drop;
        return mask;
    }
};
}}}
