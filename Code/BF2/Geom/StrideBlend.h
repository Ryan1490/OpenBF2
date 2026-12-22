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
