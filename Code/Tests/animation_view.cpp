// [CHOSEN, not recovered] Ryan1490/OpenBF2#19
#include "../BF2/Game/Objects/Game/FirstPersonMotion.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <initializer_list>

using namespace dice::hfe::firstview;

static void neutral(const Output& o) {
    assert(!o.roll && !o.x && !o.y && !o.z);
}
static void bounded(const Output& o) {
    assert(std::fabs(o.roll)<=3.5f && std::fabs(o.x)<=.0101f &&
           std::fabs(o.y)<=.0101f && std::fabs(o.z)<=.0081f);
}
struct Run {
    State state{};
    Input in{};
    Tuning tune{1,1,1};
    float m[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 1000,30,5000,1};
    float dt;
    explicit Run(int hz):dt(1.f/hz) {
        in.owner=this; in.camera=m; in.item=&in; in.health=1;
        neutral(frame());
    }
    void yaw(float angle) {
        m[0]=m[10]=std::cos(angle);
        m[8]=std::sin(angle); m[2]=-m[8];
    }
    Output frame() {
        const Output o=state.step(in,m,dt,tune);
        bounded(o);
        return o;
    }
};
static Output pivot(int hz) {
    Run run(hz);
    Output turn{};
    for (int i=1;i<=hz;++i) {
        run.yaw(1.5f*i/hz);
        turn=run.frame();
    }
    assert(turn.x>.001f && std::fabs(turn.roll)>.04f);
    float world[16],weapon[16];
    std::memcpy(world,run.m,sizeof world);
    rollView(world,turn.roll);
    for (int k=8;k<16;++k) assert(world[k]==run.m[k]); // bore and eye
    assert(std::fabs(world[0]*world[0]+world[1]*world[1]+world[2]*world[2]-1)<.00001f);
    assert(makeWeaponView(world,weapon,turn));
    assert(std::memcmp(world,weapon,12*sizeof(float))==0);
    assert(weapon[12]!=world[12] || weapon[14]!=world[14]);
    for (int i=0;i<hz/2;++i) {
        run.yaw(1.5f-2.f*(i+1)/hz);
        turn=run.frame();
    }
    assert(turn.x<-.001f);
    run.in.zoom=true;
    neutral(run.frame());
    run.yaw(2.f);
    neutral(run.frame());
    run.in.zoom=false;
    assert(std::fabs(run.frame().x)<.00001f);
    return turn;
}
// The same single input packet can land in a short or a long frame.
static float flick(int hz) {
    Run run(hz);
    run.yaw(.43f);
    Output o{};
    for (int i=0;i<hz/12;++i) o=run.frame();
    assert(o.x>.003f && o.x<.007f);
    return o.x;
}
static void viewLifetime() {
    // BF2Engine updates the soldier, then configures both views, and
    // finally draws the body. A sample is valid for one render only.
    Local frame{};
    int soldier=0,camera=0,other=0;
    frame.in.owner=&soldier;
    frame.in.camera=&camera;
    frame.fresh=true;
    frame.begin();
    frame.requested=frame.observed=&camera;
    assert(frame.consume(&soldier));
    frame.state.owner=&soldier;
    frame.out.x=.005f;
    frame.end();
    assert(frame.state.owner==&soldier && !frame.fresh && !frame.requested);
    neutral(frame.out);
    frame.begin();
    frame.requested=frame.observed=&camera;
    assert(!frame.consume(&soldier) && !frame.state.owner);
    frame.end();
    for (int i=0;i<3;++i) {
        frame.fresh=true;
        frame.begin();
        frame.requested=&camera;
        frame.observed=i==0?nullptr:i==1?&other:&camera;
        assert(!frame.consume(i==2?&other:&soldier));
        frame.end();
    }
    frame.fresh=true;
    frame.state.owner=&soldier;
    frame.begin();
    frame.end(); // playback skipped the human camera
    assert(!frame.fresh && !frame.state.owner);
}
static void weaponPrecision() {
    Run run(60);
    run.m[12]=8192.f;
    float weapon[16]{};
    const Output tail{0,.000003f,0,0};
    assert(!makeWeaponView(run.m,weapon,tail));
    assert(!makeWeaponView(run.m,run.m,tail));
    assert(!makeWeaponView(run.m,weapon,{}));
    // The same impulse still matters near the origin. Do not dead-zone it.
    run.m[12]=0;
    assert(makeWeaponView(run.m,weapon,tail) && weapon[12]==tail.x);
    run.m[12]=8192.f;
    assert(makeWeaponView(run.m,weapon,{0,.005f,0,0}));
    assert(weapon[12]>run.m[12] && run.m[12]==8192.f);
    assert(makeWeaponView(run.m,weapon,{0,tail.x,.002f,0}));
    assert(weapon[12]==run.m[12] && weapon[13]>run.m[13]);
}
int main() {
    weaponPrecision();
    viewLifetime();
    assert(std::fabs(flick(60)-flick(240))<.00075f);
    const Output ref=pivot(60);
    for (int hz:{30,60,144,240}) {
        const Output turn=pivot(hz);
        assert(std::fabs(turn.x-ref.x)<.00012f && std::fabs(turn.roll-ref.roll)<.01f);
        // Verify each channel independently, including rejection of
        // unsupported views and returning to the same address after reuse.
        Run event(hz);
        event.in.health=.5f;
        float hitOnly=0;
        for (int i=0;i<hz/5;++i) {
            float a=std::fabs(event.frame().roll);
            if (a>hitOnly) hitOnly=a;
        }
        assert(hitOnly>.35f);
        event.in.owner=nullptr; neutral(event.frame());
        event.in.owner=&event; neutral(event.frame());
        event.in.pose=99; neutral(event.frame());
        event.in.pose=0; neutral(event.frame());
        event.in.item=nullptr; neutral(event.frame());
        event.in.speed=6;
        for (int i=0;i<hz;++i) {
            Output o=event.frame();
            assert(!o.x && !o.y && !o.z);
        }
        event.in.item=&event; neutral(event.frame());
        event.tune={0,0,1};
        event.in.nativeRoll=1;
        event.yaw(.25f);
        assert(!event.frame().roll);
        event.in.zoom=true;
        neutral(event.frame());
        Run r(hz);
        r.in.speed=7; r.in.side=.6f; r.in.forward=.8f;
        float high=0,low=0;
        for (int i=0;i<2*hz;++i) {
            r.in.phase=float(i%hz)/hz;
            Output o=r.frame();
            if (o.roll>high) high=o.roll;
            if (o.roll<low) low=o.roll;
        }
        assert(high-low>.28f);
        r.in.speed=0;
        Output idle{};
        for (int i=0;i<hz;++i) idle=r.frame();
        assert(std::fabs(idle.x)+std::fabs(idle.y)+std::fabs(idle.z)<.00001f);
        assert(std::fabs(idle.roll)<.04f);
        r.in.air=true; r.in.vertical=-5;
        for (int i=0;i<hz/4;++i) r.frame();
        r.in.vertical=0; r.in.air=false;
        assert(r.frame().y>.00005f);
        r.in.pose=2;
        r.frame();
        r.in.item=&r;
        neutral(r.frame());
        r.in.nativeRoll=1.5f;
        Output shock=r.frame();
        assert(shock.roll<-.25f);
        r.in.nativeRoll=0; r.in.health=.55f;
        float hit=0;
        for (int i=0;i<hz/3;++i) {
            float h=std::fabs(r.frame().roll);
            if (h>hit) hit=h;
        }
        assert(hit>.1f);
        r.tune={0,0,0};
        r.in.speed=5; r.in.nativeRoll=.6f;
        neutral(r.frame());
        r.tune={1,1,1};
        r.m[12]+=20;
        neutral(r.frame());
        r.in.camera=&r.dt;
        neutral(r.frame());
        r.dt=0; neutral(r.frame());
        r.dt=.3f; neutral(r.frame());
        r.dt=1.f/hz;
        r.in.speed=std::numeric_limits<float>::quiet_NaN();
        neutral(r.frame());
        r.in.speed=4;
        neutral(r.frame());
        for (int i=0;i<3000;++i) {
            r.dt=(i%2?.006f:.029f);
            r.yaw(i*.1f);
            r.in.nativeRoll=2.f*std::sin(.1f*i);
            r.in.pose=(i/35)%3;
            r.in.health=(i%100)*.01f;
            if (i%37==0) r.in.zoom=!r.in.zoom;
            const auto o=r.frame();
            if (r.in.zoom) neutral(o);
        }
    }
    std::puts("OK animation_view: 30/60/144/240 Hz, pivots, stride, stop, ADS, landing, shake, reset, jitter");
}
