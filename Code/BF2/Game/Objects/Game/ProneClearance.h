#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Pure proposal only.
// Authoritative host input applies the result. No client prediction.
#include <cmath>
namespace prone {
struct Offset { float x,z; };
struct Body { float head, feet, radius; }; // pelvis to capsule endpoints
struct Wall { float x,z,distance; }; // inward unit normal, signed pelvis clearance
struct Result { bool ok; Offset move; };
// Only consume a prefix of an already checked entry path. Re-query the
// scene before each step and keep the upright pose until the final one.
inline Offset advance(Offset remaining,float dt) {
    if (!(dt>0 && std::isfinite(dt))) return {};
    const float distance=std::sqrt(remaining.x*remaining.x+remaining.z*remaining.z);
    float step=(.85f+4.f*distance)*dt;
    if (step>.085f) step=.085f;
    if (distance<=step) return remaining;
    return {remaining.x*step/distance,remaining.z*step/distance};
}
// No protocol change. A remote client never writes a corrective position.
inline bool enabled(bool server,bool localHuman,bool seated) {
    return server && localHuman && !seated;
}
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
inline float extent(Body body,float v) { return v>=0 ? v*body.feet : -v*body.head; }
// Exact support of the rotating capsule against every detected plane.
// Include intermediate extrema even if both endpoints clear the wall.
template<class Sweep>
Result turn(Body body,float startDeg,float endDeg,const Wall* walls,unsigned count,
            float limit,Sweep sweep) {
    if (count>8 || (count && !walls) || !std::isfinite(startDeg) || !std::isfinite(endDeg))
        return {};
    constexpr float rad=.01745329252f, pi=3.141592654f;
    const float a=startDeg*rad, b=endDeg*rad;
    const float arc=std::remainder(b-a,2*pi);
    const Offset first{std::sin(a),std::cos(a)}, last{std::sin(b),std::cos(b)};
    Wall envelope[8]{};
    for (unsigned i=0;i<count;++i) {
        const auto w=walls[i];
        const float initial=extent(body,first.x*w.x+first.z*w.z);
        const float final=extent(body,last.x*w.x+last.z*w.z);
        float peak=initial>final ? initial : final;
        const float direction=std::atan2(w.x,w.z);
        for (int j=0;j<2;++j) {
            const float edge=std::remainder(direction+j*pi-a,2*pi);
            if ((arc>=0 && edge>=0 && edge<=arc) || (arc<0 && edge<=0 && edge>=arc)) {
                const float end=j==0 ? body.feet : body.head;
                if (end>peak) peak=end;
            }
        }
        envelope[i]={w.x,w.z,w.distance-(peak-final)};
    }
    return search(body,last,envelope,count,limit,sweep);
}
struct Point { float x,y,z; };
struct Hit { Point point,normal; };
// Feet-relative coordinates. Cast against static soldier collision and terrain.
// Bound the number of rays and reject ambiguous contact sets without moving.
template<class Ray>
Result resolve(Body body,float oldYaw,float yaw,bool entering,Ray ray,
               float* acceptedYaw=nullptr,float turnBudget=.16f) {
    if (!(turnBudget>=0 && std::isfinite(turnBudget))) return {};
    if (turnBudget>.16f) turnBudget=.16f;
    Wall walls[8]{};
    unsigned count=0;
    constexpr float diag=.70710678f;
    constexpr Offset fan[]={{0,1},{diag,diag},{1,0},{diag,-diag},
                            {0,-1},{-diag,-diag},{-1,0},{-diag,diag}};
    for (int layer=0;layer<2;++layer) {
        for (auto v:fan) {
            Hit h{};
            if (!ray({0,layer?.49f:.24f,0},{v.x*1.55f,0,v.z*1.55f},h)) continue;
            // [CHOSEN, not recovered] #12. A low face is not an
            // infinite plane when a broad walkable top and a solid
            // base agree. An elevated rail must still block the body.
            if (!layer && std::fabs(h.normal.y)<=.65f) {
                Hit top{},base{};
                const float along=h.point.x*v.x+h.point.z*v.z;
                if (along>.005f && along<1.43f &&
                    ray({h.point.x+.09f*v.x,.34f,h.point.z+.09f*v.z},{0,-.18f,0},top) &&
                    top.normal.y>.75f && top.point.y>=.235f && top.point.y<=.28f &&
                    ray({0,.09f,0},{v.x*(along+.025f),0,v.z*(along+.025f)},base) &&
                    std::fabs(base.point.x*v.x+base.point.z*v.z-along)<.035f) {
                    // Recast above it so that it cannot hide a wall.
                    if (!ray({0,.32f,0},{v.x*1.55f,0,v.z*1.55f},h)) continue;
                }
            }
            if (std::fabs(h.normal.y)>.65f) continue;
            const float size=std::sqrt(h.normal.x*h.normal.x+h.normal.z*h.normal.z);
            if (!(size>.1f)) return {};
            const float k=(v.x*h.normal.x+v.z*h.normal.z>0 ? -1.f : 1.f)/size;
            const float x=h.normal.x*k,z=h.normal.z*k;
            const float distance=-(x*h.point.x+z*h.point.z)-.02f;
            if (!(distance>=0)) return {};
            unsigned i=0;
            for (;i<count;++i) {
                if (walls[i].x*x+walls[i].z*z>.999f) {
                    if (distance<walls[i].distance) walls[i]={x,z,distance};
                    break;
                }
            }
            if (i==count) {
                if (count==8) return {};
                walls[count++]={x,z,distance};
            }
        }
    }
    // Translation is bounded, never step over a gap, through a jamb or below
    // a low ceiling. Also check the final spine and two lateral lines.
    float checkedYaw=yaw;
    const auto sweep=[&](Offset v) {
        Hit hit{};
        const float len=std::sqrt(v.x*v.x+v.z*v.z);
        const int steps=1+int(len/.12f);
        for (int i=1;i<=steps;++i) {
            const float x=v.x*i/steps,z=v.z*i/steps;
            if (!ray({x,.32f,z},{0,-.64f,0},hit) || !(hit.normal.y>.65f) ||
                !(std::fabs(hit.point.y)<.16f)) return false;
            if (ray({x,hit.point.y+.15f,z},{0,entering && len>.001f ? 1.55f : .45f,0},hit)) return false;
        }
        if (len>.001f) {
            for (int j=-1;j<=1;++j)
                for (int layer=0;layer<(entering?4:2);++layer)
                    if (ray({-.22f*j*v.z/len,.22f+.4f*layer,.22f*j*v.x/len},
                            {v.x,0,v.z},hit)) return false;
        }
        const float s=std::sin(checkedYaw*.01745329252f),c=std::cos(checkedYaw*.01745329252f);
        for (int j=-1;j<=1;++j) {
            const float offset=.88f*body.radius*j;
            // End each chord on the capsule. Extending lateral probes by
            // the full radius tests a box corner outside the turn envelope.
            const float cap=std::sqrt(body.radius*body.radius-offset*offset);
            const Point start{v.x+offset*c,.30f,v.z-offset*s};
            if (ray(start,{s*(body.head+cap),0,c*(body.head+cap)},hit) ||
                ray(start,{-s*(body.feet+cap),0,-c*(body.feet+cap)},hit))
                return false;
        }
        return true;
    };
    Result result=turn(body,entering?yaw:oldYaw,yaw,walls,count,entering?.85f:turnBudget,sweep);
    if (!entering && acceptedYaw && !result.ok && std::isfinite(oldYaw) && std::isfinite(yaw)) {
        // Reuse the fan, never truncate a displacement independently
        // of the rotation. Every shorter arc gets its own full sweep.
        float arc=std::remainder(yaw-oldYaw,360.f);
        for (int i=0;i<5 && !result.ok && std::fabs(arc)>.05f;++i) {
            arc*=.5f;
            checkedYaw=oldYaw+arc;
            result=turn(body,oldYaw,checkedYaw,walls,count,turnBudget,sweep);
        }
    }
    if (result.ok && acceptedYaw) *acceptedYaw=checkedYaw;
    return result;
}
}
