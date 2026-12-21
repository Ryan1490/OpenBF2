#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Only the eye is adjusted.
#include <cmath>
namespace chaseclear {
struct Point { float x,y,z; };
struct State {
    float distance=0;
    template<class Ray>
    float limit(Point d,float dt,Ray ray) {
        const float span=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
        if (!(span>.005f && std::isfinite(span))) { distance=0; return 1; }
        float safe=span;
        const auto probe=[&](Point p) {
            const float t=ray(p,d);
            if (t>=0 && t<1) {
                const float allowed=t*span-.12f;
                if (allowed<safe) safe=allowed>.005f?allowed:.005f;
            }
        };
        probe({});
        const float h=std::sqrt(d.x*d.x+d.z*d.z);
        const float x=h>.001f?.14f*d.z/h:.14f;
        const float z=h>.001f?-.14f*d.x/h:0;
        probe({x,0,z}); probe({-x,0,-z});
        probe({0,.09f,0}); probe({0,-.09f,0});
        // Never damp the inward correction. The original chase distance
        // remains independent of this extra display-only spring.
        if (distance>0 && safe>distance && dt>=0 && dt<.25f)
            distance+=(safe-distance)*(1.f-std::exp(-10.f*dt));
        else distance=safe;
        return distance/span;
    }
};
}
