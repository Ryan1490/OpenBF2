#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Only the eye is adjusted.
#include <cmath>
namespace chaseclear {
struct Point { float x,y,z; };
struct State {
    float distance=0, hold=0;
    bool constrained=false;
    float lift=0;
    bool overheadBlocked=false;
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

    // [CHOSEN, not recovered] #12. Shortening a horizontal boom alone
    // puts the eye inside the soldier's pack or the followed hull. Keep
    // the same target and safe horizontal reach. Check both the upward
    // path and the final frustum before using the extra headroom.
    template<class Ray>
    Point frame(Point d,float fraction,float dt,Ray ray,bool prone,bool vehicle) {
        const Point base={d.x*fraction,d.y*fraction,d.z*fraction};
        if (!(distance>0) || (!constrained && lift==0)) return base;
        const float span=distance/fraction;
        const float radius=vehicle ? clamp(.36f*span,3.8f,8.f) : 2.6f;
        const float height=vehicle ? clamp(.30f*span,3.f,6.f) : (prone?1.95f:2.35f);
        const float q=clamp((radius-distance)/(.70f*radius),0,1);
        const float target=clamp(height-base.y,0,height)*q*q*(3-2*q);
        const float h=std::sqrt(base.x*base.x+base.z*base.z);
        if (!(h>.001f) || !(target>0 || lift>0)) {
            lift=0;
            overheadBlocked=false;
            return base;
        }
        // A newly shortened boom must clear the subject immediately.
        // Ease the descent and the return from a low ceiling.
        const float a=dt>=0 && dt<.25f ? 1.f-std::exp(-14.f*dt) : 1.f;
        float rise=target>=lift && !overheadBlocked ? target : lift+a*(target-lift);
        if (rise<.003f) {
            lift=0;
            overheadBlocked=false;
            return base;
        }
        const float side=vehicle?.26f:.14f;
        const float gap=vehicle?.22f:.12f;
        const float x=base.x/h, z=base.z/h;
        const float sweep=rise+gap;
        const auto room=[&](float u) {
            const float hit=ray({base.x+u*z,base.y,base.z-u*x},{0,sweep,0});
            if (!(hit>=0)) rise=0;
            else if (hit<1) rise=clamp(hit*sweep-gap,0,rise);
        };
        room(0); room(side); room(-side);
        if (rise>.002f) {
            const Point eye={base.x,base.y+rise,base.z};
            const float size=std::sqrt(h*h+eye.y*eye.y);
            const float v=(vehicle?.17f:.09f)/size;
            const auto open=[&](float u,float k) {
                return ray({},{eye.x+u*z-k*x*eye.y,eye.y+k*h,eye.z-u*x-k*z*eye.y})>=1.f;
            };
            if (open(0,0) && open(side,v) && open(-side,v) && open(side,-v) && open(-side,-v)) {
                lift=rise;
                overheadBlocked=rise+.003f<target;
                return eye;
            }
        }
        lift=0;
        overheadBlocked=true;
        return base;
    }

private:
    static float clamp(float x,float low,float high) {
        return x<low?low:(x>high?high:x);
    }
};
}
