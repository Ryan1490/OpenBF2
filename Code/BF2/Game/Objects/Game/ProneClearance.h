#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Pure proposal only.
// No movement authority. Never call this in a pose getter or apply a client
// correction until client prediction and server validation share the sweep.
#include <cmath>
namespace prone {
struct Offset { float x,z; };
struct Body { float head, feet, radius; }; // pelvis to capsule endpoints
struct Wall { float x,z,distance; }; // inward unit normal, signed pelvis clearance
struct Result { bool ok; Offset move; };
inline bool unit(float x,float z) { return std::fabs(x*x+z*z-1.f)<.001f; }

// Minimum translation of a horizontal capsule within a convex set of walls.
// The closest feasible point is the origin, a projection, or a vertex.
// The caller must reject truncated manifolds and check the whole 3D path,
// including rotation, headroom and floor support. Fail closed on rejection.
template<class Sweep>
Result search(Body body,Offset facing,const Wall* walls,unsigned count,float limit,Sweep sweep)
{
    constexpr unsigned capacity=8;
    if (count>capacity || (count && !walls) || !unit(facing.x,facing.z) ||
        !(limit>=0 && std::isfinite(limit*limit) && body.head>0 && body.feet>0 &&
          body.radius>0 && std::isfinite(body.head+body.feet+body.radius))) return {};
    float need[capacity];
    for (unsigned i=0;i<count;++i) {
        const auto w=walls[i];
        if (!unit(w.x,w.z) || !std::isfinite(w.distance)) return {};
        const float side=w.x*facing.x+w.z*facing.z;
        need[i]=body.radius+(side>=0 ? side*body.feet : -side*body.head)-w.distance;
        if (!std::isfinite(need[i])) return {};
    }
    float best=limit*limit;
    Result result{};
    const auto consider=[&](Offset v) {
        const float d=v.x*v.x+v.z*v.z;
        if (!(d<=best) || (result.ok && d==best)) return;
        for (unsigned i=0;i<count;++i)
            if (v.x*walls[i].x+v.z*walls[i].z+1e-5f < need[i]) return;
        best=d; result={true,v};
    };
    consider({});
    for (unsigned i=0;i<count && best>0;++i) {
        const auto a=walls[i];
        const float t=need[i]/(a.x*a.x+a.z*a.z);
        consider({a.x*t,a.z*t});
        for (unsigned j=0;j<i;++j) {
            const auto b=walls[j];
            const float det=a.x*b.z-a.z*b.x;
            if (std::fabs(det)<1e-6f) continue;
            consider({(need[i]*b.z-need[j]*a.z)/det,(a.x*need[j]-b.x*need[i])/det});
        }
    }
    if (!result.ok || !sweep(result.move)) return {};
    return result;
}
}
