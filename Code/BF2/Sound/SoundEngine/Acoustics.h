// [CHOSEN, not recovered] Ryan1490/OpenBF2#16. Shared policy, no game or OpenAL calls.
#ifndef BF2_SOUND_ACOUSTICS_H
#define BF2_SOUND_ACOUSTICS_H

#include <cmath>
#include <cstdint>

namespace dice { namespace hfe { namespace acoustics {

inline float unit(float x) { return x>0 ? (x<1 ? x : 1.0f) : 0.0f; }

inline float approach(float value, float target, float step) {
    return target>value+step ? value+step : target<value-step ? value-step : target;
}

// [CHOSEN, not recovered] #16. Only an attack that changes the envelope
// owns the diagnostic values, including throughout its release.
struct Blast {
    float level=0, peak=0, distance=0, cover=0;
    bool raise(float candidate, float meters, float protection) {
        if (!(candidate>level)) return false;
        level=peak=candidate;
        distance=meters;
        cover=protection;
        return true;
    }
    void release(float seconds) {
        level-=seconds/1.8f;
        if (!(level>0)) *this=Blast();
    }
};

struct Budget {
    unsigned used = 4;
    void begin() { used=0; }
    bool take() { if (used>=4) return false; ++used; return true; }
};

// A pooled provider keeps its reserve idle. Optional bass must leave room
// for every direct start, including the rest of the current batch.
inline unsigned directLimit(int sources,bool pooled,int reserve) {
    const int held=pooled && reserve>0 ? reserve : 0;
    return sources>held ? unsigned(sources-held) : 0;
}
inline bool layerFits(unsigned limit,unsigned playing,unsigned waiting,unsigned layers,unsigned beds=0) {
    // Beds are scheduled voices, already included in playing/waiting. Count
    // them a second time only against the shared eight optional effects.
    return layers<=8 && beds<=8-layers && playing<limit && waiting<limit-playing &&
           layers<=limit-playing-waiting;
}

// A ray grazing the aperture should lose less than its share of a solid wall.
inline float screen(unsigned hits, unsigned count, float maximum) {
    if (!count || !hits) return 0;
    const float fraction=unit(float(hits)/count);
    return unit(maximum)*fraction*fraction;
}

// Exposure is evaluated independently of the mixer's current attenuation.
inline float shock(float cover) { return 1.0f-0.90f*unit(cover); }
inline float duck(float cover) { return 1.0f-0.72f*unit(cover); }
inline float direct(float cover, bool filtered) {
    return 1.0f-(filtered ? 0.52f : 0.85f)*unit(cover);
}

// Word 1 retains the ray index and geometric contribution. Its 20-bit ticket
// addresses a bounded game-thread history. Word 2 owns the original countdown.
struct Path {
    float x,y,z; // listener
    float a,b,c; // emitter
    unsigned view;
};

// [CHOSEN, not recovered] #16. Game-thread only. Coalesce any number of
// collision changes in one conservative box. No object survives the callback.
struct Changes {
    float lo[3]={}, hi[3]={};
    bool pending=false, all=false;
    void add(float x,float y,float z,float radius) {
        const float xyz[]={x,y,z};
        if (!(radius>0) || !std::isfinite(radius+x+y+z)) all=true;
        if (!all) for (int i=0;i<3;++i) {
            if (!pending || xyz[i]-radius<lo[i]) lo[i]=xyz[i]-radius;
            if (!pending || xyz[i]+radius>hi[i]) hi[i]=xyz[i]+radius;
        }
        pending=true;
    }
    bool touches(const Path& p,float pad) const {
        if (all) return true;
        const float a[]={p.x,p.y,p.z}, b[]={p.a,p.b,p.c};
        for (int i=0;i<3;++i)
            if ((a[i]<lo[i]-pad && b[i]<lo[i]-pad) ||
                (a[i]>hi[i]+pad && b[i]>hi[i]+pad)) return false;
        return true;
    }
};
inline Changes& changes() {
    static Changes changes;
    return changes;
}

struct PathHistory {
    static constexpr unsigned capacity=1024;
    struct Entry { Path path; unsigned ticket; float pad; };
    Entry entries[capacity]={};
    unsigned serial=0;

    void invalidate(const Changes& box) {
        if (!box.pending) return;
        for (Entry& e : entries)
            if (box.touches(e.path,e.pad)) e.ticket=~0u;
    }
    unsigned remember(const Path& path,float pad=0) {
        const unsigned ticket=(++serial & 0xfffffu);
        entries[ticket%capacity]={path,ticket,pad};
        return ticket<<10;
    }

    bool matches(unsigned word,const Path& p,float distance) const {
        if (!(word&0x40000000u)) return false;
        const unsigned ticket=(word>>10)&0xfffffu;
        const Entry& e=entries[ticket%capacity];
        const Path& old=e.path;
        if (e.ticket!=ticket || old.view!=p.view) return false;
        // Anchor both ends at the last measurement. Jitter at cell edges no
        // longer forces early renewals. A sequence of small moves still adds up.
        const float ear=2.0f+4.0f*unit(distance/200.0f);
        const float source=2.0f+46.0f*unit(distance/400.0f);
        const float dx=p.x-old.x, dy=p.y-old.y, dz=p.z-old.z;
        const float da=p.a-old.a, db=p.b-old.b, dc=p.c-old.c;
        return dx*dx+dy*dy+dz*dz<=ear*ear && da*da+db*db+dc*dc<=source*source;
    }
};
inline unsigned tag(unsigned key,float cover,unsigned ray,bool opening=false) {
    return (opening ? 0xc0000000u : 0x40000000u) | key |
           (static_cast<unsigned>(unit(cover)*255+0.5f)<<2) | (ray&3);
}
// [CHOSEN, not recovered] #16. Only mixed clear/blocked measurements.
inline float edgeGain(unsigned word,float screened,float amount) {
    return (word&0xc0000000u)==0xc0000000u ? 0.104f*unit(screened)*unit(amount) : 0;
}
// Project two facade axes onto the emitter bearing. Fade vertically and nearby.
inline int facadeLoss(float axis,float diagonal,float x,float y,float z) {
    const float d2=x*x+y*y+z*z;
    if (!(d2>0)) return 0;
    const float across=-(axis*(x*x-z*z)+diagonal*2*x*z);
    return static_cast<int>(300*unit(across/(d2<4 ? 4 : d2)));
}
inline float wall(unsigned word,float fallback) {
    return (word&0x40000000u) ? ((word>>2)&255)/255.0f : unit(fallback);
}

// One of eight horizontal sectors per audio tick. Opposing facades give more return
// than a single passing object. No roof or indoor state is inferred from this value.
// [CHOSEN, not recovered] #16. Short first-order return from the same
// lateral probes as Room. Do not extrapolate a wall across a whole street.
struct Point {
    float x,y,z;
    Point operator-(Point b) const { return {x-b.x,y-b.y,z-b.z}; }
    Point operator+(Point b) const { return {x+b.x,y+b.y,z+b.z}; }
    Point operator*(float v) const { return {x*v,y*v,z*v}; }
    float dot(Point b) const { return x*b.x+y*b.y+z*b.z; }
    float length2() const { return dot(*this); }
};
struct Bounce {
    Point image={};
    float extra=0, gain=0;
    int lead(int rate,float pitch) const {
        return extra>0 && extra<=48 && rate>=8000 && rate<=48000 && pitch>=0.3f && pitch<=2
             ? int(extra*rate*pitch/343.0f+0.5f) : 0;
    }
};
struct Survey {
    struct Plane { Point ear,hit,normal; };
    Plane planes[8]={};
    void record(unsigned i,Point ear,Point hit,Point normal) {
        if (i>=8) return;
        planes[i]=Plane{};
        const float sq=normal.length2();
        if (!(sq>0.01f && sq<100.0f)) return;
        normal=normal*(1/std::sqrt(sq));
        if (std::fabs(normal.y)>0.45f) return;
        if ((ear-hit).dot(normal)<0) normal=normal*(-1);
        planes[i]={ear,hit,normal};
    }
    Bounce first(Point ear,Point source) const {
        Bounce best;
        const float direct=std::sqrt((source-ear).length2());
        if (!(direct>=1 && direct<=90)) return best;
        for (const Plane& p:planes) {
            if ((p.ear-ear).length2()>4) continue;
            const float a=(ear-p.hit).dot(p.normal), b=(source-p.hit).dot(p.normal);
            if (!(a>=1 && a<=24 && b>0.5f)) continue;
            const Point image=source-p.normal*(2*b);
            const Point path=image-ear;
            const Point contact=ear+path*(a/(a+b));
            if ((contact-p.hit).length2()>36) continue;
            const float distance=std::sqrt(path.length2());
            const float extra=distance-direct;
            if (!(extra>2 && extra<=48) || (best.gain && extra>=best.extra)) continue;
            best={image,extra,0.14f*unit((a+b)/distance)};
        }
        return best;
    }
};
inline void soften(const short* in,short* out,int frames,int rate) {
    float low=0;
    const float k=10000.0f/(rate+10000.0f);
    for (int i=0;i<frames;++i) {
        low+=k*(in[i]-low);
        out[i]=static_cast<short>(low*unit(float(frames-i-1)*3/frames));
    }
}

struct Room {
    float sectors[8]={};
    unsigned next=0;
    bool complete=false;
    float level=0;
    float axis(unsigned i) const {
        return 0.5f*(sectors[i]+sectors[i+4]-sectors[i+2]-sectors[i+6]);
    }
    float enclosure() const {
        float total=0;
        for (int i=0;i<4;++i) {
            float a=sectors[i], b=sectors[i+4];
            total+=0.25f*(a+b)+0.5f*(a<b ? a : b);
        }
        return total*0.25f;
    }
    void observe(float strength) {
        sectors[next]=unit(strength);
        next=(next+1)%8;
        if (!next) complete=true;
        level=approach(level,0.22f*enclosure(),0.012f);
    }
};

} } }
#endif
