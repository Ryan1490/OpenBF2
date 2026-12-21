#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Only the eye is adjusted.
#include <cmath>
namespace chaseclear {
struct Point { float x,y,z; };
struct State {
    float distance=0, hold=0;
    bool constrained=false;
    template<class Ray>
    float limit(Point d,float dt,Ray ray,bool prone=false,bool vehicle=false) {
        const float span=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
        if (!(span>.005f && std::isfinite(span))) { *this={}; return 1; }
        if (!(dt>=0 && dt<.25f)) *this={};
        const float gap=vehicle?.22f:.12f;
        float safe=span;
        const auto probe=[&](Point p) {
            const float t=ray(p,d);
            if (t>=0 && t<1) {
                const float allowed=t*span-gap;
                if (allowed<safe) safe=allowed>.005f?allowed:.005f;
            }
        };
        probe({});
        const float h=std::sqrt(d.x*d.x+d.z*d.z);
        const float width=vehicle?.26f:.14f;
        const float x=h>.001f?width*d.z/h:width;
        const float z=h>.001f?-width*d.x/h:0;
        probe({x,0,z}); probe({-x,0,-z});
        if (vehicle) {
            probe({x,.17f,z}); probe({-x,.17f,-z});
            probe({x,-.17f,z}); probe({-x,-.17f,-z});
            probe({0,.17f,0}); probe({0,-.17f,0});
        } else {
            probe({0,.09f,0}); probe({0,-.09f,0});
            if (prone) probe({0,-.63f,0});
        }
        // A railing can disappear for several frames during a pivot.
        // Close immediately, hold the nearest distance across short gaps,
        // then ease out. Never filter the native free chase zoom.
        const bool blocked=safe<span;
        if (!constrained || safe<=distance) {
            distance=safe;
            constrained=blocked;
            hold=blocked?.16f:0;
        } else {
            if (blocked && safe-distance<.012f) hold=.16f;
            const float wait=dt<hold?dt:hold;
            hold-=wait;
            distance+=(safe-distance)*(1.f-std::exp(-10.f*(dt-wait)));
            if (!blocked && span-distance<.003f) {
                distance=span;
                constrained=false;
                hold=0;
            }
        }
        return distance/span;
    }
};
}
