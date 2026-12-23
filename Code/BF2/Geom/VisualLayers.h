#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#17. Player-independent,
// sparse, parent-relative rotations on the validated display rig.
#include "ProneDisplay.h"
namespace dice { namespace hfe { namespace geom { namespace body {
enum Mask : unsigned { Legs=1, Chest=2, Head=4, Support=8, Firing=16, Weapon=32 };
inline unsigned group(int i) {
    return i<1 || i>=80?0:i<11?Legs:i<14?Chest:i<30?Support:i<45?Firing:
        i<64?Head:i<72?Weapon:0;
}
struct Layer {
    struct Track { Q local; unsigned id; };
    Track tracks[32];
    unsigned count, mask;
    float weight;
    bool add(int id,Q q) {
        if (count>=32 || !(mask&group(id)) || (count && tracks[count-1].id>=unsigned(id)) ||
            !(std::fabs(scalar(q,q)-1)<.01f)) return false;
        tracks[count++]={q,unsigned(id)};
        return true;
    }
};
// Preserve the current local joint offset and every absent channel. A
// child without a track still follows its corrected parent exactly once.
inline bool apply(Mat4* pose,const Layer& l) {
    if (!pose || !(l.weight>0 && l.weight<=1) || !l.count || l.count>32) return false;
    Mat4 adjusted[80];
    bool dirty[80]{};
    unsigned cursor=0;
    for (int i=1;i<80;i++) {
        const int p=parent(i);
        const bool track=cursor<l.count && l.tracks[cursor].id==unsigned(i);
        if (!track && !dirty[p]) continue;
        Mat4& dst=adjusted[i];
        const Mat4& base=dirty[p]?adjusted[p]:pose[p];
        dst=dirty[p]?carry(pose[i],pose[p],base):pose[i];
        if (track) {
            const Q target=l.tracks[cursor++].local;
            if (!(group(i)&l.mask) || !(std::fabs(scalar(target,target)-1)<.01f)) return false;
            Mat4 local{};
            for (int j=0;j<12;j+=4) putRow(local,j,localOf(pose[p],axisOf(pose[i],j)));
            const Q original=rotation(local);
            if (!(std::fabs(scalar(original,original)-1)<.01f)) return false;
            axes(local,blend(original,target,l.weight));
            for (int j=0;j<12;j+=4) putRow(dst,j,toParent(base,axisOf(local,j)));
        }
        dirty[i]=true;
    }
    if (cursor!=l.count) return false;
    for (int i=1;i<80;++i) if (dirty[i]) pose[i]=adjusted[i];
    return true;
}
}}}}
