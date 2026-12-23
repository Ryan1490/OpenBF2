// [CHOSEN, not recovered] Ryan1490/OpenBF2#16. Shared policy, no game or OpenAL calls.
#ifndef BF2_SOUND_ACOUSTICS_H
#define BF2_SOUND_ACOUSTICS_H

#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace dice { namespace hfe { namespace acoustics {

inline float unit(float x) { return x>0 ? (x<1 ? x : 1.0f) : 0.0f; }

inline float approach(float value, float target, float step) {
    return target>value+step ? value+step : target<value-step ? value-step : target;
}

struct Budget {
    unsigned used = 4;
    void begin() { used=0; }
    bool take() { if (used>=4) return false; ++used; return true; }
};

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

// Sound user word 1 retains the original two ray-index bits. The other bits form a
// short-lived location fingerprint and the geometric contribution before weather.
// Word 2 still holds the full obstruction and countdown. Neither word owns a pointer.
inline unsigned location(float x,float y,float z,float a,float b,float c,unsigned view) {
    unsigned h=view;
    for (float v : {x,y,z,a,b,c}) {
        const float safe=std::fabs(v)<1.0e8f ? v : 0;
        h=(h ^ static_cast<unsigned>(static_cast<int>(std::floor(safe*0.5f))))*16777619u;
    }
    return ((h^(h>>19))&0x7ffffu)<<10;
}
inline unsigned tag(unsigned key,float cover,unsigned ray) {
    return 0x40000000u | key | (static_cast<unsigned>(unit(cover)*255+0.5f)<<2) | (ray&3);
}
inline bool matches(unsigned word,unsigned key) { return (word&0x7ffffc00u)==(0x40000000u|key); }
inline float wall(unsigned word,float fallback) {
    return (word&0x40000000u) ? ((word>>2)&255)/255.0f : unit(fallback);
}

// One of eight horizontal sectors per audio tick. Opposing facades give more return
// than a single passing object. No roof or indoor state is inferred from this value.
struct Room {
    float sectors[8]={};
    unsigned next=0;
    float level=0;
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
        level=approach(level,0.22f*enclosure(),0.012f);
    }
};

} } }
#endif
