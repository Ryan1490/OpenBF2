#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Presentation only.
// Units: seconds, m/s, fractions of one stride, degrees of roll, metres.
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dice { namespace hfe { namespace firstview {

inline float clamp(float x,float limit) {
    return x<-limit ? -limit : x>limit ? limit : x;
}
inline float percent(const char* key) {
    const char* p=std::getenv(key);
    if (!p || !*p) return 1;
    unsigned n=0;
    for (;*p;++p) {
        if (*p<'0' || *p>'9') return 1;
        n=10*n+unsigned(*p-'0');
        if (n>100) return 1;
    }
    return .01f*n;
}
struct Tuning { float head,shake,weapon; };
inline bool enabled() {
    static const bool on=[] {
        const char* s=std::getenv("BF2_ANIM_VIEW");
        return s && std::strcmp(s,"1")==0;
    }();
    return on;
}
inline const Tuning& tuning() {
    static const Tuning settings={percent("BF2_HEAD_MOTION"),percent("BF2_VIEW_SHAKE"),
                                  percent("BF2_WEAPON_INERTIA")};
    return settings;
}
struct Input {
    const void* owner=nullptr;
    const void* camera=nullptr;
    const void* item=nullptr;
    float speed=0,side=0,forward=0,vertical=0;
    float phase=-1,health=-1,nativeRoll=0;
    unsigned pose=0;
    bool air=false,zoom=false,reload=false;
};
struct Output { float roll,x,y,z; };

// Same sign and row layout as Mat4::setRotateZDeg. Never move the eye,
// rotate forward or feed anything back into Camera::getTransformation.
inline void rollView(float* m,float degrees) {
    if (!degrees) return;
    const float a=degrees*.01745329252f, s=std::sin(a), c=std::cos(a);
    for (int i=0;i<3;++i) {
        const float right=m[i],up=m[i+4];
        m[i]=c*right-s*up;
        m[i+4]=s*right+c*up;
    }
}
inline bool makeWeaponView(const float* src,float* dst,const Output& o) {
    if (!src || !dst || src==dst || (!o.x && !o.y && !o.z)) return false;
    std::memcpy(dst,src,16*sizeof(float));
    for (int i=0;i<3;++i)
        dst[12+i]+=o.x*src[i]+o.y*src[4+i]+o.z*src[8+i];
    // At large world coordinates a settling spring can be smaller than
    // one float step. Only override the view for a representable shift.
    return dst[12]!=src[12] || dst[13]!=src[13] || dst[14]!=src[14];
}

// A critically damped spring with the exact solution for a constant
// target. Use velocity impulses for a landing, posture change or hit.
struct Spring {
    float x=0,v=0;
    float step(float target,float w,float dt,float decay) {
        const float d=x-target, b=(v+w*d)*dt;
        v=(v-w*b)*decay;
        x=target+(d+b)*decay;
        if (std::fabs(x)<1.e-8f && std::fabs(v)<1.e-7f) x=v=0;
        return x;
    }
};

struct State {
    const void *owner=nullptr,*camera=nullptr,*item=nullptr;
    float last[16]{};
    float health=-1,fall=0,clock=0,phase=0,shake=0;
    unsigned pose=0;
    bool air=false;
    Spring head{},lateral{},lift{},depth{},impact{};

    Output step(const Input& in,const float* m,float dt,Tuning t) {
        if (!in.owner || !in.camera || !m || !(dt>=.00001f && dt<=.1f &&
            in.speed>=0 && in.speed<100 && std::fabs(in.side)<=1.01f &&
            std::fabs(in.forward)<=1.01f && std::fabs(in.vertical)<100 &&
            in.phase>=-1 && in.phase<=1 && in.pose<=2 &&
            std::fabs(in.nativeRoll)<90 && in.health>=-1 && in.health<=1)) {
            *this={}; return {};
        }
        float distance=0;
        for (int i=0;i<3;++i) {
            if (!(std::fabs(m[i])<1.01f && std::fabs(m[4+i])<1.01f &&
                  std::fabs(m[8+i])<1.01f && std::fabs(m[12+i])<1.e6f)) {
                *this={}; return {};
            }
            const float d=m[12+i]-last[12+i];
            distance+=d*d;
        }
        if (owner!=in.owner || camera!=in.camera || item!=in.item ||
            distance>9 || in.zoom) {
            *this={};
            if (!in.zoom) {
                owner=in.owner; camera=in.camera; item=in.item;
                std::memcpy(last,m,sizeof last);
                health=in.health; pose=in.pose; air=in.air;
                if (in.phase>=0) phase=in.phase;
            }
            return {};
        }

        // Relative rotation of the native forward vector, independent of
        // yaw wrap, camera recoil roll and the angle near vertical aim.
        float yaw=0,pitch=0;
        for (int i=0;i<3;++i) {
            const float delta=m[8+i]-last[8+i];
            yaw+=delta*last[i];
            pitch+=delta*last[4+i];
        }
        std::memcpy(last,m,sizeof last);
        // Limit the angle of a packet before dividing by frame time.
        // Clipping the rate instead erases short flicks at high frame rates.
        yaw=clamp(yaw,.35f)/dt; pitch=clamp(pitch,.35f)/dt;

        const float stance=in.pose==2?.27f:in.pose==1?.65f:1.f;
        const float speed=in.air || in.speed<.12f ? 0 : clamp(in.speed/6.f,1)*stance;
        // A missing third-person cycle (custom rig) uses distance cadence.
        if (in.phase>=0 && speed>0) phase=in.phase;
        else if (speed>0) phase+=dt*(.65f+.19f*in.speed);
        phase-=std::floor(phase);
        clock+=dt;
        if (clock>=4.f) clock-=4.f;
        const float stride=std::sin(6.2831853f*phase);
        const float stepWave=std::cos(12.5663706f*phase);
        const float breath=.026f*std::sin(1.5707963f*clock);

        if (in.air && -in.vertical>fall) fall=-in.vertical;
        if (air && !in.air) {
            const float amount=clamp(fall/4.f,1);
            lift.v+=.31f*amount;
            impact.v+=12*amount;
            fall=0;
        }
        if (in.pose!=pose) lift.v+=in.pose>pose?.16f:-.16f;
        if (in.health>=0 && health>in.health)
            impact.v-=34*clamp((health-in.health)*3.f,1);
        impact.v=clamp(impact.v,40);
        lift.v=clamp(lift.v,.45f);
        health=in.health; air=in.air; pose=in.pose;

        const float decay=std::exp(-22.f*dt);
        const float flinch=impact.step(0,22.f,dt,decay);
        const float bob=head.step(speed*(.36f*stride+.21f*in.side)+.061f*yaw*stance+
                                  breath*stance*(1-speed),16.f,dt,std::exp(-16.f*dt));
        // Replace a share of the existing shake, never the recoil term.
        shake+=(clamp(in.nativeRoll,2.f)-shake)*(1-std::exp(-31.f*dt));
        const float correction=clamp(.78f*shake-in.nativeRoll,2.1f);
        Output out{};
        out.roll=clamp(bob,.72f)*t.head+
                 (correction+clamp(flinch,.65f))*t.shake;
        const float weight=in.reload?.35f:1.f;
        const float x=lateral.step(weight*(.0018f*yaw+speed*(.003f*in.side+.0024f*stride)),
                                   22.f,dt,decay);
        const float y=lift.step(weight*(.00155f*pitch+speed*(.0028f*stepWave+.0015f)),
                                22.f,dt,decay);
        const float z=depth.step(weight*.0045f*speed*in.forward,22.f,dt,decay);
        if (in.item) {
            out.x=t.weapon*clamp(x,.010f);
            out.y=t.weapon*clamp(y+.003f*flinch*t.shake,.010f);
            out.z=t.weapon*clamp(z,.008f);
        }
        return out;
    }
};

// One local player. The client publishes the sample during frame update,
// consumes it at most once and exposes only a copy of the secondary view.
struct Local {
    Input in{};
    State state{};
    const void* moving=nullptr;
    const void* requested=nullptr;
    const void* observed=nullptr;
    Output out{};
    bool fresh=false;
    void forget(const void* owner) {
        if (in.owner==owner || moving==owner || state.owner==owner) *this={};
    }
    void begin() { out={}; requested=observed=nullptr; }
    bool consume(const void* owner) {
        const bool valid=fresh && owner && owner==in.owner &&
                         requested && requested==observed && requested==in.camera;
        requested=nullptr;
        fresh=false;
        if (!valid) { state={}; out={}; }
        return valid;
    }
    void end() {
        // A demo or a missing camera can bypass composition entirely.
        if (fresh || !observed) state={};
        fresh=false;
        moving=nullptr;
        begin();
    }
};
inline Local& local() {
    static thread_local Local value{};
    return value;
}

}}}
