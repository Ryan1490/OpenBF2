#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Private client/renderer
// contract. No changes to shared game objects or mesh layouts.
#include "LocomotionGraph.h"
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dice { namespace hfe { namespace hybrid {
inline bool enabled() {
    static const bool on=[] {
        const char* value=std::getenv("BF2_ANIM_BODY1P");
        return value && std::strcmp(value,"1")==0;
    }();
    return on;
}
struct Packet {
    void* body;
    void* kit;
    int kitGeom;
    const void* transforms;
    unsigned pose;
    float phase;
};
struct Motion { float x,z,speed; };
struct Selection { unsigned gait,primary,secondary; float side; };
inline Selection select(unsigned pose,locomotion::Gait state,Motion v) {
    const bool moving=state!=locomotion::Idle;
    const unsigned gait=pose==2 ? (moving?7:6) : pose==1 ? (moving?5:4) : unsigned(state);
    // Keep quantization noise near the axes from creating a new crossfade.
    if (std::fabs(v.x)<.035f) v.x=0;
    if (std::fabs(v.z)<.035f) v.z=0;
    const float x=std::fabs(v.x), z=std::fabs(v.z);
    const float side=moving && x+z>.001f ? x/(x+z) : 0;
    return {gait,moving && v.z<0?1u:0u,v.x>0?2u:3u,side};
}
// Reject unfamiliar vertex encodings even if the total stride happens to match.
inline bool format(const void* data,unsigned count) {
    const unsigned short layout[][4]={{0,0,2,0},{0,12,2,3},{0,24,0,1},{0,28,4,2},
                                      {0,32,1,5},{0,40,2,6},{255,0,17,0}};
    return data && count==7 && std::memcmp(data,layout,sizeof(layout))==0;
}
inline const void*& staged() {
    static thread_local const void* mesh=nullptr;
    return mesh;
}
// Per vertex: -1 rejects a malformed mesh, 0 drops this triangle, 1 retains it.
// Both influences must be known, even when the smaller weight is zero.
template<class Parts>
inline int corner(const unsigned char* vertex,const Parts& parts) {
    float weight;
    std::memcpy(&weight,vertex+24,4);
    const unsigned a=vertex[28],b=vertex[29];
    if (!(weight>=0 && weight<=1) || a>=parts.size() || b>=parts.size()) return -1;
    const bool first=unsigned(parts[a].partId)<=13,second=unsigned(parts[b].partId)<=13;
    return (first || weight<.2f) && (second || weight>.8f);
}
inline bool range(unsigned start,unsigned length,unsigned size) {
    return start<=size && length<=size-start;
}
// Clearance is measured in soldier space. Move only the render copy,
// including the equipment. Neither camera pitch nor actual origin changes.
inline float clearance(float eye,float pelvis,float spine,float chest) {
    float shift=pelvis+.26f-eye;
    if (spine+.32f-eye>shift) shift=spine+.32f-eye;
    if (chest+.37f-eye>shift) shift=chest+.37f-eye;
    return shift>0 ? shift : 0;
}
inline float fade(float elapsed,float duration) {
    if (!(elapsed>0)) return 0;
    if (elapsed>=duration) return 1;
    const float x=elapsed/duration;
    return x*x*(3-2*x);
}
}}}
