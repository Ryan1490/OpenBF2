#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#12. Only the eye is adjusted.
#include <cmath>
namespace chaseclear {
struct Point { float x,y,z; };
// Only static scenery supplies an identity. A terrain or vehicle hit
// cannot be waived, even on a single peripheral ray.
struct Hit {
    float t;
    const void* scenery;
    Hit(float fraction,const void* object=nullptr) : t(fraction),scenery(object) {}
};
struct State {
    float distance=0, hold=0;
    bool constrained=false;
    float lift=0, roofHold=0, returnSpeed=0;
    bool reverse=false, thin=false, blocked=false, retried=false, tucked=false;
    float previous=0, returnPause=0;
    bool overheadBlocked=false;
    template<class Ray>
    float limit(Point d,float dt,Ray ray,bool prone=false,bool vehicle=false) {
        const float span=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
        if (!(span>.005f && std::isfinite(span))) { *this={}; return 1; }
        if (!(dt>=0 && dt<.25f)) { *this={}; dt=0; }
        const float gap=vehicle?.22f:.12f;
        previous=distance;
        returnPause=returnPause>dt ? returnPause-dt : 0;
        float nearest=1, farthest=0;
        const void* scenery=nullptr;
        Point first{};
        unsigned mask=0;
        const auto probe=[&](Point p,unsigned bit) {
            const Hit hit=ray(p,d);
            const float t=hit.t;
            if (t>=0 && t<1) {
                if (!mask) scenery=hit.scenery;
                else if (scenery!=hit.scenery) scenery=nullptr;
                mask|=bit;
                if (t<nearest) { nearest=t; first=p; }
                if (t>farthest) farthest=t;
            }
        };
        probe({},1);
        const float h=std::sqrt(d.x*d.x+d.z*d.z);
        const float width=vehicle?.26f:.14f;
        const float x=h>.001f?width*d.z/h:width;
        const float z=h>.001f?-width*d.x/h:0;
        probe({x,0,z},2); probe({-x,0,-z},4);
        const float y=vehicle?.17f:.09f;
        probe({0,y,0},8); probe({0,-y,0},16);
        // [CHOSEN, not recovered] #12. A diagonal edge can enter
        // the near plane between two probes of the original cross.
        probe({x,y,z},32); probe({-x,y,-z},64);
        probe({x,-y,z},128); probe({-x,-y,-z},256);
        if (!vehicle && prone) probe({0,-.63f,0},512);
        // A post or handrail can occupy a single row or column of the
        // cross. Keep it in the foreground only if its opposite face is
        // confirmed and well away from both the subject and the lens.
        const auto line=[&](unsigned bits) { return (mask & ~bits)==0; };
        const bool strip=line(7) || line(25) || (!vehicle &&
            (line(8|32|64) || line(16|128|256) || line(2|32|128) || line(4|64|256)));
        reverse=scenery && strip && (!vehicle || (mask&1)) &&
                nearest*span>(vehicle?1.5f:.50f) && (1-farthest)*span>.48f &&
                (farthest-nearest)*span<.16f;
        thin=false;
        if (reverse) {
            const Hit back=ray({d.x+first.x,d.y+first.y,d.z+first.z},{-d.x,-d.y,-d.z});
            const float depth=(1-back.t-nearest)*span;
            thin=back.scenery==scenery && back.t>0 && back.t<1 &&
                 depth>=-.002f && depth<=.16f && back.t*span>.32f;
        }
        const float safe=mask && !thin ? clamp(nearest*span-gap,.005f,span) : span;
        // A railing can disappear for several frames during a pivot.
        // Close immediately, hold the nearest distance across short gaps,
        // then ease out. Never filter the native free chase zoom.
        blocked=safe<span;
        if (!constrained || safe<=distance) {
            distance=safe;
            returnSpeed=0;
            constrained=blocked;
            hold=blocked?.16f:0;
        } else {
            if (blocked && safe-distance<.012f) hold=.16f;
            const float wait=dt<hold?dt:hold;
            hold-=wait;
            // Critically damped release, starting at rest after the hold.
            const float elapsed=returnPause>0 ? 0 : clamp(dt-wait,0,1.f/30);
            const float decay=std::exp(-13.f*elapsed);
            const float error=safe-distance;
            const float impulse=(returnSpeed-13.f*error)*elapsed;
            distance=clamp(safe+(impulse-error)*decay,distance,safe);
            returnSpeed=distance>=safe ? 0 : (returnSpeed-13.f*impulse)*decay;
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
        retried=tucked=false;
        const float elapsed=dt>=0 && dt<.25f ? clamp(dt,0,1.f/30) : 0;
        const bool recovering=roofHold>0;
        roofHold=roofHold>elapsed ? roofHold-elapsed : 0;
        overheadBlocked=roofHold>0;
        if (!(distance>0) || (!constrained && lift==0)) return base;
        const float span=distance/fraction;
        const float radius=vehicle ? clamp(.36f*span,3.8f,8.f) : 2.6f;
        const float height=vehicle ? clamp(.30f*span,3.f,6.f) : (prone?1.95f:2.35f);
        const float q=clamp((radius-distance)/(.70f*radius),0,1);
        const float target=!blocked && hold<=0 ? 0 : clamp(height-base.y,0,height)*q*q*(3-2*q);
        const float h=std::sqrt(base.x*base.x+base.z*base.z);
        if (!(h>.001f) || !(target>0 || lift>0)) {
            lift=0;
            overheadBlocked=false;
            return base;
        }
        // Respect an obstruction immediately along the boom, but never
        // jump to full overhead height in one frame. A low beam interrupts
        // the rise until the view has stayed clear for a short time.
        const float step=(vehicle?12.f:7.f)*elapsed;
        const float a=1.f-std::exp(-12.f*elapsed);
        // Do not continue climbing during a gap just because the boom
        // still remembers a post that has already left the line of sight.
        const float climb=recovering && step>.015f ? .015f : step;
        float rise=lift+clamp(a*(target-lift),-step,overheadBlocked || !blocked?0.f:climb);
        // A camera cut has zero elapsed time and no previous eye.
        // Start above the pack only if the ceiling and all five sight
        // lines below allow it. Never snap on normal approach or return.
        if (!vehicle && previous==0 && elapsed==0 && blocked && distance<.45f)
            rise=clamp(target,0,prone?.62f:.78f);
        if (rise<=0 || (target==0 && rise<.003f)) {
            lift=0;
            return base;
        }
        const float requested=rise;
        const float side=vehicle?.26f:.14f;
        const float gap=vehicle?.22f:.12f;
        const float x=base.x/h, z=base.z/h;
        const auto headroom=[&](Point at,float top) {
            const float sweep=top+gap;
            const auto room=[&](float u) {
                const float hit=ray({at.x+u*z,at.y,at.z-u*x},{0,sweep,0});
                if (!(hit>=0)) top=0;
                else if (hit<1) top=clamp(hit*sweep-gap,0,top);
            };
            room(0); room(side); room(-side);
            return top;
        };
        rise=headroom(base,rise);
        const auto clear=[&](Point eye,float reach) {
            const float size=std::sqrt(reach*reach+eye.y*eye.y);
            const float v=(vehicle?.17f:.09f)/size;
            const auto open=[&](float u,float k) {
                return ray({},{eye.x+u*z-k*x*eye.y,eye.y+k*reach,eye.z-u*x-k*z*eye.y})>=1.f;
            };
            return open(0,0) && open(side,v) && open(-side,v) && open(side,-v) && open(-side,-v);
        };
        const Point eye={base.x,base.y+rise,base.z};
        const bool visible=rise>0 && clear(eye,h);
        const bool clipped=rise+.04f<requested;
        // The returning eye can graze an overhang even when the lower
        // boom is clear. Try a shorter portion of that same safe boom
        // before losing the entire height. Recheck all eight rays there.
        if (lift>.06f && distance>2*gap && (clipped ||
            (!visible && (!blocked || distance>previous+.001f)))) {
            retried=true;
            const float shorter=previous>gap && previous<distance-gap ? previous : distance-gap;
            const float scale=shorter/distance;
            const Point at={base.x*scale,base.y*scale,base.z*scale};
            const float alt=headroom(at,requested);
            const Point fallback={at.x,at.y+alt,at.z};
            if (alt>0 && (!visible || alt>rise+.01f) && clear(fallback,h*scale)) {
                distance=shorter;
                constrained=tucked=overheadBlocked=true;
                returnSpeed=0;
                returnPause=.12f;
                roofHold=.12f;
                lift=alt;
                return fallback;
            }
        }
        if (visible) {
            lift=rise;
            if (rise+.003f<requested) { overheadBlocked=true; roofHold=.12f; }
            return eye;
        }
        if (rise>0 && !retried) {
            // A corner grazing the hull at the next height must not
            // reset the view to the pack. Try one lower pose inside the
            // verified vertical sweep, with all five visibility checks.
            const float lower=rise>lift && recovering ? lift : (rise<lift?rise:lift)-.015f;
            if (lower>0) {
                retried=true;
                const Point fallback={base.x,base.y+lower,base.z};
                if (clear(fallback,h)) {
                    overheadBlocked=true;
                    roofHold=.12f;
                    lift=lower;
                    return fallback;
                }
            }
        }
        lift=0;
        roofHold=.12f;
        overheadBlocked=true;
        return base;
    }

private:
    static float clamp(float x,float low,float high) {
        return x<low?low:(x>high?high:x);
    }
};
}
