#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. Before visual foot IK.
#include "StrideCycle.h"
#include "VisualTransitions.h"
#include "GroundPose.h"

namespace locomotion { namespace stride {
namespace detail {
using dice::hfe::Mat4;
using namespace dice::hfe::ground;
inline V axisOf(const Mat4& m,int i) { return {m.m[i],m.m[i+1],m.m[i+2]}; }
inline V toParent(const Mat4& m,V v) {
    return add(add(mul(axisOf(m,0),v.x),mul(axisOf(m,4),v.y)),mul(axisOf(m,8),v.z));
}
inline V localOf(const Mat4& m,V v) {
    return {dot(axisOf(m,0),v),dot(axisOf(m,4),v),dot(axisOf(m,8),v)};
}
inline bool build(const Mat4* base,const Packet& p,Mat4* out,float weight,float& delta) {
    namespace visual=dice::hfe::geom::visual;
    out[0]=base[0];
    float peak=0;
    for (int i=1;i<=10;++i) {
        const int parent=i==6?0:i-1;
        const auto& original=base[parent];
        const auto& adjusted=out[parent];
        const auto& rot=p.axis[i-1];
        // Keep the skeleton's own local joint offsets. First carry both
        // ends to the new parent frame, then blend only the orientation.
        Mat4 goal=base[i];
        Mat4& dst=out[i];
        dst=base[i];
        for (int j=0;j<3;++j) {
            const V row={rot[3*j],rot[3*j+1],rot[3*j+2]};
            if (!(std::fabs(dot(row,row)-1)<.01f)) return false;
            const V requested=toParent(adjusted,row);
            const V existing=toParent(adjusted,localOf(original,axisOf(base[i],4*j)));
            goal.m[4*j]=requested.x; goal.m[4*j+1]=requested.y; goal.m[4*j+2]=requested.z;
            dst.m[4*j]=existing.x; dst.m[4*j+1]=existing.y; dst.m[4*j+2]=existing.z;
        }
        visual::orient(dst,goal,weight);
        const V joint=localOf(original,sub(pos(base[i]),pos(original)));
        put(dst,add(pos(adjusted),toParent(adjusted,joint)));
        const V move=sub(pos(dst),pos(base[i]));
        const float sq=dot(move,move);
        if (!std::isfinite(sq)) return false;
        if (sq>peak) peak=sq;
    }
    delta=std::sqrt(peak);
    return true;
}
}
// BF2's lateral steps deliberately cross in depth. Reduce medial travel
// when both boots approach the same lane. Keep the higher boot freer to
// move and leave both legs alone if either bend cannot be solved.
inline float separate(dice::hfe::Mat4* pose,float amount) {
    using namespace dice::hfe::ground;
    if (!pose || !(amount>.001f && amount<=1)) return 0;
    V lateral=sub(pos(pose[6]),pos(pose[1]));
    lateral.y=0;
    const float width=length(lateral);
    if (!(width>.07f && width<.42f)) return 0;
    // Measure across the soldier, not across the temporarily twisted
    // pelvis. Fade the correction out before its left/right sign can flip.
    const float facing=smooth((std::fabs(lateral.x)/width-.22f)/.44f);
    lateral={lateral.x<0?-1.f:1.f,0,0};
    const V feet=sub(pos(pose[9]),pos(pose[4]));
    const float gap=dot(feet,lateral);
    const float safe=.115f-.095f*smooth((std::fabs(feet.z)-.055f)/.22f);
    if (!(gap<safe && gap>-.8f && std::fabs(feet.y)<.65f)) return 0;
    const float shortage=safe-gap;
    // Smooth cap at 38 cm total. Even in a deep authored crossover
    // neither ankle can travel more than 22 cm from this layer.
    const float excess=shortage>.28f?shortage-.28f:0;
    const float change=amount*facing*(shortage-excess+.10f*excess/(.10f+excess));
    if (change<.0005f) return 0;
    const float share=.43f+.14f*smooth(.5f+feet.y/.24f);
    dice::hfe::Mat4 trial[11];
    for (int i=1;i<=10;++i) trial[i]=pose[i];
    const Contact flat{0,0,1,0};
    if (!solve(trial,1,flat,mul(lateral,-change*(1-share))) ||
        !solve(trial,6,flat,mul(lateral,change*share))) return 0;
    const float gain=dot(sub(pos(trial[9]),pos(trial[4])),lateral)-gap;
    if (!(gain>0 && gain<=change+.002f)) return 0;
    for (int i=1;i<=10;++i) pose[i]=trial[i];
    return gain;
}
// Trial both legs, limit disagreement with the native phase and never
// overwrite the pelvis, spine or any part of the upper body.
inline bool apply(dice::hfe::Mat4* base,const Packet& p,float& delta) {
    if (!base || !(p.strength>.001f && p.strength<=1)) return false;
    dice::hfe::Mat4 trial[11];
    if (!detail::build(base,p,trial,p.strength,delta)) return false;
    if (delta>.105f) {
        if (!detail::build(base,p,trial,p.strength*(.10f/delta),delta) || delta>.135f)
            return false;
    }
    for (int i=1;i<=10;++i) base[i]=trial[i];
    return true;
}
}}
