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
inline int supportIndex(Contact heel,Contact mid,Contact toe) {
    if (usable(mid)) {
        if (usable(heel) && usable(toe) && std::fabs(heel.height-toe.height)<.025f &&
            std::fabs(mid.height-heel.height)>.055f) return 0;
        return 1;
    }
    if (usable(heel) && usable(toe) && std::fabs(heel.height-toe.height)<.035f)
        return 0;
    return -1;
}
inline Contact selectSupport(Contact heel,Contact mid,Contact toe) {
    const int index=supportIndex(heel,mid,toe);
    return index==0 ? heel : index==1 ? mid : Contact{};
}
// A hole in the centre sample or a riser between the heel and midfoot
// warrants a ray at the ankle itself. A single isolated hit is not a step.
inline bool needsAnkle(Contact heel,Contact mid,Contact toe) {
    if (!usable(mid))
        return (usable(heel) || usable(toe)) && supportIndex(heel,mid,toe)<0;
    return usable(heel) && heel.y>.99f && mid.y>.99f &&
           std::fabs(heel.height-mid.height)>.055f;
}
inline bool confirmsAnkle(Contact ankle,Contact end) {
    return usable(ankle) && usable(end) && ankle.y>.99f && end.y>.99f &&
           std::fabs(ankle.height-end.height)<.015f;
}
struct V { float x,y,z; };
inline V add(V a,V b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline V sub(V a,V b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline V mul(V a,float k) { return {a.x*k,a.y*k,a.z*k}; }
inline float dot(V a,V b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline V cross(V a,V b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float length(V a) { return std::sqrt(dot(a,a)); }
// Predict in world space so a turn in place also sweeps the leading boot.
// The extra ray can request clearance, never declare a new foothold.
struct Predictor {
    V previous{};
    bool ready=false;
    bool advance(V foot,float dt,V& predicted) {
        V d=sub(foot,previous);
        d.y=0;
        const bool valid=ready && dt>.001f && dt<=.10f;
        previous=foot;
        ready=std::isfinite(dot(foot,foot));
        const float sq=dot(d,d);
        if (!valid || !ready || !(sq>.04f*dt*dt && sq<.09f)) return false;
        const float scale=.085f/dt;
        predicted=add(foot,mul(d,sq*scale*scale>.04f?.20f/std::sqrt(sq):scale));
        return true;
    }
};
inline float anticipation(Contact current,Contact next) {
    if (!usable(current) || !usable(next) || current.y<.90f || next.y<.90f) return 0;
    const float rise=next.height-current.height;
    if (!(rise>.045f && rise<=.24f)) return 0;
    return rise>.125f ? .075f : .6f*rise;
}
// Reject a one-sample switch at a riser, without averaging treads.
struct Tread {
    Contact current{};
    float candidate=0,age=0;
    bool waiting=false;
    unsigned readings=0;
    Contact filter(Contact c,float dt,bool fixed=true,bool paired=false) {
        const float diff=std::fabs(c.height-current.height);
        // A single simulation tick can disagree with the display by
        // ~8 mm. On a slope require the same impulse under both soles.
        // Bound the delay in samples too, including at high refresh rates.
        const bool pulse=fixed && (paired || (current.y>.999f && c.y>.999f)) &&
                         diff>=.008f && diff<=.025f;
        if (usable(c) && usable(current) && (pulse || diff>.045f)) {
            if (!waiting || std::fabs(c.height-candidate)>(pulse?.003f:.025f)) {
                waiting=true; candidate=c.height; age=0; readings=1;
                return current;
            }
            age+=dt;
            if (pulse ? (++readings<3 && age<.025f) : age<.018f) return current;
        }
        waiting=false;
        current=c;
        return c;
    }
};
inline float stepCurve(float t) {
    // Zero velocity and acceleration at both ends.
    const float q=t*t*t*(10.f+t*(6.f*t-15.f));
    return q>1.f?1.f:q;
}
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
inline Contact walkingTarget(Contact c,float clearance,float weight) {
    Contact target=weighted(c,weight);
    if (usable(target) && clearance>0) {
        target.height+=clearance*4*weight*(1-weight);
        if (target.height>.24f) target.height=.24f;
    }
    return target;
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
    // Validate every rotation before mutating the output chain.
    Rotation yaw;
    if (!yaw.set({0,0,1},{std::sin(twist),0,std::cos(twist)})) return false;
    thigh.orient(leg[0]);
    shin.orient(leg[1]); shin.orient(leg[2]);
    put(leg[1],bend); put(leg[2],add(bend,shin.apply(sub(pos(leg[2]),knee))));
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
                      float previous=0,float blend=1,V shift={}) {
    drop=0;
    // Move hips and spine toward the loaded leg. Subtract that same
    // displacement from both IK offsets to preserve the sole targets.
    const V leftGoal=sub(aOffset,shift), rightGoal=sub(bOffset,shift);
    if (usable(left) && usable(right)) {
        const float l=requiredDrop(pose+1,left,leftGoal), r=requiredDrop(pose+6,right,rightGoal);
        drop=l>r ? l : r;
        // Never delay the minimum drop required to keep the stance leg
        // in reach. Damp the return as the knee bends again.
        if (previous>drop) drop=previous+(drop-previous)*blend;
        const float maxFlex=.32f-(left.height>right.height?left.height:right.height);
        if (drop>maxFlex) drop=maxFlex;
    }
    if (drop>.0005f || dot(shift,shift)>1.e-9f) {
        Mat4 trial[13];
        for (int i=0;i<13;++i) {
            trial[i]=pose[i];
            const float w=i==11?.60f:i==12?.25f:1.f;
            trial[i].m[12]+=shift.x*w;
            trial[i].m[13]-=drop*w;
            trial[i].m[14]+=shift.z*w;
        }
        Contact l=left,r=right;
        l.height+=drop; r.height+=drop;
        const auto placeLeg=[&](int index,Contact target) {
            const auto o=index==1?leftGoal:rightGoal;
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

// [CHOSEN, not recovered] #12. Only a value snapshot crosses the thread
// boundary. The world and terrain share frame zero. No object references.
struct Support {
    unsigned id;
    V origin;
    float yaw;
};
inline V rotateY(V v,float angle) {
    const float s=std::sin(angle), c=std::cos(angle);
    return {c*v.x+s*v.z,v.y,c*v.z-s*v.x};
}
inline V limitChange(V previous,V target,float distance) {
    const V d=sub(target,previous);
    const float d2=dot(d,d);
    if (d2<=distance*distance) return target;
    return add(previous,mul(d,distance/std::sqrt(d2)));
}
// Keep the correction continuous through support changes, even when
// neither foot has a valid ray. Never filter the authored stride itself.
struct FootCorrection {
    V offset{},up{0,1,0},velocity{};
    float turn=0;
    void update(Contact& c,V& delta,float& yaw,float dt,float blend,bool reset,
                bool planted,bool stepping,float decay,float floorShift=0) {
        const bool active=usable(c);
        const V target=active ? V{delta.x,c.height,delta.z} : V{};
        const V normal=active ? V{c.x,c.y,c.z} : V{0,1,0};
        const float angle=active ? yaw : 0;
        if (reset) {
            // Return from a stance fade or an invisible interval on the
            // authored pose. The first valid ray must not teleport a foot.
            offset={}; up={0,1,0}; turn=0; velocity={};
        } else {
            // [CHOSEN, not recovered] #12. Exact critically damped step
            // for a constant goal. Bound the error driving acceleration
            // when a late riser sample reverses the requested correction.
            // A stance foot tracks its world anchor without spring lag.
            V end=target;
            if (!planted) {
                constexpr float rate=37.f;
                // A lateral offset left by a pivot must not delay the
                // vertical release of a missing tread.
                // Express the preceding correction in the current root
                // frame. Damping a frame change would move a resting sole
                // away from an unchanged world-space tread.
                const V start={offset.x,offset.y+floorShift,offset.z};
                const V residual=sub(target,start);
                V error=limitChange({},{residual.x,0,residual.z},.087f);
                error.y=residual.y>.087f?.087f:(residual.y<-.087f?-.087f:residual.y);
                const V impulse=mul(sub(velocity,mul(error,rate)),dt);
                end=add(start,add(mul(error,1-decay),mul(impulse,decay)));
                velocity=mul(sub(velocity,mul(impulse,rate)),decay);
                velocity=limitChange({},velocity,1.65f);
                if (velocity.y>1.10f) velocity.y=1.10f;
                if (velocity.y< -1.10f) velocity.y=-1.10f;
                // The horizontal swing already uses a quintic curve.
                // A second filter here would drag the boot around a turn.
                if (stepping) {
                    end.x=target.x; end.z=target.z;
                    velocity.x=velocity.z=0;
                }
            } else velocity={};
            const float dy=end.y-offset.y, rise=(planted || floorShift!=0 ? 1.30f:1.10f)*dt;
            const float y=offset.y+(dy>rise ? rise : dy < -rise ? -rise : dy);
            offset=limitChange(offset,{end.x,y,end.z},(planted?1.90f:1.65f)*dt);
            if (offset.y>.24f || offset.y<-.24f) {
                offset.y=offset.y>0?.24f:-.24f;
                velocity.y=0;
            }
            up=add(up,mul(sub(normal,up),blend));
            const float len=length(up);
            up=len>.5f ? mul(up,1/len) : V{0,1,0};
            const float change=angle-turn, step=9.f*dt;
            turn+=change>step ? step : change < -step ? -step : change;
        }
        delta={offset.x,0,offset.z};
        yaw=turn;
        c={offset.y,up.x,up.y,up.z};
    }
};

// [CHOSEN, not recovered] #12. One state per visible palette, never in the
// simulation skeleton. An anchor is a world-space ankle and sole direction.
struct PlantState {
    V anchor[2]{}, normal[2]{}, origin{};
    float heading[2]{}, pelvis=0, phase=0, height[2]{}, settled=0, missing[2]{};
    bool locked[2]{},valid[2]{};
    FootCorrection correction[2]{};
    Tread tread[2]{};
    V transfer{};
    float pending[2]{},swingLift=0,swingTime=.125f;
    Support support[2]{};
    int swing=-1;
    double time=0,lastContact=0;
    // Continue only the decay of the preceding display correction. Never
    // reuse an old surface after a missing publication or a stance change.
    bool releasing(double now) const {
        return lastContact>0 && now>time && now-time<=.10 && now-lastContact<=.30;
    }
    // A carried soldier can have nonzero world velocity without taking a
    // step. Require actual carrier motion and both soles on that carrier.
    bool carried(V position,const Support* frames,double now) const {
        const float dt=float(now-time);
        if (!frames || !frames[0].id || frames[1].id!=frames[0].id ||
            support[0].id!=frames[0].id || support[1].id!=frames[0].id ||
            !(dt>0 && dt<=.1f)) return false;
        const V next=add(frames[0].origin,rotateY(sub(origin,support[0].origin),
                                                  frames[0].yaw-support[0].yaw));
        const V travel=sub(next,origin), relative=sub(next,position);
        const float tolerance=.001f+.12f*dt;
        return dot(travel,travel)>.00000001f && dot(relative,relative)<tolerance*tolerance;
    }
    unsigned apply(Mat4* pose,const Mat4& root,const Contact* feet,bool moving,
                   double now,float& drop,const Support* supports=nullptr,const float* ahead=nullptr) {
        const V p=pos(root);
        const float dt=float(now-time);
        const bool reset=!(dt>0 && dt<=.10f && dot(sub(p,origin),sub(p,origin))<.09f);
        if (reset) *this=PlantState{};
        const float rootShift=origin.y-p.y;
        origin=p; time=now;
        if (usable(feet[0]) || usable(feet[1])) lastContact=now;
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
        float yaw[2]{},twist[2]{},score[2]{},floorShift[2]{};
        // [CHOSEN, not recovered] #12. A late snapshot moves both
        // samples by the same amount on the sloped apron. Reject only
        // common vertical noise on unchanged, stationary supports.
        const auto unchanged=[&](int i) {
            const auto c=feet[i], old=tread[i].current;
            const Support next=supports ? supports[i] : Support{};
            const V motion=sub(next.origin,support[i].origin);
            return next.id==support[i].id && dot(motion,motion)<.00025f*.00025f &&
                   std::fabs(next.yaw-support[i].yaw)<.0001f &&
                   usable(old) && usable(c) && c.y>.90f && old.y>.90f &&
                   std::fabs(c.x-old.x)+std::fabs(c.z-old.z)<.01f;
        };
        const bool paired=!moving && swing<0 && support[0].id==support[1].id &&
            unchanged(0) && unchanged(1) &&
            std::fabs((feet[0].height-tread[0].current.height)-
                      (feet[1].height-tread[1].current.height))<.0005f;
        for (int i=0;i<2;++i) {
            const int k=4+5*i;
            base[i]=worldPoint(root,pos(pose[k]));
            const V axis=rotate(sub(pos(pose[k+1]),pos(pose[k])));
            yaw[i]=std::atan2(axis.x,axis.z);
            auto c=feet[i];
            // Carry a planted foot with the vehicle, including yaw about
            // its origin. Reacquire on transfer or a discontinuous frame.
            if (usable(c)) {
                const Support next=supports ? supports[i] : Support{};
                const Support old=support[i];
                if (old.id!=next.id) tread[i]={};
                support[i]=next;
                if (locked[i] || swing==i) {
                    bool release=old.id!=next.id;
                    if (!release && next.id) {
                        const float angle=std::remainder(next.yaw-old.yaw,6.283185307f);
                        const V moved=add(next.origin,rotateY(sub(anchor[i],old.origin),angle));
                        const V diff=sub(moved,anchor[i]);
                        if (dot(diff,diff)<.09f && std::fabs(angle)<.5f) {
                            anchor[i]=moved;
                            normal[i]=rotateY(normal[i],angle);
                            heading[i]+=angle;
                        } else release=true;
                    }
                    if (release) {
                        locked[i]=false;
                        if (swing==i) swing=-1;
                    }
                }
            }
            // A moving foot is already weighted by its authored stride.
            // [CHOSEN, not recovered] #12. A stationary pawn can bob
            // several millimetres at a stair edge. Require two actual
            // measurements of the same static tread, never a bridged hit.
            const Contact previous=tread[i].current;
            if (pin && !locked[i] && swing!=i && !support[i].id &&
                std::fabs(rootShift)<=.010f && usable(previous) && usable(c)) {
                const float prior=previous.height+rootShift;
                const float diff=std::fabs(prior-c.height);
                // While acquiring a flat static tread the collision and
                // display samples may disagree by a fraction of a tick.
                // Keep one measured level, never average across a riser.
                if (previous.y>.999f && c.y>.999f && diff<.008f &&
                    std::fabs(prior)<=.24f) {
                    c.height=prior;
                    floorShift[i]=rootShift;
                } else if (diff<.0005f) floorShift[i]=rootShift;
            }
            if (!moving) c=tread[i].filter(c,dt,(!support[i].id || paired) &&
                swing!=i && std::fabs(rootShift)<.0005f,paired);
            else tread[i]={};
            // Bridge a short seam between treads only for the existing
            // stance foot. Never bridge flight, two misses or a new step.
            if (usable(c)) missing[i]=0;
            else if (pin && locked[i] && usable(feet[1-i]) &&
                     (missing[i]+=dt)<=.065f) {
                const V n=local(normal[i]);
                c={anchor[i].y-base[i].y,n.x,n.y,n.z};
            }
            if (!usable(c)) {
                pending[i]=0;
                valid[i]=locked[i]=false;
                if (swing==i) swing=-1;
                continue;
            }
            height[i]=valid[i]?height[i]+smooth*(c.height-height[i]):c.height;
            valid[i]=true;
            targets[i]=c;
            goal[i]=add(base[i],{0,c.height,0});
            if (!pin) {
                pending[i]=0; locked[i]=false; swing=-1;
                targets[i].height=height[i];
                continue;
            }
            // A physically unreachable target must not stall the other
            // leg indefinitely. Let that foot keep its free correction.
            if (locked[i]) pending[i]=0;
            else if (swing!=i || phase>=1) {
                pending[i]+=dt;
                if (pending[i]>.18f && swing==i) swing=-1;
            }
            if (!locked[i] && swing!=i) continue;
            const V d=sub(anchor[i],base[i]);
            twist[i]=std::remainder(heading[i]-yaw[i],6.283185307f);
            score[i]=(d.x*d.x+d.z*d.z)/.0144f+twist[i]*twist[i]/.25f;
        }
        if (pin && swing<0 && (locked[0] || locked[1]) &&
            (!valid[0] || locked[0] || pending[0]>.18f) &&
            (!valid[1] || locked[1] || pending[1]>.18f)) {
            const int step=score[1]>score[0]?1:0;
            if (score[step]>1) {
                swing=step; locked[step]=false; phase=0; pending[step]=0;
                const float rise=std::fabs(goal[step].y-anchor[step].y);
                swingTime=.125f+(rise>.16f?.055f:.34f*rise);
                swingLift=ahead ? ahead[step] : 0;
            }
        }
        if (swing>=0) {
            phase+=dt/swingTime;
            if (phase>1) phase=1;
        }
        for (int i=0;i<2 && pin;++i) {
            if (!valid[i] || (!locked[i] && swing!=i)) continue;
            auto& c=targets[i];
            const float t=swing==i?stepCurve(phase):0;
            const V from=local(sub(anchor[i],base[i]));
            delta[i]=mul({from.x,0,from.z},1-t);
            twist[i]*=1-t;
            const float arc=swing==i ? 4*phase*(1-phase) : 0;
            const float lift=.030f+swingLift;
            const float path=from.y+(c.height-from.y)*t+lift*arc*arc;
            const float h=path>.24f && from.y<=.24f ? .24f : path;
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
        // A released foot decays toward its authored ankle height. The
        // free leg still participates in pelvis compensation during decay.
        const float decay=reset?0.f:std::exp(-37.f*dt);
        for (int i=0;i<2;++i)
            correction[i].update(targets[i],delta[i],twist[i],dt,smooth,reset,
                                 locked[i],swing==i,decay,floorShift[i]);
        if (!valid[0] && !valid[1] && pelvis<.0005f && dot(transfer,transfer)<1.e-9f &&
            dot(correction[0].offset,correction[0].offset)<1.e-9f &&
            dot(correction[1].offset,correction[1].offset)<1.e-9f &&
            std::fabs(twist[0])+std::fabs(twist[1])<.0001f &&
            correction[0].up.y>.9999f && correction[1].up.y>.9999f) {
            transfer={};
            lastContact=0;
            drop=pelvis=0;
            return 0;
        }
        V shift{};
        if (pin && swing>=0 && locked[1-swing]) {
            const V across=local(sub(anchor[1-swing],base[swing]));
            const float width=std::sqrt(across.x*across.x+across.z*across.z);
            if (width>.08f) {
                const float pressure=4*phase*(1-phase);
                shift=mul({across.x,0,across.z},.031f*pressure/width);
            }
        }
        transfer=add(transfer,mul(sub(shift,transfer),smooth));
        const unsigned mask=place(pose,targets[0],targets[1],drop,delta[0],delta[1],
                                  twist[0],twist[1],pelvis,smooth,transfer);
        // Nominal swing time can expire before the sole reaches a new
        // tread. Keep following the live target and defer the opposite
        // step until the actual solved ankle can carry weight.
        for (int i=0;i<2 && pin;++i) {
            if (!valid[i] || (swing==i && phase<1)) continue;
            const V ankle=worldPoint(root,pos(pose[4+5*i]));
            if (locked[i]) {
                // A discontinuous yaw can outrun the correction budget.
                // Do not pull back toward a stale foothold next frame.
                const V error=sub(ankle,anchor[i]);
                if (dot(error,error)>.002f*.002f) locked[i]=false;
                continue;
            }
            const V error=sub(ankle,goal[i]);
            if (dot(error,error)>.001f*.001f || std::fabs(twist[i])>.01f) continue;
            anchor[i]=goal[i]; heading[i]=yaw[i]; locked[i]=true;
            const auto c=tread[i].current;
            normal[i]=rotate({c.x,c.y,c.z});
            if (swing==i) swing=-1;
        }
        pelvis=drop;
        return mask;
    }
};
}}}
