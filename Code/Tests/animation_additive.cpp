#include "../BF2/Geom/VisualAdditive.h"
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
    Mat4 pose[80],original[80]; init(original);
    const Q base{.5f,-.5f,-.5f,.5f},ref{1,0,0,0};
    assert(scalar(base,additive(base,ref,ref,.5f))==1);
    assert(scalar(base,additive(base,ref,base,0))==1);
    for (Contributions c : {Contributions{1,0,0}, Contributions{0,1,0}, Contributions{0,0,1}}) {
        init(pose);
        assert(!apply(pose,Contributions{}) && std::memcmp(pose,original,sizeof(pose))==0);
        assert(apply(pose,c));
        assert(std::memcmp(pose+47,original+47,sizeof(Mat4))!=0);
        for (int i=0;i<80;i++) if(group(i)!=Head)
            assert(!std::memcmp(pose+i,original+i,sizeof(Mat4)));
    }
    Envelope e{};
    auto a=e.advance(.033f,false,true,true);
    assert(a.hit==1 && a.kick==1 && !a.breath);
    for(int i=0;i<2400;++i) a=e.advance(1.f/60,true,false,false);
    assert(!a.hit && !a.kick && std::fabs(a.breath)<=1);
    assert(!e.advance(.5f,false,false,false).active());
    std::puts("5.2 reference, additive separation, decay, grip isolation OK");
}
