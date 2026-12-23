#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Independent local deltas.
// No writes to the camera, aim, native hand anchors or collision pose.
#include "VisualLayers.h"
namespace dice { namespace hfe { namespace geom { namespace body {
inline Q product(Q a,Q b) {
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
            a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline Q additive(Q base,Q reference,Q value,float weight) {
    if (!(weight>0 && weight<=1)) return base;
    const Q delta=product({-reference.x,-reference.y,-reference.z,reference.w},value);
    if (!(std::fabs(scalar(delta,delta)-1)<.01f)) return base;
    return product(base,blend({0,0,0,1},delta,weight));
}
struct Contributions {
    float breath, kick, hit;
    bool active() const { return breath!=0 || kick!=0 || hit!=0; }
};
struct Envelope {
    float phase, recoil, impact, rest;
    bool firing;
    Contributions advance(float dt,bool quiet,bool shot,bool hurt) {
        if (!(dt>0 && dt<=.125f)) { *this={}; return {}; }
        phase+=dt*1.72f;
        if (phase>6.2831853f) phase-=6.2831853f;
        recoil=shot && !firing?1.f:recoil/(1.f+dt*24.f);
        impact=hurt?1.f:impact/(1.f+dt*15.f);
        firing=shot;
        const float k=dt*7.f;
        rest+=(float(quiet && !shot)-rest)*k;
        return {rest>.001f?std::sin(phase)*rest:0,
                recoil>.003f?recoil:0,impact>.003f?impact:0};
    }
};
inline bool apply(Mat4* pose,Contributions c) {
    if (!pose || !c.active() || !(std::fabs(c.breath)<=1 && c.kick>=0 && c.kick<=1 &&
                                   c.hit>=0 && c.hit<=1)) return false;
    // Keep the 3P neck response small. Weapon recoil remains authored.
    const Q neutral{0,0,0,1};
    Q q=rotation(pose[46]);
    if (!(std::fabs(scalar(q,q)-1)<.01f)) return false;
    q=additive(q,neutral,{c.breath<0?-.004f:.004f,0,0,.999992f},std::fabs(c.breath));
    q=additive(q,neutral,{-.013f,0,0,.9999155f},c.kick);
    q=additive(q,neutral,{0,0,.022f,.999758f},c.hit);
    Mat4 base=pose[46];
    axes(pose[46],q);
    for (int i=47;i<64;i++) pose[i]=carry(pose[i],base,pose[46]);
    return true;
}
struct Frame {
    Contributions response;
    Layer action;
    bool active() const { return response.active() || action.count; }
};
inline bool compose(Mat4* pose,const Frame& f) {
    const bool secondary=apply(pose,f.response);
    return apply(pose,f.action) || secondary;
}
}}}}
