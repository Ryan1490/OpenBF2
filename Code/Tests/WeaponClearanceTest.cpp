// [TEMP] Ryan1490/OpenBF2#30. Geometry fixtures only. No live soldiers or assets.
#include "../BF2/Game/Objects/Game/WeaponClearance.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace wc = dice::hfe::clearance;

struct Edge
{
    float top, left, right, depth;
    int calls = 0;
    float down = 0.f;
    float pivot = 0.f;
    float operator()(float side, float lift, float pull = 0.f, float pitch = 0.f)
    {
        ++calls;
        return side >= left && side <= right && lift + down*pull + pivot*std::sin(pitch) <= top ? depth : 0.f;
    }
};

int main()
{
    wc::Marker m;
    m.consider(0.f, 0.f, .06f); // ejection
    m.consider(0.f, .01f, .50f);
    m.consider(0.f, 0.f, .23f);
    m.consider(0.f, 0.f, NAN);
    m.consider(.8f, 0.f, 1.f);
    m.consider(0.f, 0.f, 99.f);
    assert(m.valid() && m.z == .5f && m.y == .01f);
    wc::Marker absent;
    absent.consider(0.f, 0.f, -.5f);
    assert(!absent.valid());

    wc::Motion a;
    Edge open{-1.f, -1.f, 1.f, .4f};
    wc::resolve(a, open, 1.f / 30.f);
    assert(open.calls == 1 && a.pose.rest());
    Edge sill{.074f, -1.f, 1.f, .2f};
    for (int i = 0; i < 10; ++i) {
        const float was = a.pose.lift;
        sill.calls = 0;
        wc::resolve(a, sill, 1.f / 30.f);
        assert(a.pose.lift >= was && a.pose.lift - was < .055f && sill.calls <= 7);
    }
    assert(a.pose.lift > sill.top && a.pose.lift < .13f && a.pose.side == 0.f);
    const auto held = a.pose;
    wc::resolve(a, open, .015f);
    // The arm may still be settling upwards. One clear frame must
    // neither lower the barrel nor move it beyond the current target.
    assert(a.pose.lift >= held.lift && a.pose.lift <= a.target.lift);
    const auto still = a.pose;
    wc::resolve(a, open, 0.f);
    assert(a.pose.lift == still.lift);
    for (int i = 0; i < 45; ++i) wc::resolve(a, open, 1.f / 30.f);
    assert(a.pose.rest());

    Edge right{.5f, -.3f, .04f, .2f};
    Edge left{.5f, -.04f, .3f, .2f};
    Edge post{.5f, -.04f, .04f, .2f};
    for (int i = 0; i < 16; ++i) wc::resolve(a, left, 1.f / 30.f);
    assert(a.pose.side < -.04f);
    for (int i = 0; i < 8; ++i) wc::resolve(a, post, 1.f / 30.f);
    assert(a.pose.side < -.04f);
    for (int i = 0; i < 16; ++i) wc::resolve(a, right, 1.f / 30.f);
    assert(a.pose.side > .04f);
    Edge wall{.8f, -2.f, 2.f, .46f};
    for (int i = 0; i < 20; ++i) wc::resolve(a, wall, 1.f / 30.f);
    assert(a.pose.tuck > .96f && std::fabs(a.pose.side) < .001f);
    assert(!wc::mayFire(a.pose, false, false));
    assert(!wc::mayFire({}, true, false));
    assert(!wc::mayFire({}, false, true));
    assert(wc::mayFire(held, false, false));
    // At 30 Hz a descending muzzle crossed the Dalian sill before
    // the critically damped arm could respond. Do not extrapolate
    // teleports, stale samples, reloads or common body translation.
    wc::History look;
    assert(!look.feeler(1,1.f/30.f,.1f,-.2f,false));
    look.advance(1,1.f/30.f,open);
    const float lead=look.feeler(2,1.f/30.f,.07f,-.24f,false);
    assert(lead>.085f && lead<=.12f);
    look.advance(2,1.f/30.f,open);
    assert(look.feeler(3,1.f/30.f,-.6f,-.5f,false)<=.12f);
    look.advance(3,1.f/30.f,open);
    assert(!look.feeler(4,1.f/30.f,-.65f,-.5f,true));
    look.advance(4,1.f/30.f,open);
    assert(!look.feeler(5,1.f/30.f,-.85f,-.5f,false));
    look.advance(5,1.f/30.f,open);
    assert(!look.feeler(9,1.f/30.f,-.95f,-.5f,false));
    look.advance(9,1.f/30.f,open);
    assert(!look.feeler(10,1.f/30.f,-1.f,.1f,false));
    // Dalian 719: the raw tip lost 12.6 cm in 6 ticks. On a
    // descending ramp the previous (render-interpolated) pose must
    // already clear the sill. Keep a bound on the motion per tick.
    wc::History ramp;
    for (unsigned i=0;i<17;++i) {
        const float h=.021f*(7.f-float(i));
        const float extra=ramp.feeler(i,1.f/30.f,h,-.5f,false);
        assert(extra<=.1551f);
        Edge ledge{extra-h,-1.f,1.f,.30f};
        ledge.down=.5f;
        ledge.pivot=.5f;
        const auto before=ramp.motion.pose;
        ramp.advance(i,1.f/30.f,ledge);
        const auto& shown=ramp.motion.pose;
        assert(!shown.tuck && !shown.side && shown.lift-before.lift<.055f);
        if (h<=0.f) assert(before.lift+.5f*(before.pull+std::sin(before.pitch))+h>0.f);
    }
    for (unsigned i=17;i<60;++i) {
        ramp.feeler(i,1.f/30.f,.1f,.1f,false);
        ramp.advance(i,1.f/30.f,open);
    }
    assert(ramp.motion.pose.rest() && !ramp.lead);
    // Dalian, aiming down past a sill. A steep angle can be brought
    // back along the barrel without snapping into a low-ready pose.
    wc::Motion low;
    Edge steep{.26f,-1.f,1.f,.4f};
    steep.down=.7f;
    for (int i=0;i<18;++i) wc::resolve(low,steep,1.f/30.f);
    assert(low.pose.pull>.16f && low.pose.lift>.12f && !low.pose.tuck);
    assert(!wc::mayFire(low.pose,false,false));
    // At full depression the rifle in the Dalian trace still cut the
    // sill after a pull. Raising the muzzle must not authorise a shot.
    wc::Motion depression;
    Edge edge{.437f,-1.f,1.f,.55f};
    edge.down=.5f;
    edge.pivot=.55f;
    for (int i=0;i<20;++i) {
        edge.calls=0;
        wc::resolve(depression,edge,1.f/30.f);
        assert(edge.calls<=7);
    }
    const auto& kept=depression.pose;
    assert(!kept.tuck && kept.pitch>.1f && kept.pitch<.75f);
    assert(!edge(kept.side,kept.lift,kept.pull,kept.pitch));
    assert(!wc::mayFire(kept,false,false));
    assert(!wc::mayFire({0,0,0,0,.2f},false,false));
    for (int i=0;i<40;++i) wc::resolve(depression,open,1.f/30.f);
    assert(kept.rest() && wc::mayFire(kept,false,false));

    // A third person rifle stays shouldered. Reserve the grip-only
    // solution for a small correction, even when pointing down steeply.
    wc::Motion braced;
    Edge window{.38f,-1.f,1.f,.55f};
    window.down=.5f;
    window.pivot=.88f;
    for (int i=0;i<24;++i) {
        window.calls=0;
        wc::resolve(braced,window,1.f/30.f,true,.63f);
        assert(window.calls<=8);
    }
    const auto& raised=braced.pose;
    assert(raised.lift<=.036f && !raised.pull && !raised.tuck);
    assert(raised.pitch>.39f && raised.pitch<.48f);
    assert(!window(0.f,raised.lift,0.f,raised.pitch));
    assert(!wc::mayFire(raised,false,false));
    for (int i=0;i<30;++i) wc::resolve(braced,wall,1.f/30.f,false,.15f);
    assert(braced.pose.tuck>.99f && !braced.pose.pitch);
    for (int i=0;i<35;++i) wc::resolve(braced,open,1.f/30.f,false,.15f);
    assert(braced.pose.rest());
    Edge small{.014f,-1.f,1.f,.1f};
    for (int i=0;i<20;++i) wc::resolve(braced,small,1.f/30.f,false,.15f);
    assert(braced.pose.lift>small.top && braced.pose.lift<=.036f);
    assert(!braced.pose.pitch && wc::mayFire(braced.pose,false,false));
    // Failed transition from the 705 video. Limit the largest change
    // from a ledge to an impenetrable wall, not just its end points.
    for (int i=0;i<24;++i) {
        const auto previous=low.pose;
        wc::resolve(low,wall,1.f/30.f);
        assert(low.pose.tuck<=1.f && low.pose.tuck-previous.tuck<.21f);
        assert(std::fabs(low.pose.lift-previous.lift)<.032f);
    }
    assert(low.pose.tuck>.99f && !low.pose.pull);
    wc::Motion slow, fast;
    for (int i = 0; i < 6; ++i) wc::resolve(slow, sill, 1.f / 30.f);
    for (int i = 0; i < 24; ++i) wc::resolve(fast, sill, 1.f / 120.f);
    assert(std::fabs(slow.pose.lift - fast.pose.lift) < .002f);
    // A real split-step trace returned to 963 after rules 964, then
    // evaluated 964 again for collisions. No second solve or reset.
    wc::History history;
    for (unsigned tick=958;tick<=963;++tick)
        history.advance(tick,1.f/30.f,wall);
    const auto at963=history.at(963).tuck;
    history.advance(964,1.f/30.f,wall);
    const auto at964=history.at(964).tuck;
    const auto middle=history.picture(964,.5f);
    assert(middle.tuck>=at963 && middle.tuck<=at964);
    assert(history.picture(963,.5f).tuck==at963);
    open.calls=0;
    assert(!history.advance(963,1.f/30.f,open) && history.at(963).tuck==at963);
    assert(!history.advance(964,1.f/30.f,open) && history.at(964).tuck==at964);
    assert(open.calls==0 && !history.expired(963));
    assert(history.expired(0) && history.expired(1000));
    assert(history.advance(1000,1.f/30.f,open) && history.at(1000).rest());
    wc::History wrap;
    wrap.advance(~0u,1.f/30.f,sill);
    assert(wrap.advance(0u,1.f/30.f,sill));
    assert(wrap.at(0u).lift>wrap.at(~0u).lift && !wrap.expired(~0u));
    std::printf("8070 marker=%.3f sill=%.4f tuck=%.3f 30/120=%.6f OK\n",
                m.z, held.lift, a.pose.tuck, std::fabs(slow.pose.lift - fast.pose.lift));
}
