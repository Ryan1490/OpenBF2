#include "../BF2/Geom/VisualLayers.h"
// [TEMP] Ryan1490/OpenBF2#17. No game assets.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
using namespace dice::hfe;
using namespace dice::hfe::geom::body;
static void init(Mat4* m) {
    for (int i=0;i<80;i++) {
        for (auto& f:m[i].m) f=0;
        m[i].m[0]=m[i].m[5]=m[i].m[10]=m[i].m[15]=1;
        m[i].m[13]=.01f*i;
    }
}
int main() {
    Mat4 pose[80],original[80]; init(pose);
    std::memcpy(original,pose,sizeof(pose));
    Layer l{}; l.mask=Support;
    assert(!l.add(0,{}) && !l.add(35,{0,0,0,1}));
    assert(l.add(15,{0,0,-1,0}) && !l.add(15,{0,0,0,1}));
    assert(!apply(pose,l) && !std::memcmp(pose,original,sizeof(pose)));
    l.weight=.5f;
    assert(apply(pose,l));
    assert(std::fabs(pose[20].m[12]+.05f)<.00001f);
    assert(std::fabs(pose[20].m[13]-.15f)<.00001f);
    for(int i=0;i<80;++i) if(group(i)!=Support)
        assert(!std::memcmp(pose+i,original+i,sizeof(Mat4)));
    for(Q v:{Q{1,0,0,0},Q{0,1,0,0},Q{0,0,1,0},Q{.5f,-.5f,.5f,-.5f}}) {
        Mat4 m{}; axes(m,v);
        assert(std::fabs(std::fabs(scalar(rotation(m),v))-1)<.00001f);
    }
    l.tracks[0].id=32;
    assert(!apply(pose,l));
    std::puts("5.1 masks, missing tracks, local grip, antipodes OK");
}
