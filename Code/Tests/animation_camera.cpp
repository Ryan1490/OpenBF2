// [CHOSEN, not recovered] Ryan1490/OpenBF2#12
#include "../BF2/Game/Objects/Base/ChaseClearance.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

// [TEMP] Local chase, same geometry as the close wall and vehicle replays.
static bool closeViews(int hz) {
    using namespace chaseclear;
    const float dt=1.f/hz;
    for (bool mounted : {false,true}) for (float sign : {-1.f,1.f}) {
        State s{};
        int calls=0;
        const Point boom={0,0,sign*(mounted?15.f:6.f)};
        float wall=30, ceiling=20;
        bool canopy=false;
        const auto ray=[&](Point p,Point d) {
            ++calls;
            float t=1;
            if (sign*d.z>0) t=(wall-sign*p.z)/(sign*d.z);
            if (d.y>0) {
                const float roof=(ceiling-p.y)/d.y;
                if (roof<t) t=roof;
                if (canopy && d.z!=0 && d.x>.06f) t=.4f;
            }
            return t>1 ? 1.f : t;
        };
        auto view=[&](bool prone=false) {
            calls=0;
            const float f=s.limit(boom,dt,ray,prone,mounted);
            Point eye=s.frame(boom,f,dt,ray,prone,mounted);
            assert(calls<=(mounted?17:18)+(s.retried?8:0));
            assert(eye.z*sign>0 && eye.z*sign<wall && eye.y<ceiling);
            assert(std::fabs(eye.x)<.001f);
            return eye;
        };
        assert(view().z==boom.z && calls==9);
        wall=mounted?1.4f:.643f;
        Point close=view();
        if (close.y>dt*(mounted?12.f:7.f)+.001f) {
            std::printf("instant lift %.3f m at %d Hz\n",close.y,hz);
            return false;
        }
        for (int j=0;j<hz;++j) {
            const Point next=view();
            assert(next.y>=close.y && next.y-close.y<=dt*(mounted?12.f:7.f)+.001f);
            close=next;
        }
        assert(close.y>(mounted?3.f:1.75f));
        assert(std::fabs(close.z-sign*(wall-(mounted?.22f:.12f)))<.001f);
        for (int j=0;j<hz;++j) {
            wall=(j%(hz/10)==0) ? (mounted?1.4f:.643f) : 30;
            const Point held=view();
            assert(std::fabs(held.y-close.y)<.001f && std::fabs(held.z-close.z)<.001f);
        }
        ceiling=.78f;
        wall=mounted?1.4f:.643f;
        const Point low=view();
        assert(low.y>0 && low.y<.7f);
        ceiling=20;
        canopy=true;
        assert(view().y==0); // near-plane corner blocked, keep original safe segment
        canopy=false;
        for (int j=0;j<hz/12;++j) assert(view().y==0);
        for (int j=0;j<hz/12;++j) view();
        const Point rising=view();
        assert(rising.y>0 && rising.y<close.y);
        for (int i=0;i<hz;++i) view(!mounted);
        assert(view(!mounted).y>1.3f);
        wall=30;
        for (int i=0;i<2*hz;++i) view();
        const Point clear=view();
        assert(clear.z==boom.z && clear.y==0);
    }
    return true;
}
static void partialCover(int hz) {
    using namespace chaseclear;
    const Point boom={0,0,6};
    State s{};
    const float dt=1.f/hz;
    // A close hull occludes one lower corner once the raised view
    // crosses its edge. Previously this repeatedly dropped 63 cm.
    bool solid=false;
    const auto hull=[&](Point p,Point d) {
        if (d.y>0 && d.x>.05f && (solid || d.y>.57f)) return .92f;
        return d.z>0 ? (.57f-p.z)/d.z : 1.f;
    };
    float last=0;
    for (int j=0;j<hz*2;++j) {
        const float elapsed=j==1?.18f:dt;
        const float fraction=s.limit(boom,elapsed,hull);
        const auto eye=s.frame(boom,fraction,elapsed,hull,false,false);
        assert(eye.y-last<=7.f/30+.001f);
        assert(last-eye.y<.03f);
        last=eye.y;
    }
    assert(last>.30f && last<.58f);
    solid=true;
    assert(s.frame(boom,s.limit(boom,dt,hull),dt,hull,false,false).y==0);
    State gap{};
    const auto wall=[](Point,Point d) { return d.z>0 ? .9f/d.z : 1.f; };
    const auto clear=[](Point,Point) { return 1.f; };
    const auto first=gap.frame(boom,gap.limit(boom,dt,wall),dt,wall,false,false);
    for (int j=0;j<hz/5;++j) {
        const auto held=gap.frame(boom,gap.limit(boom,dt,clear),dt,clear,false,false);
        assert(held.y<=first.y+.001f);
    }
}
static void releasePastRoof(int hz) {
    using namespace chaseclear;
    const Point boom={0,0,6};
    const float dt=1.f/hz;
    for (bool sweep : {false,true}) {
        State s{};
        bool turning=false, obstruction=true;
        const auto ray=[&](Point p,Point d) {
            if (!turning) return d.z>0 ? .8f/d.z : 1.f;
            if (obstruction && d.y>.5f) {
                if (sweep && !d.z && p.z>.78f) return .01f;
                if (!sweep && d.z>.78f && d.x>.05f) return .91f;
            }
            return 1.f;
        };
        auto view=[&](){return s.frame(boom,s.limit(boom,dt,ray),dt,ray,false,false);};
        for (int j=0;j<hz;++j) view();
        assert(s.lift>2.f);
        turning=true;
        bool recovered=false;
        for (int j=0;j<2*hz;++j) {
            const float last=s.lift;
            const auto eye=view();
            if (s.tucked) recovered=true;
            assert(last-eye.y<7.f*dt+.02f);
            assert(std::fabs(eye.z-s.distance)<.001f);
        }
        assert(recovered && !s.constrained && s.lift==0);
    }
}
static void thinObjects(int hz) {
    using namespace chaseclear;
    const Point boom={0,0,6};
    const float dt=1.f/hz;
    for (bool mounted : {false,true}) for (bool post : {false,true}) {
        State s{};
        int rail=0,wall=0;
        const void* owner=&rail;
        bool behind=false;
        float offset=0, depth=.06f, start=2.f;
        const auto ray=[&](Point p,Point d) -> Hit {
            if (std::fabs((post?p.x:p.y)-offset)>.032f) return 1.f;
            if (d.z<0 && behind) return { (4.f-p.z)/d.z,&wall };
            const float edge=d.z>0 ? start : start+depth;
            return {(edge-p.z)/d.z,owner};
        };
        for (int j=0;j<hz;++j) {
            offset=j%3==0 ? 0.f : j%3==1 ? (post?.14f:.09f) : 1.f;
            assert(s.limit(boom,dt,ray,false,mounted)==1);
            assert(!s.constrained && !s.lift);
        }
        offset=0;
        for (int mode=0;mode<5;++mode) {
            s={};
            owner=mode==0 ? nullptr : &rail;
            behind=mode==1;
            depth=mode==2 ? .4f : .06f;
            start=mode==3 ? 5.85f : mode==4 ? .12f : 2.f;
            assert(s.limit(boom,dt,ray,false,mounted)<start/6.f);
        }
    }
}
int main() {
    using namespace chaseclear;
    {
        const Point boom={0,0,6};
        State s{};
        const auto corner=[](Point p,Point){return p.x>.1f && p.y>.06f?.32f:1.f;};
        if (s.limit(boom,0,corner)>.32f) { std::puts("infantry corner missed"); return 2; }
        for (bool roof : {false,true}) {
            s={};
            const auto nearWall=[&](Point p,Point d) {
                float t=1;
                if (d.z>0 && p.z+d.z>.25f) t=(.25f-p.z)/d.z;
                if (roof && d.y>0 && p.y+d.y>.36f) t=std::fmin(t,(.36f-p.y)/d.y);
                return t;
            };
            const auto eye=s.frame(boom,s.limit(boom,0,nearWall),0,nearWall,false,false);
            if (eye.z>=.25f || (roof ? eye.y>.25f : eye.y<.55f)) return 3;
        }
    }
    for (int hz : {30,60,144,165}) {
        if (!closeViews(hz)) return 1;
        thinObjects(hz);
        partialCover(hz);
        releasePastRoof(hz);
        State s{};
        int calls=0;
        const auto free=[](Point,Point){return 1.f;};
        const auto wall=[&](Point p,Point d){
            ++calls;
            return (1.f-p.z-.5f*p.x)/(d.z+.5f*d.x);
        };
        const Point eye={0,0,6};
        const float dt=1.f/hz;
        assert(s.limit(eye,dt,free)==1.f);
        float hit=s.limit(eye,dt,wall);
        assert(hit*6<.87f && hit*6>.6f && calls==9);
        float first=s.limit(eye,dt,free);
        assert(first==hit);
        // Brief gaps between posts must not pump the camera in and out.
        for (int i=0;i<hz;++i) {
            if (i%(hz/10)==0) assert(s.limit(eye,dt,wall)==hit);
            else assert(s.limit(eye,dt,free)==hit);
        }
        assert(s.limit(eye,0,free)==hit);
        for (int i=0;i<hz/3;++i) s.limit(eye,dt,free);
        assert(s.distance>2.f && s.distance<5.9f);
        for (int i=1;i<hz;++i) s.limit(eye,dt,free);
        assert(s.distance>5.99f);
        const auto edge=[](Point p,Point){return p.y<-.05f?.35f:1.f;};
        assert(s.limit(eye,dt,edge)<.35f);
        assert(s.limit({0,0,0},dt,free)==1.f);
        assert(s.limit({0,0,-6},dt,free)==1.f);
        assert(s.limit(eye,dt,[](Point,Point){return .01f;})<.01f);
        const auto rail=[](Point p,Point){return p.y<-.4f?.38f:1.f;};
        State foot{};
        assert(foot.limit(eye,dt,rail)==1);
        assert(foot.limit(eye,dt,rail,true)<.38f);
        assert(foot.limit(eye,.4f,free,true)==1);
        // Native distance remains responsive unless actually constrained.
        State driver{};
        const auto corner=[](Point p,Point){return p.y>.1f && p.x>.2f?.5f:1.f;};
        assert(driver.limit(eye,dt,corner)==1);
        assert(driver.limit({0,0,12},dt,free,false,true)==1);
        assert(driver.limit(eye,dt,corner,false,true)<.48f);
        const auto closer=[](Point,Point){return .20f;};
        assert(driver.limit(eye,dt,closer,false,true)<.18f);
        assert(driver.limit({0,0,.7f},dt,free,false,true)==1.f);
        assert(driver.limit({0,0,-12},dt,free,false,true)==1.f);
        assert(driver.limit({0,0,-12},dt,corner,false,true)<.5f);
        for (int i=0;i<hz;++i) driver.limit({0,0,-12},dt,free,false,true);
        assert(driver.distance>11.99f);
    }
    std::puts("3P wall thin rail post vehicle depth gaps prone corners reverse bounded lift ceiling return 30/60/144/165 OK");
}
