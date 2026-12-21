// [CHOSEN, not recovered] Ryan1490/OpenBF2#12
#include "../BF2/Geom/GroundPose.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace dice::hfe;
using namespace ground;
int main()
{
    Mat4 rig[13]{}, saved[13];
    for (auto& m : rig) m.m[0]=m.m[5]=m.m[10]=m.m[15]=1;
    for (int i : {1,6}) {
        put(rig[i], {0,.9f,0}); put(rig[i+1], {0,.5f,.1f});
        put(rig[i+2], {0,.4f,.075f}); put(rig[i+3], {0,.1f,0});
        put(rig[i+4], {0,.05f,.12f});
    }
    std::memcpy(saved,rig,sizeof(rig));
    Contact flat{0,0,1,0}, step{.16f,0,1,0}, slope{.04f,0,.94f,.342f};
    assert(!solve(rig,1,flat));
    assert(!solve(rig,1,{.6f,0,1,0}) && !solve(rig,1,{0,1,0,0}));
    assert(!std::memcmp(saved,rig,sizeof(rig)));
    assert(solve(rig,1,step));
    assert(std::fabs(pos(rig[4]).y-.26f)<.0001f);
    for (int i=1;i<=4;++i)
        assert(std::fabs(length(sub(pos(rig[i]),pos(rig[i+1])))-
                         length(sub(pos(saved[i]),pos(saved[i+1]))))<.0001f);
    assert(!std::memcmp(saved+6,rig+6,7*sizeof(Mat4)));
    assert(solve(rig,6,slope) && rig[9].m[6]>.3f);
    assert(!solve(rig,6,{NAN,0,1,0}));
    std::puts("floor step slope rigid-lengths opposite-leg void invalid OK");
}
